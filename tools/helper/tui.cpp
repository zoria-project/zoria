// tui.cpp — one full-screen page of choices in the terminal, for the installer (install.sh). The installer asks its
// questions one page at a time; each page is this program run once:
//
//   revish-helper tui --mode multi|one|confirm --title T [--about S] [--step N] [--steps "A|B|C"] [--input FILE]
//
// The page is drawn on /dev/tty (so the caller can take the answer from stdout) on the terminal's other screen, and
// the terminal is put back whatever way the page ends. The input is one entry a line, tab-separated:
//   H <TAB> heading                              a heading inside the list
//   I <TAB> id <TAB> label <TAB> words <TAB> flags   an entry; flags: "installed", "on" (picked to start with), "warn"
//   T <TAB> text                                 a line of text above the list (confirm: the plan)
// The answer, on stdout: the ids picked, one a line (one: a single id; confirm: the id of the button).
// Exit 0: answered. Exit 1: the user left (q, Esc, Ctrl+C). Exit 2: no terminal to draw on (the caller asks in plain
// lines instead).
//
// Keys: Up/Down or k/j, PgUp/PgDn, Home/End, Space (multi: pick; one: choose), a (all), n (none), Enter (go on).
#include "common.hpp"
#include "adapters/login.hpp"

#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#include <vector>

namespace tui {
using namespace helper;
namespace {

struct Entry {
    char kind = 'I';                 // H, I
    std::string id, label, words;
    bool installed = false, on = false, warn = false;
};

int tty = -1;
termios saved{};
bool rawOn = false;
volatile sig_atomic_t resized = 0, stopped = 0;

void out(const std::string& s) { size_t off = 0; while (off < s.size()) { ssize_t n = write(tty, s.data() + off, s.size() - off); if (n <= 0) break; off += size_t(n); } }
void restore() {
    if (!rawOn) return;
    out("\x1b[0m\x1b[?25h\x1b[?1049l");
    tcsetattr(tty, TCSAFLUSH, &saved);
    rawOn = false;
}
void onSignal(int s) { if (s == SIGWINCH) resized = 1; else stopped = 1; }

// ---- text: width in cells (UTF-8, one cell a code point, two for CJK), cut and wrap
int cells(const std::string& s) {
    int n = 0;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        unsigned cp = c;
        int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
        if (len == 2) cp = c & 0x1f; else if (len == 3) cp = c & 0x0f; else if (len == 4) cp = c & 0x07;
        for (int k = 1; k < len && i + k < s.size(); k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3f);
        n += (cp >= 0x1100 && cp <= 0x115f) || (cp >= 0x2e80 && cp <= 0xa4cf) || (cp >= 0xac00 && cp <= 0xd7a3) || (cp >= 0xff00 && cp <= 0xff60) ? 2 : 1;
        i += len;
    }
    return n;
}
std::string cut(const std::string& s, int width) {
    if (width <= 0) return "";
    if (cells(s) <= width) return s;
    std::string r;
    int n = 0;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
        std::string ch = s.substr(i, len);
        int w = cells(ch);
        if (n + w > width - 1) break;
        r += ch; n += w; i += len;
    }
    return r + "…";
}
std::string pad(const std::string& s, int width) { std::string r = cut(s, width); int n = cells(r); if (n < width) r += std::string(width - n, ' '); return r; }
std::vector<std::string> wrap(const std::string& text, int width) {
    std::vector<std::string> lines;
    if (width < 8) width = 8;
    std::string line;
    size_t i = 0;
    while (i <= text.size()) {
        size_t j = text.find(' ', i);
        if (j == std::string::npos) j = text.size();
        std::string word = text.substr(i, j - i);
        if (!word.empty()) {
            if (!line.empty() && cells(line) + 1 + cells(word) > width) { lines.push_back(line); line.clear(); }
            while (cells(word) > width) {
                // Split long paths at character boundaries, never at a byte offset.
                std::string part = cut(word, width);
                part.resize(part.size() - std::string("…").size());
                lines.push_back(part);
                word.erase(0, part.size());
            }
            line += (line.empty() ? "" : " ") + word;
        }
        i = j + 1;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

// ---- colours: the shell's own (STANDARD: a dark ground, warm white ink, the orange accent), true colour
const char* INK = "\x1b[38;2;232;230;225m";
const char* DIM = "\x1b[38;2;150;148;142m";
const char* FAINT = "\x1b[38;2;96;95;92m";
const char* ACC = "\x1b[38;2;242;140;40m";
const char* GREEN = "\x1b[38;2;126;200;140m";
const char* AMBER = "\x1b[38;2;232;190;90m";
const char* SELBG = "\x1b[48;2;52;42;30m";
const char* BARBG = "\x1b[48;2;242;140;40m\x1b[38;2;20;16;10m";
const char* BOLD = "\x1b[1m";
const char* OFF = "\x1b[0m";

std::string at(int row, int col) { return "\x1b[" + std::to_string(row) + ";" + std::to_string(col) + "H"; }

// Render actual preset colours, accepting only RGB hex strings.
std::string swatch(const std::string& hex, int width) {
    if (hex.size() != 7 || hex[0] != '#' || hex.find_first_not_of("0123456789ABCDEFabcdef", 1) != std::string::npos) return "";
    unsigned rgb = std::strtoul(hex.c_str() + 1, nullptr, 16);
    return "\x1b[48;2;" + std::to_string(rgb >> 16) + ";" + std::to_string((rgb >> 8) & 255)
        + ";" + std::to_string(rgb & 255) + "m" + std::string(width, ' ') + OFF;
}

struct Page {
    std::string mode = "multi", title, about, steps;
    int step = 0;
    std::vector<Entry> list;
    std::vector<std::string> text;
    int cur = -1, top = 0, scroll = 0, scrollMax = 0, pageSize = 1;
    bool tooSmall = false;
    js::Value looks;

    bool pickable(int i) const { return i >= 0 && i < int(list.size()) && list[i].kind == 'I'; }
    void move(int by) {
        int i = cur;
        for (;;) { i += by; if (i < 0 || i >= int(list.size())) return; if (pickable(i)) { cur = i; return; } }
    }
    void edge(bool first) {
        if (first) { for (int i = 0; i < int(list.size()); i++) if (pickable(i)) { cur = i; return; } }
        else for (int i = int(list.size()) - 1; i >= 0; i--) if (pickable(i)) { cur = i; return; }
    }
    int picked() const { int n = 0; for (auto& e : list) n += e.kind == 'I' && e.on; return n; }

    void draw() {
        winsize ws{};
        ioctl(tty, TIOCGWINSZ, &ws);
        int W = ws.ws_col ? ws.ws_col : 100, H = ws.ws_row ? ws.ws_row : 30;
        std::string s = "\x1b[0m\x1b[2J";
        tooSmall = W < 60 || H < 16;
        if (tooSmall) { s += at(1, 1) + std::string(INK) + "The window is too small for this page (60 x 16 at least)."; out(s); return; }
        const int width = std::min(W - 4, 118), left = (W - width) / 2 + 1;
        // the head: the mark, where you are among the steps
        s += at(2, left) + std::string(BARBG) + BOLD + " ZORIA " + OFF + std::string(DIM) + "  SETUP" + OFF;
        if (!steps.empty()) {
            std::vector<std::string> names = split(steps, '|');
            std::string chips;
            int used = 0;
            for (size_t i = 0; i < names.size(); i++) {
                bool here = int(i) + 1 == step, done = int(i) + 1 < step;
                std::string chip = std::to_string(i + 1) + " " + names[i];
                used += cells(chip) + 3;
                chips += std::string(here ? ACC : done ? GREEN : FAINT) + (here ? BOLD : "") + (done ? "✓ " : here ? "▸ " : "· ") + chip + OFF + " ";
            }
            int room = width - 22;
            if (used <= room) s += at(2, left + width - used) + chips;
            else s += at(2, left + width - 12) + std::string(ACC) + "step " + std::to_string(step) + " of " + std::to_string(names.size()) + OFF;
        }
        const int stages = steps.empty() ? 1 : int(split(steps, '|').size());
        for (int i = 0; i < stages; ++i) {
            const int start = i * width / stages, end = (i + 1) * width / stages;
            s += at(3, left + start) + (i + 1 < step ? GREEN : i + 1 == step ? ACC : FAINT);
            for (int j = start; j < end - 1; ++j) s += i + 1 <= step ? "━" : "─";
            s += OFF;
        }
        int row = 5;
        s += at(row++, left) + std::string(INK) + BOLD + cut(title, width) + OFF;
        for (auto& l : wrap(about, width)) {
            if (row >= H - 8) break;
            s += at(row++, left) + std::string(DIM) + l + OFF;
        }
        row++;
        if (!text.empty()) {
            std::vector<std::string> lines;
            for (const auto& t : text) {
                auto parts = wrap(t, width - 4);
                lines.insert(lines.end(), parts.begin(), parts.end());
            }
            pageSize = std::max(1, H - row - 7);
            scrollMax = std::max(0, int(lines.size()) - pageSize);
            scroll = std::min(scroll, scrollMax);
            for (int i = scroll; i < int(lines.size()) && i < scroll + pageSize; ++i)
                s += at(row++, left) + ACC + "│  " + INK + lines[i] + OFF;
            if (scrollMax) {
                std::string hint = "PgUp/PgDn  " + std::to_string(scroll + 1) + "–"
                    + std::to_string(scroll + pageSize) + " / " + std::to_string(lines.size());
                s += at(row, left + width - cells(hint)) + AMBER + hint + OFF;
            }
            row++;
        }
        // the list on the left, what the entry under the bar is on the right
        const bool side = mode != "confirm" && width >= 92;
        const int listW = side ? width * 58 / 100 : width, sideX = left + listW + 3, sideW = width - listW - 3;
        const int rows = std::max(3, H - row - 3);
        top = std::min(top, std::max(0, int(list.size()) - rows));
        if (cur < top) top = cur;
        if (cur >= top + rows) top = cur - rows + 1;
        if (top > 0 && list[top].kind == 'I' && list[top - 1].kind == 'H' && cur < top + rows - 1) top--;       // keep its heading in sight
        if (top < 0) top = 0;
        for (int i = top; i < int(list.size()) && i < top + rows; i++) {
            const Entry& e = list[i];
            std::string line;
            if (e.kind == 'H') line = std::string(ACC) + BOLD + pad(e.label, listW) + OFF;
            else if (mode == "confirm") {
                bool sel = i == cur;
                int label = std::min(28, listW / 2);
                line = std::string(sel ? BARBG : "") + (sel ? BOLD : "") + (sel ? " ▸ " : "   ")
                    + pad(e.label, label) + OFF + "  " + DIM + cut(e.words, listW - label - 5) + OFF;
            } else {
                bool sel = i == cur;
                std::string box = mode == "one" ? (e.on ? "(●)" : "( )") : (e.on ? "[✓]" : "[ ]");
                std::string mark = e.installed ? "installed" : e.warn ? "experimental" : "";
                int labelW = std::min(26, listW - 8 - (mark.empty() ? 0 : cells(mark) + 1));
                int wordsW = side ? 0 : listW - 8 - labelW - (mark.empty() ? 0 : cells(mark) + 2);
                line = std::string(sel ? SELBG : "") + (sel ? ACC : FAINT) + (sel ? "▌" : " ") + " " + (e.on ? ACC : DIM) + box + " " + (sel ? INK : e.on ? INK : DIM) + (sel ? BOLD : "") + pad(e.label, labelW) + "\x1b[22m";
                int usedW = 6 + labelW;
                if (wordsW > 6) { line += std::string(" ") + DIM + pad(e.words, wordsW); usedW += 1 + wordsW; }
                int gap = listW - usedW - cells(mark);
                line += std::string(std::max(0, gap), ' ') + (e.installed ? GREEN : AMBER) + mark + OFF;
            }
            s += at(row + i - top, left) + line;
        }
        if (top > 0) s += at(row - 1, left + listW - 6) + std::string(FAINT) + "▲ more" + OFF;
        if (top + rows < int(list.size())) s += at(row + rows, left + listW - 6) + std::string(FAINT) + "▼ more" + OFF;
        if (side && pickable(cur)) {
            const Entry& e = list[cur];
            int r = row;
            for (int i = row - 1; i < row + rows; i++) s += at(i, sideX - 2) + std::string(FAINT) + "│" + OFF;
            s += at(r++, sideX) + std::string(INK) + BOLD + cut(e.label, sideW) + OFF;
            for (const auto& look : looks.a) {
                if (look["name"].str() != e.id || rows < 7) continue;
                const auto& v = look["values"];
                if (*ACC) {
                    s += at(r++, sideX);
                    for (auto key : {"theme.bg", "theme.bgRaised", "theme.fgDim", "theme.fg", "theme.accent", "theme.critical"})
                        s += swatch(v[key].str(), sideW / 6);
                }
                std::string font = v["theme.font"].str();
                if (!font.empty()) s += at(r++, sideX) + DIM + cut(font, sideW) + OFF;
                break;
            }
            if (e.installed) s += at(r++, sideX) + std::string(GREEN) + "on this computer already" + OFF;
            if (e.warn) s += at(r++, sideX) + std::string(AMBER) + "experimental" + OFF;
            r++;
            for (auto& l : wrap(e.words.empty() ? "No description." : e.words, sideW)) { if (r >= row + rows) break; s += at(r++, sideX) + std::string(DIM) + l + OFF; }
            if (e.id != e.label && mode == "multi" && r < row + rows - 1) { r++; s += at(r++, sideX) + std::string(FAINT) + cut("package: " + e.id, sideW) + OFF; }
        }
        // the foot: what the keys do, how many are picked
        std::string keys = mode == "multi" ? "↑↓ move   Space pick   a all   n none   Enter go on   q leave"
                         : mode == "one" ? "↑↓ move   Enter choose   q leave" : "↑↓ move   Enter choose   q leave";
        if (mode == "multi" && width < cells(keys) + 14)
            keys = "↑↓ move  Space pick  Enter next  q leave";
        s += at(H - 1, left) + std::string(FAINT);
        for (int i = 0; i < width; i++) s += "─";
        s += OFF + at(H, left) + DIM + cut(keys, width - 14) + OFF;
        if (mode == "multi") { std::string n = std::to_string(picked()) + " picked"; s += at(H, left + width - cells(n)) + std::string(ACC) + n + OFF; }
        out(s);
    }
};

int readKey() {                     // a key, or 0 when a signal interrupted the wait
    unsigned char c;
    ssize_t n = read(tty, &c, 1);
    if (n <= 0) return 0;
    if (c != 0x1b) return c;
    // an escape sequence follows at once; a lone Escape does not
    termios quick; tcgetattr(tty, &quick); termios was = quick;
    quick.c_cc[VMIN] = 0; quick.c_cc[VTIME] = 1;
    tcsetattr(tty, TCSANOW, &quick);
    unsigned char seq[6] = {0};
    int len = 0;
    while (len < 5 && read(tty, &seq[len], 1) == 1) { len++; if (len >= 2 && ((seq[len - 1] >= 'A' && seq[len - 1] <= 'Z') || seq[len - 1] == '~')) break; }
    tcsetattr(tty, TCSANOW, &was);
    if (len == 0) return 0x1b;
    if (seq[0] != '[' && seq[0] != 'O') return -1;
    switch (seq[len - 1]) {
        case 'A': return 1001; case 'B': return 1002; case 'H': return 1005; case 'F': return 1006;
        case '~': return seq[1] == '5' ? 1003 : seq[1] == '6' ? 1004 : seq[1] == '1' || seq[1] == '7' ? 1005 : seq[1] == '4' || seq[1] == '8' ? 1006 : -1;
    }
    return -1;
}

}  // namespace

int main(const std::vector<std::string>& args) {
    Page p;
    std::string input;
    for (size_t i = 0; i < args.size(); i++) {
        auto next = [&]() { return i + 1 < args.size() ? args[++i] : std::string(); };
        if (args[i] == "--mode") p.mode = next();
        else if (args[i] == "--title") p.title = next();
        else if (args[i] == "--about") p.about = next();
        else if (args[i] == "--steps") p.steps = next();
        else if (args[i] == "--step") p.step = atoi(next().c_str());
        else if (args[i] == "--input") input = next();
    }
    std::string data;
    if (input.empty() || !readFile(input, data)) { fprintf(stderr, "revish-helper tui: --input FILE is needed\n"); return 2; }
    for (auto& line : split(data, '\n')) {
        if (line.empty()) continue;
        std::vector<std::string> f = split(line, '\t');
        if (f[0] == "T") { p.text.push_back(f.size() > 1 ? f[1] : ""); continue; }
        Entry e;
        e.kind = f[0] == "H" ? 'H' : 'I';
        if (e.kind == 'H') {
            if (!p.list.empty()) p.list.push_back(Entry{'H', "", "", ""});      // air above a heading
            e.label = f.size() > 1 ? f[1] : "";
            p.list.push_back(e);
            continue;
        }
        if (f.size() < 2 || f[1].empty()) continue;
        e.id = f[1];
        e.label = f.size() > 2 && !f[2].empty() ? f[2] : f[1];
        e.words = f.size() > 3 ? f[3] : "";
        std::string flags = f.size() > 4 ? " " + f[4] + " " : "";
        e.installed = flags.find(" installed ") != std::string::npos;
        e.on = flags.find(" on ") != std::string::npos;
        e.warn = flags.find(" warn ") != std::string::npos;
        p.list.push_back(e);
    }
    p.edge(true);
    if (p.mode == "one") for (int i = 0; i < int(p.list.size()); i++) if (p.list[i].kind == 'I' && p.list[i].on) { p.cur = i; break; }
    if (p.cur < 0) { fprintf(stderr, "revish-helper tui: nothing to choose from\n"); return 2; }

    if (p.step == 2 && p.mode == "one") p.looks = presets::load();
    if (!env("NO_COLOR").empty()) INK = DIM = FAINT = ACC = GREEN = AMBER = SELBG = BARBG = "";
    tty = open("/dev/tty", O_RDWR | O_CLOEXEC);
    if (tty < 0 || tcgetattr(tty, &saved) != 0) return 2;
    termios raw = saved;
    raw.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
    raw.c_iflag &= ~(IXON | ICRNL);
    raw.c_cc[VMIN] = 1; raw.c_cc[VTIME] = 0;
    struct sigaction sa{};
    sa.sa_handler = onSignal;                    // no SA_RESTART: a resize wakes the read
    sigaction(SIGWINCH, &sa, nullptr); sigaction(SIGTERM, &sa, nullptr); sigaction(SIGHUP, &sa, nullptr); sigaction(SIGINT, &sa, nullptr);
    tcsetattr(tty, TCSAFLUSH, &raw);
    rawOn = true;
    atexit(restore);
    out("\x1b[?1049h\x1b[?25l");

    bool done = false, left = false;
    p.draw();
    while (!done && !left) {
        int k = readKey();
        if (stopped) { left = true; break; }
        if (resized) { resized = 0; p.draw(); if (k == 0) continue; }
        if (p.tooSmall && k != 'q' && k != 0x1b && k != 3) continue;
        if (p.scrollMax && (k == 1003 || k == 1004)) {
            p.scroll = std::clamp(p.scroll + (k == 1003 ? -p.pageSize : p.pageSize), 0, p.scrollMax);
            p.draw();
            continue;
        }
        switch (k) {
            case 0: continue;
            case 1001: case 'k': p.move(-1); break;
            case 1002: case 'j': p.move(1); break;
            case 1003: for (int i = 0; i < 8; i++) p.move(-1); break;
            case 1004: for (int i = 0; i < 8; i++) p.move(1); break;
            case 1005: case 'g': p.edge(true); break;
            case 1006: case 'G': p.edge(false); break;
            case ' ':
                if (p.mode == "multi") p.list[p.cur].on = !p.list[p.cur].on;
                else if (p.mode == "one") { for (auto& e : p.list) e.on = false; p.list[p.cur].on = true; }
                break;
            case 'a': if (p.mode == "multi") for (auto& e : p.list) if (e.kind == 'I') e.on = true; break;
            case 'n': if (p.mode == "multi") for (auto& e : p.list) e.on = false; break;
            case '\r': case '\n':
                if (p.mode != "multi") { for (auto& e : p.list) e.on = false; p.list[p.cur].on = true; }
                done = true;
                break;
            case 'q': case 0x1b: case 3: left = true; break;
            default: break;
        }
        if (p.mode == "one") { for (auto& e : p.list) e.on = false; p.list[p.cur].on = true; }      // one choice: it is where the bar is
        if (!done && !left) p.draw();
    }
    restore();
    if (left) return 1;
    for (auto& e : p.list) if (e.kind == 'I' && e.on) printf("%s\n", e.id.c_str());
    return 0;
}

}  // namespace tui
