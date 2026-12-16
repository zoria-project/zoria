// The disk format stays flat. Metadata is never a setting, a preset override or a dirty row.
.pragma library

var version = 1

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
