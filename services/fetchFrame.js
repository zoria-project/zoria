// fetchFrame.js: the preset's fetch in a terminal: the frame around the facts, in one of three layouts.
//   card    one frame, the name in its upper edge, the parts divided by lines
//   plates  a frame each for the system, the session and the machine
//   spine   no frame: one line down the side, a branch for each part
// integrations/fastfetch/logos/logos.json names the layout and the frame of each preset; FetchLogo.qml writes the result.
//
// The whole frame is printed first, with its labels, and the place under it is remembered; then every fact is put where
// it belongs. So a fact fastfetch cannot find leaves an empty place and never a broken frame, and two boxes can stand
// side by side. That needs a terminal that moves its cursor: for a pipe there is the plain config.jsonc.
.pragma library

const FRAMES = {
    round:  { tl: "╭─", tr: "─╮", h: "─", v: "│", l: "├─", r: "─┤", bl: "╰─", br: "─╯", mark: "○" },
    heart:  { tl: "╭─", tr: "─╮", h: "─", v: "│", l: "├─", r: "─┤", bl: "╰─", br: "─╯", mark: "♥" },
    dash:   { tl: "╭─", tr: "─╮", h: "─", v: "│", l: "├╌", r: "╌┤", bl: "╰─", br: "─╯", part: "╌", mark: "●" },
    double: { tl: "╔═", tr: "═╗", h: "═", v: "║", l: "╟─", r: "─╢", bl: "╚═", br: "═╝", part: "─", mark: "✦" },
    square: { tl: "┌─", tr: "─┐", h: "─", v: "│", l: "├─", r: "─┤", bl: "└─", br: "─┘", mark: "▪" },
    dots:   { tl: "┌┄", tr: "┄┐", h: "┄", v: "┆", l: "├┄", r: "┄┤", bl: "└┄", br: "┄┘", mark: "◇" },
    bevel:  { tl: "▛▀", tr: "▀▜", h: "▀", v: "▌", v2: "▐", l: "▌─", r: "─▐", bl: "▙▄", br: "▄▟", part: "─", low: "▄", mark: "■" }
}
const BARS = { slant: ["▰", "▱"], line: ["━", "─"], block: ["▄", "▄"] }     // half as high as the line, or two bars under each other are one lump

function widthOf(segs) { return segs.reduce((n, s) => n + s[0].length, 0) }
function plain(text) { return text.replace(/\$\d|\x1b\[[0-9;]*m/g, "") }

// the facts: how fastfetch is asked for each, cut to the room there is (w)
function facts(w, bar) {
    const cut = (name, n) => "{" + name + "~0," + Math.max(1, n) + "}"
    const f = (type, format, more) => Object.assign({ type: type, format: format }, more || {})
    return {
        title: f("title", cut("user-name", 14) + "@" + cut("host-name", 14) + " "),
        os: f("os", cut("name", w)), osArch: f("os", cut("name", w - 9) + "  {arch}"),
        kernel: f("kernel", cut("release", w)), packages: f("packages", cut("all", w)), uptime: f("uptime", cut("formatted", w)),
        wm: f("wm", cut("pretty-name", w)), shell: f("shell", cut("pretty-name", w - 6) + " " + cut("version", 5)), terminal: f("terminal", cut("pretty-name", w)),
        cpu: f("cpu", cut("name", w)),
        gpu: f("gpu", cut("name", w)), gpuDiscrete: f("gpu", cut("name", w), { hideType: "integrated" }), gpuBuiltIn: f("gpu", cut("name", w), { hideType: "discrete" }),
        memory: f("memory", "{percentage-bar}  {used~0,-4} / {total}"),
        disk: f("disk", "{size-percentage-bar}  {size-used~0,-4} / {size-total}", { folders: "/" })
    }
}
const swatches = mark => [[mark + " ", "31"], [mark + " ", "33"], [mark + " ", "32"], [mark + " ", "36"], [mark + " ", "35"], [mark + " ", "90"]]

// one page: rows of [text, colour], and the facts at their places in it
function Page() { return { rows: [], slots: [] } }
function put(page, row, col, fact) { page.slots.push({ row: row, col: col, fact: fact }) }

function machine(gpus) {
    const rows = [["CPU", "cpu"]]
    if (gpus > 1) rows.push(["GPU", "gpuDiscrete"], ["", "gpuBuiltIn"]); else rows.push(["GPU", "gpu"])
    return rows.concat([["RAM", "memory"], ["Disk", "disk"]])
}
const SYSTEM = [["System", "osArch"], ["Kernel", "kernel"], ["Packages", "packages"], ["Uptime", "uptime"]]
const SESSION = [["WM", "wm"], ["Shell", "shell"], ["Term", "terminal"]]

function card(f, gpus) {
    const p = Page(), w = 46, KEY = 9, all = facts(w - 4 - KEY)
    const edge = (a, text, fill, b, end) => {
        const e = end || [], n = w - a.length - b.length - widthOf(text) - widthOf(e)
        p.rows.push([[a, "edge"]].concat(text, [[fill.repeat(n), "edge"]], e, [[b, "edge"]]))
    }
    const lines = part => part.forEach(([label, fact]) => {
        put(p, p.rows.length, 2 + KEY, all[fact])
        p.rows.push([[f.v + " ", "edge"], [label.padEnd(KEY), "key"], [" ".repeat(w - 4 - KEY), "fg"], [" " + (f.v2 || f.v), "edge"]])
    })
    put(p, 0, 3, all.title)
    edge(f.tl, [[" ", "edge"]], f.h, f.tr, [[" ZORIA ", "dim"]])
    lines(SYSTEM)
    edge(f.l, [[" " + f.mark + " session ", "dim"]], f.part || f.h, f.r)
    lines(SESSION)
    edge(f.l, [[" " + f.mark + " machine ", "dim"]], f.part || f.h, f.r)
    lines(machine(gpus))
    edge(f.bl, [[" ", "edge"]].concat(swatches("■")), f.low || f.h, f.br)
    return p
}

function plates(f, gpus) {
    const p = Page(), LEFT = 27, RIGHT = 21, w = LEFT + RIGHT, top = facts(w)
    // a box's rows, and its facts at their places
    const box = (title, part, width, key, row, col) => {
        const all = facts(width - 4 - key)
        part.forEach(([label, fact], i) => put(p, row + 1 + i, col + 2 + key, all[fact]))
        return [[[f.tl[0] + " ", "edge"], [title, "title"], [" " + f.h.repeat(width - title.length - 4) + f.tr[1], "edge"]]]
            .concat(part.map(([label]) => [[f.v + " ", "edge"], [label.padEnd(key), "key"], [" ".repeat(width - 4 - key), "fg"], [" " + (f.v2 || f.v), "edge"]]),
                    [[[f.bl[0] + (f.low || f.h).repeat(width - 2) + f.br[1], "edge"]]])
    }
    put(p, 0, 1, top.title)
    p.rows.push([[" ".repeat(w - 10), "fg"], ["Z O R I A", "key"], [" ", "fg"]])
    const left = box("system", [["OS", "os"], ["Kernel", "kernel"], ["Pkgs", "packages"]], LEFT, 7, 1, 0)
    const right = box("session", SESSION, RIGHT, 6, 1, LEFT)
    left.forEach((r, i) => p.rows.push(r.concat(right[i])))
    box("machine", machine(gpus).concat([["Uptime", "uptime"]]), w, 7, p.rows.length, 0).forEach(r => p.rows.push(r))
    p.rows.push([[" ", "fg"]].concat(swatches("■")))
    return p
}

function spine(f, gpus) {
    const p = Page(), KEY = 9, all = facts(25)
    put(p, 0, 2, Object.assign({}, all.title, { after: " ZORIA" }))
    p.rows.push([["◆ ", "key"]], [["┃", "key"]])
    ;[["system", SYSTEM], ["session", SESSION], ["machine", machine(gpus)]].forEach(([name, part]) => {
        p.rows.push([["┣━ ", "key"], [name, "title"]])
        part.forEach(([label, fact]) => {
            put(p, p.rows.length, 3 + KEY, all[fact])
            p.rows.push([["┃  ", "key"], [label.padEnd(KEY), "key"]])
        })
    })
    p.rows.push([["┗━ ", "key"]].concat(swatches("■")))
    return p
}

const LAYOUTS = { card: card, plates: plates, spine: spine }
const WIDTH = { card: 46, plates: 48, spine: 37 }
const BAR = { card: 12, plates: 16, spine: 8 }

// spec: { layout, frame, bar, inks: {edge, key, dim: "r;g;b"}, logo (its text), logoCommand, gpus }
// Without a logo (no logoCommand) it is only as high as the frame, for a window too low for the logo.
// The first line of the file says how wide it is, with the logo and without: fish's fastfetch goes by that.
function config(spec) {
    const layout = LAYOUTS[spec.layout] ? spec.layout : "card", chars = BARS[spec.bar] || BARS.slant
    const page = LAYOUTS[layout](FRAMES[spec.frame] || FRAMES.round, spec.gpus || 1)
    const lines = plain(spec.logoCommand ? spec.logo || "" : "").replace(/\n+$/, "").split("\n")
    const cols = Math.max(...lines.map(l => l.length)), GAP = 3
    // the lower of the two is as high as the whole; the other stands in the middle of it
    const down = Math.max(0, Math.floor((lines.length - page.rows.length) / 2)), logoDown = Math.max(0, Math.floor((page.rows.length - lines.length) / 2))
    const height = Math.max(down + page.rows.length, logoDown + lines.length)
    // values and the name are in the terminal's own ink: they are readable on whatever ground it has
    const ink = c => c === "fg" ? "39" : c === "title" ? "39;1" : spec.inks[c] ? "38;2;" + spec.inks[c] : c
    const text = t => ({ type: "custom", format: t })
    const modules = []
    for (let i = 0; i < height; i++)
        modules.push(text((page.rows[i - down] || []).map(([t, c]) => "\x1b[0;" + ink(c) + "m" + t).join("") + "\x1b[0m "))
    modules.push(text(" "), text("\x1b[2A\x1b7"))                       // back up to the last line, and remember it
    // back under the frame after each one, too: the next line starts with spaces, which would wipe the logo's
    for (const s of page.slots) {
        const up = height - 1 - (down + s.row)
        modules.push(Object.assign({}, s.fact, { after: undefined, key: " ", format: "\x1b8" + (up ? "\x1b[" + up + "A" : "") + (s.col ? "\x1b[" + s.col + "C" : "")
            + (s.fact.type === "title" ? "\x1b[1m" : "") + s.fact.format + (s.fact.after ? "\x1b[0;" + ink("dim") + "m" + s.fact.after : "") + "\x1b[0m\x1b8" }))
    }
    modules.push(text("\x1b8"))                                         // the prompt comes right under the frame
    return "// " + (spec.logoCommand ? cols + GAP + WIDTH[layout] : WIDTH[layout]) + " " + WIDTH[layout] + "\n" + JSON.stringify({
        logo: spec.logoCommand ? { type: "command-raw", source: spec.logoCommand, padding: { top: logoDown, right: GAP } } : null,
        display: {
            separator: "", disableLinewrap: true,
            size: { maxPrefix: "GB", ndigits: 0 },
            percent: { type: ["bar"] },
            bar: { width: BAR[layout], char: { elapsed: chars[0], total: chars[1] }, border: { left: "", right: "" },
                   color: { elapsed: "38;2;" + spec.inks.key, total: "38;2;" + spec.inks.off } }
        },
        modules: modules
    }, null, 1) + "\n"
}
