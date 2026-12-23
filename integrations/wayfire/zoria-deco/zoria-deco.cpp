// zoria-deco — window frames for ZORIA on Wayfire (ROADMAP 14, PRESETS D14 / Q16).
//
// What the stock `decoration` plugin cannot draw: a title bar with a vertical gradient and its own colours per state,
// borders made of an outline, a band and an inner line (single, double, Windows-3-style) or bevelled, buttons on both
// sides in one of several styles (box, flat, circle, text), a hard offset shadow, and dimmed inactive windows.
//
// The look comes from one plain file, `key = value` per line, that ZORIA's Wayfire adapter writes from the active
// preset (scripts/adapters/wayfire.py deco_conf): $ZORIA_DECO_CONF, else $ZORIA_BASE_CONFIG_HOME/zoria/deco.conf, else
// ~/.config/zoria/deco.conf. It is read again whenever Wayfire reloads its configuration. Build:
// scripts/build-wayfire-deco.sh. Load: put this file's .so path in [core] plugins instead of `decoration`.
//
// Keys (colours #RRGGBB or #RRGGBBAA; most have _active and _inactive variants, the inactive one defaulting to the active):
//   title_height title_font title_size title_align(left|center|right) title_upper title_highlight
//   title_bg title_bg2 (vertical gradient) title_fg
//   border_style(single|bevel) outline_width outline band_width band band2 (gradient across) inner_width inner
//   bevel_light bevel_dark radius
//   buttons_left buttons_right (close,maximize,minimize,icon) button_style(flat|box|outline|circle|text|gloss) button_size
//   button_gap button_margin button_solid button_bg button_fg button_close_bg button_close_fg button_hover_bg
//   button_<kind>_bg button_<kind>_text button_frame button_inactive_bg
//   dim_inactive (0..1) shadow_dx shadow_dy shadow_color (a hard shadow)
//   shadow_blur shadow_soft_dy shadow_soft_color (a soft shadow all round: rings that fade outwards, outside the frame only)
//
// Everything is drawn with cairo and pango into one texture per window (at the output's scale), so it works with any
// renderer Wayfire runs on.
#include <wayfire/plugin.hpp>
#include <wayfire/core.hpp>
#include <wayfire/output.hpp>
#include <wayfire/workarea.hpp>
#include "dialog.hpp"
#include "shelf.hpp"
#include <wayfire/view.hpp>
#include <wayfire/toplevel.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/scene.hpp>
#include <wayfire/scene-render.hpp>
#include <wayfire/scene-input.hpp>
#include <wayfire/scene-operations.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/window-manager.hpp>
#include <wayfire/txn/transaction-manager.hpp>
#include <wayfire/txn/transaction.hpp>
#include <wayfire/plugins/common/cairo-util.hpp>
#include <wayfire/util/log.hpp>

#include <cairo.h>
#include <pango/pangocairo.h>
#include <linux/input-event-codes.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace zoria
{
// ------------------------------------------------------------------------------------------------- the look
struct rgba_t
{
    double r = 0, g = 0, b = 0, a = 0;
};

static rgba_t parse_color(const std::string& text, rgba_t fallback)
{
    std::string s = text;
    if (s.empty() || (s[0] != '#'))
    {
        return fallback;
    }

    s = s.substr(1);
    if ((s.size() != 6) && (s.size() != 8))
    {
        return fallback;
    }

    auto byte = [&] (int i) { return std::stoi(s.substr(i, 2), nullptr, 16) / 255.0; };
    try {
        return {byte(0), byte(2), byte(4), s.size() == 8 ? byte(6) : 1.0};
    } catch (...)
    {
        return fallback;
    }
}

struct look_t
{
    std::map<std::string, std::string> raw;

    std::string str(const std::string& key, const std::string& fallback = "") const
    {
        auto it = raw.find(key);
        return it == raw.end() || it->second.empty() ? fallback : it->second;
    }

    double num(const std::string& key, double fallback = 0) const
    {
        auto it = raw.find(key);
        if ((it == raw.end()) || it->second.empty())
        {
            return fallback;
        }

        try {
            return std::stod(it->second);
        } catch (...)
        {
            return fallback;
        }
    }

    rgba_t color(const std::string& key, rgba_t fallback = {}) const
    {
        return parse_color(str(key), fallback);
    }

    // a key with _active / _inactive variants; the inactive one falls back to the active one
    rgba_t state_color(const std::string& key, bool active, rgba_t fallback = {}) const
    {
        auto a = color(key + "_active", fallback);
        return active ? a : color(key + "_inactive", a);
    }

    int title_height() const
    {
        return (int)num("title_height", 24);
    }

    int outline() const
    {
        return (int)num("outline_width", 0);
    }

    int band() const
    {
        return (int)num("band_width", 1);
    }

    int inner() const
    {
        return (int)num("inner_width", 0);
    }

    int border() const
    {
        return outline() + band() + inner();
    }

    std::vector<std::string> buttons(const std::string& side) const
    {
        std::vector<std::string> out;
        std::stringstream ss(str("buttons_" + side));
        std::string item;
        while (std::getline(ss, item, ','))
        {
            item.erase(std::remove_if(item.begin(), item.end(), [](unsigned char c) { return std::isspace(c); }), item.end());
            if (!item.empty())
            {
                out.push_back(item);
            }
        }

        return out;
    }
};

static std::string conf_path()
{
    if (const char *p = getenv("ZORIA_DECO_CONF"))
    {
        return p;
    }

    std::string base;
    const char *home = getenv("ZORIA_BASE_CONFIG_HOME");
    if (!home || !*home) home = getenv("REVISH_BASE_CONFIG_HOME");   // a session started under the shell's earlier names
    if (!home || !*home) home = getenv("ZAIAC_BASE_CONFIG_HOME");
    if (const char *p = home)
    {
        base = p;
    } else if (const char *p = getenv("HOME"))
    {
        base = std::string(p) + "/.config";
    }

    return base + "/zoria/deco.conf";
}

static look_t load_look()
{
    look_t look;
    std::ifstream in(conf_path());
    std::string line;
    while (std::getline(in, line))
    {
        auto hash = line.find('#');
        if (hash == 0)
        {
            continue;
        }

        auto eq = line.find('=');
        if (eq == std::string::npos)
        {
            continue;
        }

        auto trim = [] (std::string s)
        {
            s.erase(0, s.find_first_not_of(" \t"));
            s.erase(s.find_last_not_of(" \t\r") + 1);
            return s;
        };
        look.raw[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }

    return look;
}

// ------------------------------------------------------------------------------------------------- geometry
enum part_t
{
    PART_NONE,
    PART_TITLE,
    PART_BUTTON,
    PART_EDGE,
};

struct hit_t
{
    part_t part = PART_NONE;
    uint32_t edges = 0;
    std::string button;
};

struct rect_t
{
    int x = 0, y = 0, width = 0, height = 0;
};

struct button_box_t
{
    std::string kind;
    rect_t box; // relative to the frame's top-left
};

// the frame: client area at (left, top) inside a box of the toplevel's full size
struct frame_t
{
    int width = 0, height = 0;
    int left = 0, top = 0, right = 0, bottom = 0;
    std::vector<button_box_t> buttons;
    rect_t title_text; // where the title may go

    static frame_t layout(const look_t& look, int width, int height)
    {
        frame_t f;
        f.width  = width;
        f.height = height;
        int b = look.border();
        int t = look.title_height();
        f.left = f.right = f.bottom = b;
        f.top  = b + t;
        int size = std::clamp((int)look.num("button_size", std::max(18, t - 4)), 12, std::max(12, t - 2));
        int defaultBw = look.str("button_style", "flat") == "flat" ? (int)std::round(size * 1.25) : size;
        int bw   = std::max(size, (int)look.num("button_width", defaultBw)); // text and flat buttons are wider than tall
        int gap  = (int)look.num("button_gap", 4);
        int y    = b + (t - size) / 2;
        int x    = b + (int)look.num("button_margin", 5);
        for (auto& kind : look.buttons("left"))
        {
            f.buttons.push_back({kind, {x, y, bw, size}});
            x += bw + gap;
        }

        int title_x = x + 4;
        x = width - b - (int)look.num("button_margin", 5) - bw;
        auto right = look.buttons("right");
        for (auto it = right.rbegin(); it != right.rend(); ++it)
        {
            f.buttons.push_back({*it, {x, y, bw, size}});
            x -= bw + gap;
        }

        int title_end = x + bw + gap - 4;
        f.title_text = {title_x, b, std::max(0, title_end - title_x), t};
        return f;
    }

    hit_t hit(const look_t& look, wf::pointf_t p) const
    {
        hit_t h;
        int px = (int)std::floor(p.x), py = (int)std::floor(p.y);
        if ((px < 0) || (py < 0) || (px >= width) || (py >= height))
        {
            return h;
        }

        if ((px >= left) && (px < width - right) && (py >= top) && (py < height - bottom))
        {
            return h; // the client's own surface
        }

        for (auto& b : buttons)
        {
            if ((px >= b.box.x) && (px < b.box.x + b.box.width) && (py >= b.box.y) && (py < b.box.y + b.box.height))
            {
                h.part   = PART_BUTTON;
                h.button = b.kind;
                return h;
            }
        }

        // the outer band resizes; a corner grip of at least 12 px so thin borders can still be caught
        int grip = std::max(look.border(), 4), corner = std::max(12, look.border());
        if (px < grip)
        {
            h.edges |= WLR_EDGE_LEFT;
        }

        if (px >= width - grip)
        {
            h.edges |= WLR_EDGE_RIGHT;
        }

        if (py < grip)
        {
            h.edges |= WLR_EDGE_TOP;
        }

        if (py >= height - grip)
        {
            h.edges |= WLR_EDGE_BOTTOM;
        }

        if (h.edges)
        {
            if ((h.edges & (WLR_EDGE_LEFT | WLR_EDGE_RIGHT)) && ((py < corner) || (py >= height - corner)))
            {
                h.edges |= py < corner ? WLR_EDGE_TOP : WLR_EDGE_BOTTOM;
            }

            if ((h.edges & (WLR_EDGE_TOP | WLR_EDGE_BOTTOM)) && ((px < corner) || (px >= width - corner)))
            {
                h.edges |= px < corner ? WLR_EDGE_LEFT : WLR_EDGE_RIGHT;
            }

            h.part = PART_EDGE;
            return h;
        }

        h.part = PART_TITLE;
        return h;
    }
};

// ------------------------------------------------------------------------------------------------- drawing
static void set(cairo_t *cr, rgba_t c)
{
    cairo_set_source_rgba(cr, c.r, c.g, c.b, c.a);
}

static rgba_t shade(rgba_t c, double f)
{
    auto clamp = [] (double v) { return std::clamp(v, 0.0, 1.0); };
    if (f >= 1)
    {
        return {clamp(c.r + (1 - c.r) * (f - 1)), clamp(c.g + (1 - c.g) * (f - 1)), clamp(c.b + (1 - c.b) * (f - 1)), c.a};
    }

    return {c.r * f, c.g * f, c.b * f, c.a};
}

static void rounded(cairo_t *cr, double x, double y, double w, double h, double r_top, double r_bottom)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r_top, y + r_top, r_top, -M_PI / 2, 0);
    cairo_arc(cr, x + w - r_bottom, y + h - r_bottom, r_bottom, 0, M_PI / 2);
    cairo_arc(cr, x + r_bottom, y + h - r_bottom, r_bottom, M_PI / 2, M_PI);
    cairo_arc(cr, x + r_top, y + r_top, r_top, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
}

// the raised (or, pressed, sunken) edge of a box: light on the top and left, dark on the bottom and right
static void bevel(cairo_t *cr, double x, double y, double w, double h, rgba_t light, rgba_t dark, double t, bool sunken)
{
    set(cr, sunken ? dark : light);
    cairo_rectangle(cr, x, y, w, t);
    cairo_rectangle(cr, x, y, t, h);
    cairo_fill(cr);
    set(cr, sunken ? light : dark);
    cairo_rectangle(cr, x, y + h - t, w, t);
    cairo_rectangle(cr, x + w - t, y, t, h);
    cairo_fill(cr);
}

static void glyph(cairo_t *cr, const std::string& kind, double x, double y, double s, rgba_t ink, bool solid)
{
    set(cr, ink);
    double m = s * 0.23, lw = std::max(1.2, std::round(s / 9.5));
    cairo_set_line_width(cr, lw);
    if (kind == "close")
    {
        cairo_move_to(cr, x + m, y + m);
        cairo_line_to(cr, x + s - m, y + s - m);
        cairo_move_to(cr, x + s - m, y + m);
        cairo_line_to(cr, x + m, y + s - m);
        cairo_stroke(cr);
    } else if (kind == "maximize")
    {
        if (solid) // a triangle pointing up
        {
            cairo_move_to(cr, x + s / 2, y + m);
            cairo_line_to(cr, x + s - m, y + s - m);
            cairo_line_to(cr, x + m, y + s - m);
            cairo_close_path(cr);
            cairo_fill(cr);
        } else
        {
            cairo_rectangle(cr, x + m + lw / 2, y + m + lw / 2, s - 2 * m - lw, s - 2 * m - lw);
            cairo_stroke(cr);
        }
    } else if (kind == "minimize")
    {
        if (solid) // a triangle pointing down
        {
            cairo_move_to(cr, x + m, y + m);
            cairo_line_to(cr, x + s - m, y + m);
            cairo_line_to(cr, x + s / 2, y + s - m);
            cairo_close_path(cr);
            cairo_fill(cr);
        } else
        {
            cairo_rectangle(cr, x + m, y + s - m - lw, s - 2 * m, lw);
            cairo_fill(cr);
        }
    } else if (kind == "icon") // the window menu: a bar across
    {
        cairo_rectangle(cr, x + m * 0.8, y + s / 2 - lw, s - 1.6 * m, 2 * lw);
        cairo_fill(cr);
    }
}

static void text(cairo_t *cr, const std::string& str, const std::string& font, double size, rgba_t ink,
    double x, double y, double w, double h, const std::string& align, bool upper)
{
    if ((w <= 0) || str.empty())
    {
        return;
    }

    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *desc = pango_font_description_from_string(font.c_str());
    pango_font_description_set_absolute_size(desc, size * PANGO_SCALE * 96.0 / 72.0);
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);
    std::string shown = str;
    if (upper)
    {
        gchar *u = g_utf8_strup(str.c_str(), -1);
        shown = u;
        g_free(u);
    }

    pango_layout_set_text(layout, shown.c_str(), -1);
    pango_layout_set_width(layout, (int)(w * PANGO_SCALE));
    pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
    pango_layout_set_alignment(layout, align == "center" ? PANGO_ALIGN_CENTER : align == "right" ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT);
    int tw, th;
    pango_layout_get_pixel_size(layout, &tw, &th);
    set(cr, ink);
    cairo_move_to(cr, x, y + (h - th) / 2.0);
    pango_cairo_show_layout(cr, layout);
    g_object_unref(layout);
}

// one button, in the style the preset asks for
static void draw_button(cairo_t *cr, const look_t& look, const button_box_t& b, bool active, bool hover, bool pressed)
{
    std::string style = look.str("button_style", "flat");
    double x = b.box.x, y = b.box.y, s = b.box.height, bw = b.box.width;
    bool close = b.kind == "close";
    rgba_t ink = look.state_color(close ? "button_close_fg" : "button_fg", active,
        look.state_color("button_fg", active, look.state_color("title_fg", active, {0, 0, 0, 1})));
    if (style == "box")
    {
        rgba_t face = look.color(close ? "button_close_bg" : "button_bg", look.color("button_bg", {0.75, 0.75, 0.75, 1}));
        set(cr, face);
        cairo_rectangle(cr, x, y, s, s);
        cairo_fill(cr);
        bevel(cr, x, y, s, s, look.color("bevel_light", shade(face, 1.6)), look.color("bevel_dark", shade(face, 0.5)),
            std::max(1.0, std::round(s / 12.0)), pressed);
        set(cr, look.color("button_frame", {0, 0, 0, 0}));
        cairo_set_line_width(cr, 1);
        cairo_rectangle(cr, x - 0.5, y - 0.5, s + 1, s + 1);
        cairo_stroke(cr);
        glyph(cr, b.kind, x + (pressed ? 1 : 0), y + (pressed ? 1 : 0), s, ink, look.num("button_solid", 1) > 0);
    } else if (style == "circle")
    {
        static const std::map<std::string, rgba_t> lights = {
            {"close", {1.0, 0.373, 0.341, 1}}, {"minimize", {0.996, 0.737, 0.18, 1}},
            {"maximize", {0.157, 0.784, 0.251, 1}}, {"icon", {0.6, 0.6, 0.6, 1}},
        };
        rgba_t fill = look.color("button_" + b.kind + "_bg", lights.count(b.kind) ? lights.at(b.kind) : rgba_t{0.6, 0.6, 0.6, 1});
        if (!active)
        {
            fill = look.color("button_inactive_bg", {0.8, 0.8, 0.8, 1});
        }

        set(cr, pressed ? shade(fill, 0.8) : fill);
        cairo_arc(cr, x + s / 2, y + s / 2, s / 2 - 0.5, 0, 2 * M_PI);
        cairo_fill(cr);
        if (hover)
        {
            glyph(cr, b.kind, x + s * 0.12, y + s * 0.12, s * 0.76, {0, 0, 0, 0.55}, false);
        }
    } else if (style == "text")
    {
        static const std::map<std::string, std::string> labels = {
            {"close", "[■]"}, {"maximize", "[↑]"}, {"minimize", "[↓]"}, {"icon", "[≡]"},
        };
        if (hover || pressed)
        {
            set(cr, look.state_color("button_hover_bg", active, {1, 1, 1, 0.2}));
            cairo_rectangle(cr, x, y, bw, s);
            cairo_fill(cr);
        }

        std::string label = look.str("button_" + b.kind + "_text", labels.count(b.kind) ? labels.at(b.kind) : "[ ]");
        text(cr, label, look.str("title_font", "monospace"), look.num("title_size", 10), ink, x, y, bw, s, "center", false);
    } else if (style == "outline") // an outlined square with the glyph inside
    {
        if (hover || pressed)
        {
            set(cr, ink);
            cairo_rectangle(cr, x, y, s, s);
            cairo_fill(cr);
            ink = look.state_color("title_bg", active, {0, 0, 0, 1});
        }

        set(cr, look.state_color("button_fg", active, ink));
        cairo_set_line_width(cr, 1);
        cairo_rectangle(cr, x + 0.5, y + 0.5, s - 1, s - 1);
        cairo_stroke(cr);
        glyph(cr, b.kind, x + 1, y + 1, s - 2, ink, false);
    } else if (style == "gloss") // a key of glass: a body lit from above, a bright upper half, a light rim inside a dark one
    {
        rgba_t face = close ? look.color("button_close_bg", {0.79, 0.28, 0.24, 1}) : look.color("button_bg", {1, 1, 1, 0.35});
        if (!active && !hover)
        {
            face = close ? rgba_t{face.r, face.g, face.b, face.a * 0.55} : rgba_t{face.r, face.g, face.b, face.a * 0.6};
        }

        if (hover)
        {
            face = close ? shade(face, 1.18) : rgba_t{face.r, face.g, face.b, std::min(1.0, face.a + 0.22)};
        }

        if (pressed)
        {
            face = shade(face, 0.8);
        }

        double r = std::max(2.0, std::min(look.num("button_radius", 4), s / 3));
        double by = y + 1, bh = s - 2;                      // one pixel of air above and below, so the keys read as keys
        // the body: lighter at the top, the colour itself at the foot
        cairo_pattern_t *body = cairo_pattern_create_linear(0, by, 0, by + bh);
        rgba_t top = shade(face, 1.35), foot = shade(face, pressed ? 0.9 : 0.82);
        cairo_pattern_add_color_stop_rgba(body, 0, top.r, top.g, top.b, std::min(1.0, face.a + 0.1));
        cairo_pattern_add_color_stop_rgba(body, 0.5, face.r, face.g, face.b, face.a);
        cairo_pattern_add_color_stop_rgba(body, 1, foot.r, foot.g, foot.b, std::min(1.0, face.a + 0.08));
        rounded(cr, x, by, bw, bh, r, r);
        cairo_set_source(cr, body);
        cairo_fill(cr);
        cairo_pattern_destroy(body);
        // the sheen: the upper half, white fading out
        cairo_pattern_t *sheen = cairo_pattern_create_linear(0, by, 0, by + bh * 0.5);
        cairo_pattern_add_color_stop_rgba(sheen, 0, 1, 1, 1, pressed ? 0.18 : 0.55);
        cairo_pattern_add_color_stop_rgba(sheen, 1, 1, 1, 1, pressed ? 0.04 : 0.12);
        rounded(cr, x + 1, by + 1, bw - 2, bh * 0.5 - 1, std::max(1.0, r - 1), 0);
        cairo_set_source(cr, sheen);
        cairo_fill(cr);
        cairo_pattern_destroy(sheen);
        // a glow rising from the foot under the pointer
        if (hover && !pressed)
        {
            cairo_pattern_t *glow = cairo_pattern_create_linear(0, by + bh * 0.55, 0, by + bh);
            cairo_pattern_add_color_stop_rgba(glow, 0, 1, 1, 1, 0);
            cairo_pattern_add_color_stop_rgba(glow, 1, 1, 1, 1, close ? 0.35 : 0.45);
            rounded(cr, x + 1, by + bh * 0.55, bw - 2, bh * 0.45 - 1, 0, std::max(1.0, r - 1));
            cairo_set_source(cr, glow);
            cairo_fill(cr);
            cairo_pattern_destroy(glow);
        }

        // the rims: dark outside, light just inside
        cairo_set_line_width(cr, 1);
        set(cr, close ? rgba_t{0.35, 0.06, 0.05, 0.85} : rgba_t{0.05, 0.16, 0.28, active ? 0.6 : 0.35});
        rounded(cr, x + 0.5, by + 0.5, bw - 1, bh - 1, r, r);
        cairo_stroke(cr);
        set(cr, {1, 1, 1, pressed ? 0.15 : 0.5});
        rounded(cr, x + 1.5, by + 1.5, bw - 3, bh - 3, std::max(1.0, r - 1), std::max(1.0, r - 1));
        cairo_stroke(cr);
        if (close && look.raw.count("button_close_fg"))
        {
            ink = look.color("button_close_fg");
        }

        // the mark, with a thin shadow under it so it stands on the glass
        double gs = std::min(s, bh) * 0.92, gx = x + (bw - gs) / 2.0, gy = by + (bh - gs) / 2.0 + (pressed ? 1 : 0);
        glyph(cr, b.kind, gx, gy + 1, gs, {0, 0, 0, close ? 0.35 : 0.18}, false);
        glyph(cr, b.kind, gx, gy, gs, ink, false);
    } else // flat: the glyph alone, a soft square under the pointer
    {
        if (hover || pressed)
        {
            rgba_t bg = close ? look.color("button_close_bg", {0.79, 0.28, 0.24, 1}) :
                look.state_color("button_hover_bg", active, {ink.r, ink.g, ink.b, 0.18});
            set(cr, pressed ? shade(bg, 0.85) : bg);
            double r = std::min(look.num("radius", 0), s / 4);
            rounded(cr, x, y, bw, s, r, r);
            cairo_fill(cr);
            if (close && look.raw.count("button_close_fg"))
            {
                ink = look.color("button_close_fg");
            }
        }

        glyph(cr, b.kind, x + (bw - s) / 2.0, y, s, ink, false);
    }
}

struct paint_state_t
{
    bool active = false;
    std::string title;
    std::string hover;
    std::string pressed;
};

// The whole frame into a cairo surface (scaled), with room for the hard shadow below and to the right.
static cairo_surface_t *paint(const look_t& look, const frame_t& f, const paint_state_t& st, double scale,
    int pad_left, int pad_top, int pad_right, int pad_bottom)
{
    int W = f.width + pad_left + pad_right, H = f.height + pad_top + pad_bottom;
    auto surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, std::max(1, (int)std::ceil(W * scale)),
        std::max(1, (int)std::ceil(H * scale)));
    cairo_t *cr = cairo_create(surface);
    cairo_scale(cr, scale, scale);
    cairo_translate(cr, pad_left, pad_top);
    double w = f.width, h = f.height;
    int b = look.border(), t = look.title_height();
    double r = look.num("radius", 0);
    double r_bottom = b >= r ? r : 0;

    // the soft shadow: concentric rings outside the frame whose alpha falls off with the distance, so a translucent
    // window is not darkened from below and nothing is drawn where the client is
    double blur = look.num("shadow_blur", 0), soft_dy = look.num("shadow_soft_dy", 0);
    if (blur > 0)
    {
        rgba_t c = look.color("shadow_soft_color", {0, 0, 0, 0.35});
        const double step = 1.5;
        for (double d = step; d <= blur; d += step)
        {
            double fall = 1.0 - (d - step) / blur;
            cairo_set_source_rgba(cr, c.r, c.g, c.b, c.a * fall * fall * 0.55);
            cairo_set_line_width(cr, step);
            rounded(cr, -d + step / 2, -d + step / 2 + soft_dy, w + 2 * d - step, h + 2 * d - step, r > 0 ? r + d : 0,
                r_bottom > 0 ? r_bottom + d : 0);
            cairo_stroke(cr);
        }
    }

    // the hard shadow
    double sdx = look.num("shadow_dx", 0), sdy = look.num("shadow_dy", 0);
    if (sdx || sdy)
    {
        set(cr, look.color("shadow_color", {0, 0, 0, 1}));
        rounded(cr, sdx, sdy, w, h, r, r_bottom);
        cairo_fill(cr);
    }

    // the border: outline, band, inner line from the outside in (or a bevelled band)
    rgba_t band = look.state_color("band", st.active, {0.2, 0.2, 0.2, 1});
    rounded(cr, 0, 0, w, h, r, r_bottom);
    cairo_rectangle(cr, f.left, f.top, w - f.left - f.right, h - f.top - f.bottom);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    if (look.raw.count(st.active ? "band2_active" : "band2_inactive"))
    {
        rgba_t band2 = look.state_color("band2", st.active, band);
        auto across = cairo_pattern_create_linear(0, 0, w, h);
        cairo_pattern_add_color_stop_rgba(across, 0, band.r, band.g, band.b, band.a);
        cairo_pattern_add_color_stop_rgba(across, 1, band2.r, band2.g, band2.b, band2.a);
        cairo_set_source(cr, across);
        cairo_fill(cr);
        cairo_pattern_destroy(across);
    } else
    {
        set(cr, band);
        cairo_fill(cr);
    }
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
    int o = look.outline(), in = look.inner();
    if (o > 0)
    {
        set(cr, look.state_color("outline", st.active, {0, 0, 0, 1}));
        cairo_set_line_width(cr, o);
        rounded(cr, o / 2.0, o / 2.0, w - o, h - o, std::max(0.0, r - o / 2.0), std::max(0.0, r_bottom - o / 2.0));
        cairo_stroke(cr);
    }

    if (look.str("border_style") == "bevel")
    {
        double bw = std::max(1, look.band() / 2);
        bevel(cr, o, o, w - 2 * o, h - 2 * o, look.color("bevel_light", shade(band, 1.6)),
            look.color("bevel_dark", shade(band, 0.45)), bw, false);
    }

    // the title bar: one colour or a vertical gradient
    rgba_t top_c = look.state_color("title_bg", st.active, band);
    rgba_t bottom_c = look.state_color("title_bg2", st.active, top_c);
    if (!st.active && look.raw.count("title_bg_inactive") && !look.raw.count("title_bg2_inactive"))
    {
        bottom_c = top_c;
    }

    double tx = b - in, ty = b - in, tw = w - 2 * (b - in), th = t + in;
    auto grad = cairo_pattern_create_linear(0, ty, 0, ty + th);
    cairo_pattern_add_color_stop_rgba(grad, 0, top_c.r, top_c.g, top_c.b, top_c.a);
    cairo_pattern_add_color_stop_rgba(grad, 1, bottom_c.r, bottom_c.g, bottom_c.b, bottom_c.a);
    double rt = std::max(0.0, r - b);
    rounded(cr, b, b, w - 2 * b, t, rt, 0);
    cairo_set_source(cr, grad);
    cairo_fill(cr);
    cairo_pattern_destroy(grad);
    (void)tx; (void)ty; (void)tw; (void)th;
    if (look.num("title_highlight", 0) > 0) // a glassy light along the top half
    {
        cairo_set_source_rgba(cr, 1, 1, 1, look.num("title_highlight", 0));
        rounded(cr, b, b, w - 2 * b, t / 2.0, rt, 0);
        cairo_fill(cr);
    }

    if (look.str("border_style") == "bevel")
    {
        bevel(cr, b, b, w - 2 * b, t, look.color("bevel_light", shade(top_c, 1.5)), look.color("bevel_dark", shade(top_c, 0.5)), 1,
            false);
    }

    // the inner line around the client and under the title
    if (in > 0)
    {
        set(cr, look.state_color("inner", st.active, {0, 0, 0, 1}));
        cairo_rectangle(cr, b - in, b - in, w - 2 * (b - in), in);                 // above the title
        cairo_rectangle(cr, b - in, f.top - in, w - 2 * (b - in), in);             // between title and client
        cairo_rectangle(cr, b - in, h - b, w - 2 * (b - in), in);                  // under the client
        cairo_rectangle(cr, b - in, b - in, in, h - 2 * (b - in));                 // left
        cairo_rectangle(cr, w - b, b - in, in, h - 2 * (b - in));                  // right
        cairo_fill(cr);
    }

    // buttons and the title
    for (auto& btn : f.buttons)
    {
        draw_button(cr, look, btn, st.active, st.hover == btn.kind, st.pressed == btn.kind);
    }

    rgba_t ink = look.state_color("title_fg", st.active, {1, 1, 1, 1});
    text(cr, st.title, look.str("title_font", "sans"), look.num("title_size", 10), ink,
        f.title_text.x, f.title_text.y, f.title_text.width, f.title_text.height, look.str("title_align", "left"),
        look.num("title_upper", 0) > 0);
    cairo_destroy(cr);
    return surface;
}

// ------------------------------------------------------------------------------------------------- scene nodes
class deco_node_t;

// dims the client of an inactive window (look: dim_inactive, 0..1)
class dim_node_t : public wf::scene::node_t
{
    class instance_t : public wf::scene::simple_render_instance_t<dim_node_t>
    {
      public:
        using simple_render_instance_t::simple_render_instance_t;
        void render(const wf::scene::render_instruction_t& data) override
        {
            if (self->alpha <= 0)
            {
                return;
            }

            data.pass->add_rect({0, 0, 0, self->alpha}, data.target, self->get_bounding_box(), data.damage);
        }
    };

  public:
    double alpha = 0;
    wf::dimensions_t size = {0, 0};
    dim_node_t() : node_t(false)
    {}

    void gen_render_instances(std::vector<wf::scene::render_instance_uptr>& instances,
        wf::scene::damage_callback push_damage, wf::output_t *output) override
    {
        instances.push_back(std::make_unique<instance_t>(this, push_damage, output));
    }

    wf::geometry_t get_bounding_box() override
    {
        return {0, 0, (double)size.width, (double)size.height};
    }

    std::string stringify() const override
    {
        return "zoria-deco dim";
    }
};

class deco_node_t : public wf::scene::node_t, public wf::pointer_interaction_t
{
    class instance_t : public wf::scene::simple_render_instance_t<deco_node_t>
    {
      public:
        using simple_render_instance_t::simple_render_instance_t;
        void render(const wf::scene::render_instruction_t& data) override
        {
            if (!self->texture.get_texture() || self->hidden)
            {
                return;
            }

            data.pass->add_texture(self->texture.get_texture(), data.target, self->get_bounding_box(), data.damage);
        }
    };

    std::weak_ptr<wf::toplevel_view_interface_t> view;
    const look_t *look;
    frame_t frame;
    paint_state_t state;
    wf::owned_texture_t texture;
    double painted_scale = 0;
    int pad_left = 0, pad_top = 0, pad_right = 0, pad_bottom = 0;
    hit_t current;
    uint32_t last_title_press = 0;
    std::string last_button_press;

  public:
    bool hidden = false;

    deco_node_t(wayfire_toplevel_view v, const look_t *l) : node_t(false), view(v->weak_from_this()), look(l)
    {
        state.title = v->get_title();
    }

    std::string stringify() const override
    {
        return "zoria-deco";
    }

    wf::pointer_interaction_t& pointer_interaction() override
    {
        return *this;
    }

    // the frame sits around the client, whose surface starts at (0, 0)
    wf::point_t origin() const
    {
        return {-frame.left, -frame.top};
    }

    wf::geometry_t get_bounding_box() override
    {
        return {(double)(origin().x - pad_left), (double)(origin().y - pad_top), (double)(frame.width + pad_left + pad_right),
            (double)(frame.height + pad_top + pad_bottom)};
    }

    void gen_render_instances(std::vector<wf::scene::render_instance_uptr>& instances,
        wf::scene::damage_callback push_damage, wf::output_t *output) override
    {
        instances.push_back(std::make_unique<instance_t>(this, push_damage, output));
    }

    std::optional<wf::scene::input_node_t> find_node_at(const wf::pointf_t& at) override
    {
        if (hidden)
        {
            return {};
        }

        wf::pointf_t local = {at.x - origin().x, at.y - origin().y};
        if (getenv("ZORIA_DECO_DEBUG"))
        {
            LOGI("zoria-deco: find_node_at ", at.x, ",", at.y, " local ", local.x, ",", local.y, " part ", (int)frame.hit(*look, local).part);
        }

        auto h = frame.hit(*look, local);
        if (h.part == PART_NONE)
        {
            return {};
        }

        current = h;          // the button handler may come without a motion first (enter is not always sent)
        return wf::scene::input_node_t{.node = this, .local_coords = at};
    }

    void resize(int width, int height)
    {
        auto f = frame_t::layout(*look, width, height);
        if ((f.width == frame.width) && (f.height == frame.height) && (f.top == frame.top) && (f.left == frame.left) &&
            (f.buttons.size() == frame.buttons.size()) && texture.get_texture())
        {
            return;
        }

        damage();
        frame = f;
        repaint();
    }

    void relayout()
    {
        frame = frame_t::layout(*look, frame.width, frame.height);
        repaint();
    }

    void set_active(bool active)
    {
        if (active != state.active)
        {
            state.active = active;
            repaint();
        }
    }

    void set_title(const std::string& title)
    {
        state.title = title;
        repaint();
    }

    void damage()
    {
        wf::scene::damage_node(shared_from_this(), get_bounding_box());
    }

    void repaint()
    {
        auto v = view.lock();
        if (!v || (frame.width <= 0) || (frame.height <= 0))
        {
            return;
        }

        double scale = v->get_output() ? v->get_output()->handle->scale : 1.0;
        int sdx = (int)look->num("shadow_dx", 0), sdy = (int)look->num("shadow_dy", 0);
        int blur = (int)std::ceil(look->num("shadow_blur", 0)), soft_dy = (int)look->num("shadow_soft_dy", 0);
        pad_left   = std::max({0, -sdx, blur});
        pad_right  = std::max({0, sdx, blur});
        pad_top    = std::max({0, -sdy, blur - soft_dy});
        pad_bottom = std::max({0, sdy, blur + soft_dy});
        auto surface = paint(*look, frame, state, scale, pad_left, pad_top, pad_right, pad_bottom);
        texture = wf::owned_texture_t{surface};
        cairo_surface_destroy(surface);
        painted_scale = scale;
        damage();
    }

    void check_scale()
    {
        auto v = view.lock();
        if (v && v->get_output() && (v->get_output()->handle->scale != painted_scale))
        {
            repaint();
        }
    }

    // ---- input
    static std::string cursor_for(uint32_t edges)
    {
        std::string name;
        name += (edges & WLR_EDGE_TOP) ? "n" : (edges & WLR_EDGE_BOTTOM) ? "s" : "";
        name += (edges & WLR_EDGE_LEFT) ? "w" : (edges & WLR_EDGE_RIGHT) ? "e" : "";
        return name.empty() ? "default" : name + "-resize";
    }

    // pointer positions come in the node's own coordinates, those of the client's surface: the frame starts at origin()
    void handle_pointer_motion(wf::pointf_t at, uint32_t) override
    {
        current = frame.hit(*look, {at.x - origin().x, at.y - origin().y});
        wf::get_core().set_cursor(current.part == PART_EDGE ? cursor_for(current.edges) : "default");
        std::string hover = current.part == PART_BUTTON ? current.button : "";
        if (hover != state.hover)
        {
            state.hover = hover;
            repaint();
        }
    }

    void handle_pointer_enter(wf::pointf_t at) override
    {
        handle_pointer_motion(at, 0);
    }

    void handle_pointer_leave() override
    {
        current = {};
        if (!state.hover.empty() || !state.pressed.empty())
        {
            state.hover.clear();
            state.pressed.clear();
            repaint();
        }
    }

    void handle_pointer_button(const wlr_pointer_button_event& ev) override
    {
        auto v = view.lock();
        if (getenv("ZORIA_DECO_DEBUG"))
        {
            LOGI("zoria-deco: button ", ev.button, " state ", (int)ev.state, " part ", (int)current.part, " ", current.button);
        }

        if (!v || (ev.button != BTN_LEFT))
        {
            return;
        }

        auto& wm = wf::get_core().default_wm;
        if (ev.state == WL_POINTER_BUTTON_STATE_PRESSED)
        {
            if (current.part == PART_BUTTON)
            {
                state.pressed = current.button;
                repaint();
                if ((current.button == "icon") && (last_button_press == "icon") && (ev.time_msec - last_title_press < 400))
                {
                    v->close(); // a double click on the window menu closes, as it did
                    return;
                }

                last_button_press = current.button;
                last_title_press  = ev.time_msec;
            } else if (current.part == PART_TITLE)
            {
                if ((last_button_press == "title") && (ev.time_msec - last_title_press < 400))
                {
                    wm->tile_request({v}, v->pending_tiled_edges() ? 0 : wf::TILED_EDGES_ALL);
                    last_button_press.clear();
                    return;
                }

                last_button_press = "title";
                last_title_press  = ev.time_msec;
                wm->move_request({v});
            } else if (current.part == PART_EDGE)
            {
                wm->resize_request({v}, current.edges);
            }

            return;
        }

        // released: a button acts if the pointer is still on it
        std::string was = state.pressed;
        state.pressed.clear();
        repaint();
        if (was.empty() || (current.part != PART_BUTTON) || (current.button != was))
        {
            return;
        }

        if (was == "close")
        {
            v->close();
        } else if (was == "maximize")
        {
            wm->tile_request({v}, v->pending_tiled_edges() ? 0 : wf::TILED_EDGES_ALL);
        } else if (was == "minimize")
        {
            wm->minimize_request({v}, true);
        }
    }

    const frame_t& get_frame() const
    {
        return frame;
    }
};

// ------------------------------------------------------------------------------------------------- one decorated window
class decorator_t;

// kept on the toplevel so a transaction can give it the frame's margins
struct margins_data_t : public wf::custom_data_t
{
    decorator_t *deco;
};

class decorator_t : public wf::custom_data_t
{
  public:
    wayfire_toplevel_view view;
    const look_t *look;
    std::shared_ptr<deco_node_t> node;
    std::shared_ptr<dim_node_t> dim;

    wf::signal::connection_t<wf::view_activated_state_signal> on_activated = [=, this] (auto*)
    {
        node->set_active(view->activated);
        update_dim();
    };
    wf::signal::connection_t<wf::view_title_changed_signal> on_title = [=, this] (auto*)
    {
        node->set_title(view->get_title());
    };
    wf::signal::connection_t<wf::view_geometry_changed_signal> on_geometry = [=, this] (auto*)
    {
        update_size();
    };
    wf::signal::connection_t<wf::view_fullscreen_signal> on_fullscreen = [=, this] (auto*)
    {
        update_size();
    };

    dialog_opening_t dialog;
    wf::signal::connection_t<wf::view_parent_changed_signal> on_parent = [=, this] (auto*)
    {
        if (view->parent && view->toplevel())
        {
            dialog.begin(view->toplevel()->pending());
            apply_margins();
        }
    };
    wf::signal::connection_t<wf::view_set_output_signal> on_output = [=, this] (auto*)
    {
        if (view->parent && view->get_output() && view->toplevel() && dialog.until > dialog_opening_t::clock::now())
            apply_margins();
    };

    decorator_t(wayfire_toplevel_view v, const look_t *l) : view(v), look(l)
    {
        node = std::make_shared<deco_node_t>(v, l);
        dim  = std::make_shared<dim_node_t>();
        wf::scene::add_back(view->get_surface_root_node(), node);
        wf::scene::add_front(view->get_surface_root_node(), dim);
        view->connect(&on_activated);
        view->connect(&on_title);
        view->connect(&on_geometry);
        view->connect(&on_fullscreen);
        view->connect(&on_parent);
        view->connect(&on_output);
        auto data = std::make_unique<margins_data_t>();
        data->deco = this;
        view->toplevel()->store_data(std::move(data));
        node->set_active(view->activated);
        update_size();
        update_dim();
        if (view->parent) dialog.begin(view->toplevel()->pending());
        apply_margins();
    }

    ~decorator_t()
    {
        wf::scene::remove_child(node);
        wf::scene::remove_child(dim);
        if (auto toplevel = view->toplevel())
        {
            toplevel->erase_data<margins_data_t>();
            if (view->is_mapped())                  // still on screen (the plugin unloads): give the client its full size back
            {
                toplevel->pending().margins = {0, 0, 0, 0};
                wf::get_core().tx_manager->schedule_object(toplevel);
            }
        }
    }

    wf::decoration_margins_t margins(bool fullscreen) const
    {
        if (fullscreen)
        {
            return {0, 0, 0, 0};
        }

        int b = look->border();
        return {(double)b, (double)b, (double)b, (double)(b + look->title_height())};
    }

    void configure()
    {
        auto top = view->toplevel();
        auto& pending = top->pending();
        const auto frame = margins(pending.fullscreen);
        if (view->parent && view->get_output() && dialog.until > dialog_opening_t::clock::now())
            dialog.fit(pending, frame, view->get_output()->workarea->get_workarea(),
                top->get_min_size(), top->get_max_size());
        pending.margins = frame;
    }

    void apply_margins()
    {
        configure();
        wf::get_core().tx_manager->schedule_object(view->toplevel());
    }

    void update_size()
    {
        auto& cur = view->toplevel()->current();
        node->hidden = cur.fullscreen;
        auto g = cur.geometry;
        node->resize(g.width, g.height);
        node->check_scale();
        auto& f = node->get_frame();                     // the client's size, from the frame (margins may still be pending)
        dim->size = {std::max(0, f.width - f.left - f.right), std::max(0, f.height - f.top - f.bottom)};
        wf::scene::damage_node(dim, dim->get_bounding_box());
    }

    void update_dim()
    {
        double want = view->activated ? 0 : look->num("dim_inactive", 0);
        if (want != dim->alpha)
        {
            dim->alpha = want;
            wf::scene::damage_node(dim, dim->get_bounding_box());
        }
    }

    void restyle()
    {
        node->relayout();
        update_dim();
        apply_margins();
    }
};

// ------------------------------------------------------------------------------------------------- the plugin
class plugin_t : public wf::plugin_interface_t
{
    look_t look;

    // Windows that draw their own frame: the shell's floating panels (their titles end in a zero-width space, the
    // same mark labwc's rule keys on) and the apps named in ignore_app_ids.
    bool own_frame(wayfire_toplevel_view view) const
    {
        static const std::string mark = "\xE2\x80\x8B";
        const std::string title = view->get_title();
        if (title.size() >= mark.size() && title.compare(title.size() - mark.size(), mark.size(), mark) == 0)
        {
            return true;
        }
        const std::string ids = "," + look.str("ignore_app_ids") + ",";
        const std::string app = view->get_app_id();
        return !app.empty() && ids.find("," + app + ",") != std::string::npos;
    }

    void decorate(wayfire_toplevel_view view)
    {
        if (!view || !view->toplevel())
        {
            return;
        }

        bool want = view->should_be_decorated() && view->is_mapped() && !own_frame(view);
        bool has  = view->has_data<decorator_t>();
        if (want && !has)
        {
            view->store_data(std::make_unique<decorator_t>(view, &look));
        } else if (!want && has)
        {
            view->erase_data<decorator_t>();
        }
    }

    wf::signal::connection_t<wf::view_mapped_signal> on_mapped = [=, this] (wf::view_mapped_signal *ev)
    {
        decorate(wf::toplevel_cast(ev->view));
    };

    // the frame goes when the window does, while the view is still whole
    wf::signal::connection_t<wf::view_unmapped_signal> on_unmapped = [=, this] (wf::view_unmapped_signal *ev)
    {
        auto toplevel = wf::toplevel_cast(ev->view);
        if (toplevel && toplevel->has_data<decorator_t>())
        {
            toplevel->erase_data<decorator_t>();
        }
    };

    wf::signal::connection_t<wf::view_decoration_state_updated_signal> on_decoration_state = [=, this] (auto *ev)
    {
        decorate(wf::toplevel_cast(ev->view));
    };

    wf::signal::connection_t<wf::txn::new_transaction_signal> on_new_tx = [=, this] (wf::txn::new_transaction_signal *ev)
    {
        for (auto& obj : ev->tx->get_objects())
        {
            auto toplevel = std::dynamic_pointer_cast<wf::toplevel_t>(obj);
            if (!toplevel)
            {
                continue;
            }

            if (auto data = toplevel->get_data<margins_data_t>())
            {
                data->deco->configure();
            }
        }
    };

    wf::signal::connection_t<wf::reload_config_signal> on_reload = [=, this] (auto*)
    {
        look = load_look();
        for (auto& view : wf::get_core().get_all_views())
        {
            auto toplevel = wf::toplevel_cast(view);
            if (toplevel && toplevel->has_data<decorator_t>())
            {
                toplevel->get_data<decorator_t>()->restyle();
            }
        }
    };

    shelf_t shelf;                  // the minimised windows in the grid of desktops (shelf.hpp)

  public:
    void init() override
    {
        look = load_look();
        shelf.init();
        LOGI("zoria-deco: frames from ", conf_path(), " (", look.raw.size(), " keys)");
        wf::get_core().connect(&on_mapped);
        wf::get_core().connect(&on_unmapped);
        wf::get_core().connect(&on_decoration_state);
        wf::get_core().connect(&on_reload);
        wf::get_core().tx_manager->connect(&on_new_tx);
        for (auto& view : wf::get_core().get_all_views())
        {
            decorate(wf::toplevel_cast(view));
        }
    }

    void fini() override
    {
        shelf.fini();
        for (auto& view : wf::get_core().get_all_views())
        {
            auto toplevel = wf::toplevel_cast(view);
            if (toplevel && toplevel->has_data<decorator_t>())
            {
                toplevel->erase_data<decorator_t>();
            }
        }
    }
};
}

DECLARE_WAYFIRE_PLUGIN(zoria::plugin_t);
