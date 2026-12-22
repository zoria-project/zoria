#pragma once
// The grid of desktops (Super+G, Wayfire's expo) with the minimised windows too: expo has no option for them (scale has),
// so while it is open each stands small in a row at the foot of its desktop, in front of the open windows. A
// click on one goes to that desktop, as anywhere in the grid, and brings the window back. When the grid closes everything
// is as it was: Wayfire counts how often a node is switched on, so ours is one more while the grid is open, then one less.
#include <linux/input-event-codes.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <vector>
#include <wayfire/core.hpp>
#include <wayfire/output.hpp>
#include <wayfire/plugins/common/util.hpp>
#include <wayfire/scene-operations.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/view-transform.hpp>
#include <wayfire/view-helpers.hpp>
#include <wayfire/window-manager.hpp>
#include <wayfire/workarea.hpp>
#include <wayfire/workspace-set.hpp>

namespace zoria
{
// How small a window stands and where its middle is: `count` in a row, the `index`th of them, on a desktop whose free
// area is `area`. None is wider or higher than a sixth of the area, nor larger than it is.
struct shelf_place_t { double x, y, scale; };
inline shelf_place_t shelf_place(const wf::geometry_t& area, double width, double height, int index, int count)
{
    const double gap  = area.width * 0.012;
    const double cell = std::min(area.width / 6.0, (area.width * 0.94 - gap * (count - 1)) / std::max(1, count));
    const double tall = area.height / 6.0;
    const double scale = std::min({1.0, cell / std::max(1.0, width), tall / std::max(1.0, height)});
    const double row   = cell * count + gap * (count - 1);
    return {area.x + (area.width - row) / 2 + (cell + gap) * index + cell / 2, area.y + area.height - gap - tall / 2, scale};
}

// The window's own transform while it is on the shelf. The grid's own dragging does not find it: it is there to be seen and clicked.
class shelved_node_t : public wf::scene::view_2d_transformer_t
{
  public:
    using view_2d_transformer_t::view_2d_transformer_t;
    std::optional<wf::scene::input_node_t> find_node_at(const wf::pointf_t&) override
    {
        return {};
    }
};

class shelf_t
{
    static constexpr const char *NAME = "zoria-shelf";
    struct shelved_t
    {
        wf::point_t desktop;
        wf::geometry_t box;                 // on its desktop
    };

    wf::output_t *output = nullptr;         // where the grid is open
    std::map<wayfire_toplevel_view, shelved_t> shelved;
    wayfire_toplevel_view pressed = nullptr, chosen = nullptr;

    // where windows go, less what floats over its foot without keeping the place: the dock
    wf::geometry_t free_area() const
    {
        auto area = output->workarea->get_workarea();
        const auto size = output->get_relative_geometry();
        for (auto& view : wf::get_core().get_all_views())
        {
            if (!view->is_mapped() || view->get_output() != output || view->role != wf::VIEW_ROLE_DESKTOP_ENVIRONMENT) continue;
            const auto layer = wf::get_view_layer(view);
            if (!layer || (*layer != wf::scene::layer::TOP && *layer != wf::scene::layer::BOTTOM)) continue;
            const auto box = view->get_bounding_box();
            if (box.y > size.height * 0.6 && box.y + box.height > size.height - 40 && box.x < size.width / 2 &&
                box.x + box.width > size.width / 2) area.height = std::min(area.height, box.y - area.y);
        }
        return area;
    }

    void put(wayfire_toplevel_view view, wf::point_t desktop, int index, int count)
    {
        const auto g    = view->get_geometry();
        const auto size = output->get_relative_geometry();
        const auto now  = output->wset()->get_current_workspace();
        const auto at   = shelf_place(free_area(), g.width, g.height, index, count);

        // the transform scales about the middle of all that is drawn (frame and shadow), which is not quite the window's own
        const auto all  = view->get_transformed_node()->get_bounding_box();
        const double mx = all.x + all.width / 2, my = all.y + all.height / 2;
        const double wx = g.x + g.width / 2, wy = g.y + g.height / 2;
        auto small = std::make_shared<shelved_node_t>(view);
        small->scale_x = small->scale_y = at.scale;
        small->translation_x = at.x + (desktop.x - now.x) * size.width - mx - (wx - mx) * at.scale;
        small->translation_y = at.y + (desktop.y - now.y) * size.height - my - (wy - my) * at.scale;
        small->alpha = 0.92;                                        // over an open window it must stay readable
        view->get_transformed_node()->add_transformer(small, wf::TRANSFORMER_2D, NAME);

        wf::scene::raise_to_front(view->get_root_node());
        wf::scene::set_node_enabled(view->get_root_node(), true);
        shelved[view] = {desktop, {at.x - g.width * at.scale / 2, at.y - g.height * at.scale / 2, g.width * at.scale, g.height * at.scale}};
        view->damage();
    }

    void take(wayfire_toplevel_view view)
    {
        if (!shelved.erase(view)) return;
        view->damage();
        view->get_transformed_node()->rem_transformer<shelved_node_t>(NAME);
        wf::scene::set_node_enabled(view->get_root_node(), false);
        if (pressed == view) pressed = nullptr;
    }

    void open(wf::output_t *where)
    {
        close();
        output = where;
        output->connect(&on_minimized);
        chosen = pressed = nullptr;
        std::map<std::pair<int, int>, std::vector<wayfire_toplevel_view>> desktops;
        for (auto& view : output->wset()->get_views(wf::WSET_MAPPED_ONLY))
        {
            if (!view->minimized || view->parent) continue;
            const auto ws = output->wset()->get_view_main_workspace(view);
            desktops[{ws.x, ws.y}].push_back(view);
        }
        for (auto& [ws, views] : desktops)
            for (size_t i = 0; i < views.size(); i++) put(views[i], {ws.first, ws.second}, i, views.size());
    }

    void close()
    {
        while (!shelved.empty()) take(shelved.begin()->first);
        on_minimized.disconnect();
        output = nullptr;
    }

    // the window on the shelf under the pointer: the grid shows all desktops, scaled alike, in the middle of the screen
    wayfire_toplevel_view under_pointer() const
    {
        if (!output) return nullptr;
        const auto screen = output->get_layout_geometry();
        const auto grid   = output->wset()->get_workspace_grid_size();
        const auto cursor = wf::get_core().get_cursor_position();
        const double most = std::max(grid.width, grid.height);
        const double x = (cursor.x - screen.x - screen.width * (most - grid.width) / most / 2) * most;
        const double y = (cursor.y - screen.y - screen.height * (most - grid.height) / most / 2) * most;
        const int dx = std::floor(x / screen.width), dy = std::floor(y / screen.height);
        const double slack = screen.width / 100.0;                // the grid's gaps between desktops
        for (auto& [view, at] : shelved)
        {
            const double lx = x - dx * screen.width, ly = y - dy * screen.height;
            if (at.desktop.x == dx && at.desktop.y == dy && lx > at.box.x - slack && lx < at.box.x + at.box.width + slack &&
                ly > at.box.y - slack && ly < at.box.y + at.box.height + slack) return view;
        }
        return nullptr;
    }

    wf::signal::connection_t<wf::output_plugin_activated_changed_signal> on_plugin = [=, this] (wf::output_plugin_activated_changed_signal *ev)
    {
        if (ev->plugin_name != "expo" || !ev->output) return;
        if (ev->activated) { open(ev->output); return; }
        if (ev->output != output) return;
        auto back = chosen;
        chosen = nullptr;
        close();
        if (back) wf::get_core().default_wm->minimize_request(back, false);
        if (back) wf::get_core().default_wm->focus_raise_view(back);
    };
    wf::signal::connection_t<wf::view_unmapped_signal> on_unmapped = [=, this] (wf::view_unmapped_signal *ev)
    {
        auto view = wf::toplevel_cast(ev->view);
        if (!view) return;
        if (chosen == view) chosen = nullptr;
        take(view);
    };
    wf::signal::connection_t<wf::view_minimized_signal> on_minimized = [=, this] (wf::view_minimized_signal *ev)
    {
        if (ev->view && !ev->view->minimized) take(ev->view);     // brought back some other way, from the dock
    };
    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_button_event>> on_button =
        [=, this] (wf::input_event_signal<wlr_pointer_button_event> *ev)
    {
        if (shelved.empty() || ev->event->button != BTN_LEFT) return;
        if (ev->event->state == WL_POINTER_BUTTON_STATE_PRESSED) { pressed = under_pointer(); return; }
        chosen  = pressed && under_pointer() == pressed ? pressed : nullptr;
        pressed = nullptr;
    };

  public:
    void init()
    {
        wf::get_core().connect(&on_plugin);
        wf::get_core().connect(&on_unmapped);
        wf::get_core().connect(&on_button);
    }

    void fini()
    {
        on_plugin.disconnect();
        on_unmapped.disconnect();
        on_minimized.disconnect();
        on_button.disconnect();
        close();
    }
};
}
