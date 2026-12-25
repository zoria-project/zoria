.pragma library
// palette.js — a whole palette out of a few colours (services/Themes.qml wears it; NOX asks for one, services/DesktopMd.qml).
// Given: name, bg, fg and accent, and critical and amber when they were thought of. The other seven are worked out from
// those, and what could not be read on its ground is moved, a step at a time, towards white or black until it can.

const KEYS = ["bg", "bgAlt", "bgRaised", "fg", "fgDim", "fgFaint", "line", "lineDim", "accent", "onAccent", "critical", "amber"]

function hex(s) {
    let t = String(s === undefined || s === null ? "" : s).trim().toLowerCase().replace(/^#/, "")
    if (/^[0-9a-f]{3}$/.test(t)) t = t.split("").map(c => c + c).join("")
    return /^[0-9a-f]{6}$/.test(t) ? "#" + t : ""
}
function rgb(c) { return [1, 3, 5].map(i => parseInt(c.slice(i, i + 2), 16)) }
function mix(a, b, t) {
    const x = rgb(a), y = rgb(b)
    return "#" + x.map((v, i) => Math.round(v + (y[i] - v) * t).toString(16).padStart(2, "0")).join("")
}
function luminance(c) {
    const f = rgb(c).map(n => { const v = n / 255; return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4) })
    return 0.2126 * f[0] + 0.7152 * f[1] + 0.0722 * f[2]
}
function contrast(a, b) {
    const x = luminance(a), y = luminance(b)
    return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05)
}
// `c` as it can be read on every one of `grounds`: itself when it can be already
function readable(c, grounds, want) {
    const least = x => Math.min.apply(null, grounds.map(g => contrast(x, g)))
    if (least(c) >= want) return c
    const end = least("#ffffff") >= least("#000000") ? "#ffffff" : "#000000"
    for (let t = 0.05; t < 1; t += 0.05) { const x = mix(c, end, t); if (least(x) >= want) return x }
    return end
}
// { colors, moved: the given ones that had to change }, or null when a colour it cannot do without is missing or is none
function compose(given) {
    const g = {}
    for (const k of ["bg", "fg", "accent", "critical", "amber"]) g[k] = hex(given[k])
    if (!g.bg || !g.fg || !g.accent) return null
    const dark = contrast(g.bg, "#ffffff") >= contrast(g.bg, "#000000")
    const c = { bg: g.bg }
    const ink = readable(g.fg, [g.bg], 7)
    // the steps off the ground go towards the ink; on a middle grey, where the ink has little to spare, away from it
    const away = contrast(ink, g.bg) >= 7 ? ink : dark ? "#000000" : "#ffffff"
    c.bgAlt = mix(g.bg, away, 0.04)
    c.bgRaised = mix(g.bg, away, 0.09)
    const grounds = [c.bg, c.bgAlt, c.bgRaised]
    c.fg = readable(ink, grounds, 5.5)
    c.fgDim = readable(mix(c.fg, g.bg, 0.35), grounds, 4.5)
    c.fgFaint = readable(mix(c.fg, g.bg, 0.55), grounds, 3)
    c.accent = readable(g.accent, [c.bg, c.bgAlt], 3)
    c.line = mix(c.accent, g.bg, 0.25)
    c.lineDim = mix(g.bg, c.fg, 0.17)
    c.onAccent = contrast(g.bg, c.accent) >= contrast(c.fg, c.accent) ? g.bg : c.fg
    if (contrast(c.onAccent, c.accent) < 4.5) c.onAccent = contrast("#ffffff", c.accent) >= contrast("#000000", c.accent) ? "#ffffff" : "#000000"
    c.critical = readable(g.critical || (dark ? "#ff6b6b" : "#b3261e"), grounds, 4.5)
    c.amber = readable(g.amber || (dark ? "#f2c04d" : "#8a5a00"), grounds, 4.5)
    const names = { fg: "text", accent: "accent", critical: "error", amber: "warning" }
    const colors = {}
    for (const k of KEYS) colors[k] = c[k]
    return { colors: colors, moved: Object.keys(names).filter(k => g[k] && g[k] !== c[k]).map(k => names[k]), dark: dark }
}
// "VIOLET HOUR bg=#120a1c fg=#ece4f7 accent=#b388ff": the name and what was given, or null
function parse(text) {
    const m = String(text).trim().match(/^([^=]*?)\s+(\w+=.*)$/)
    if (!m) return null
    const name = m[1].trim().replace(/\s+/g, " ").toUpperCase()
    // letters of any language and digits first, then spaces, ' and - too (\p{L} is unknown to QML's engine)
    const word = ch => /[0-9]/.test(ch) || ch.toLowerCase() !== ch.toUpperCase()
    if (name.length < 1 || name.length > 24 || !word(name[0]) || !Array.from(name).every(ch => word(ch) || " '-".includes(ch))) return null
    const given = {}
    for (const pair of m[2].trim().split(/\s+/)) {
        const at = pair.indexOf("=")
        if (at < 1 || !["bg", "fg", "accent", "critical", "amber"].includes(pair.slice(0, at)) || !hex(pair.slice(at + 1))) return null
        given[pair.slice(0, at)] = pair.slice(at + 1)
    }
    return { name: name, given: given }
}
