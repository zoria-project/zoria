// The disk format stays flat. Metadata is never a setting, a preset override or a dirty row.
.pragma library

var version = 3

// 2 (2026-12-18): the shell's own programs under its earlier names (revish-files, zaiac-files …) are zoria-*; SHELLAC
// was revish-music. Pins, the file manager and any list or map of them, at any depth (ROADMAP 189: INDEX's pin).
var EARLIER_APP = /^(revish|zaiac)-(files|weles|settings|dragnet|nox|raven|setup)(\.desktop)?$/
function earlierApps(v) {
    if (typeof v === "string") {
        if (v === "revish-music" || v === "revish-music.desktop") return v.replace("revish-music", "shellac")
        return EARLIER_APP.test(v) ? v.replace(/^(revish|zaiac)-/, "zoria-") : v
    }
    if (Array.isArray(v)) return v.map(earlierApps)
    if (v && typeof v === "object") { var o = {}; for (var k in v) o[k] = earlierApps(v[k]); return o }
    return v
}

// 3 (2026-12-19): SHELLAC is LACQUER, its menu entry lacquer.desktop and its window lacquer.
function lacquer(v) {
    if (v === "shellac" || v === "shellac.desktop") return v.replace("shellac", "lacquer")
    if (Array.isArray(v)) return v.map(lacquer)
    if (v && typeof v === "object") { var o = {}; for (var k in v) o[k] = lacquer(v[k]); return o }
    return v
}

function decode(text) {
    var data
    try { data = JSON.parse(text) } catch (e) { return { error: "Invalid settings JSON", values: {} } }
    if (!data || typeof data !== "object" || Array.isArray(data))
        return { error: "Expected a settings object", values: {} }
    var from = data._version === undefined ? 0 : data._version
    delete data._version
    if (!Number.isInteger(from) || from < 0 || from > version)
        return { error: "Unsupported settings version " + from, values: data }
    if (from === 0) {
        if (data["config.iconStyle"] === "cde") data["config.iconStyle"] = "theme"
        if (data["config.fastfetchProfile"] === "cde") data["config.fastfetchProfile"] = "maximalist"
    }
    if (from < 2)
        for (var k in data) data[k] = earlierApps(data[k])
    if (from < 3)
        for (var k3 in data) data[k3] = lacquer(data[k3])
    return { error: "", values: data }
}

function encode(values) {
    return JSON.stringify(Object.assign({}, values, { _version: version }), null, 2) + "\n"
}

// Only the runtime face falls back. Keep the requested family on disk so a font
// installed later takes effect at the next reload without reapplying a preset.
function face(name, available) {
    var fallback = {
        "BlexMono Nerd Font": ["Iosevka Nerd Font", "monospace"],
        "BlexMono Nerd Font Mono": ["Iosevka Nerd Font Mono", "monospace"],
        "Cormorant Garamond": ["Noto Serif", "serif"],
        "Cormorant SC": ["Cormorant Garamond", "Noto Serif Display", "serif"]
    }[name]
    if (!Array.isArray(fallback) || available.indexOf(name) >= 0) return name
    return fallback.find(f => available.indexOf(f) >= 0) || fallback[fallback.length - 1]
}
