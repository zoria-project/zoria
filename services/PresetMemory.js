// SPDX-License-Identifier: MPL-2.0
// Prefix names so a custom preset named "constructor" is an ordinary entry.
function remember(memory, name, entries) {
    if (!name) return memory
    const next = Object.assign({}, memory)
    const changes = {}
    for (const e of entries) {
        if (e.item.noPreset || e.item.editorOnly || e.item.key === "enabledPlugins") continue
        if (e.item.target !== "theme" && e.item.target !== "config") continue
        changes[e.id] = e.item.type === "color" ? String(e.now) : Array.isArray(e.now) ? e.now.slice() : e.now
    }
    const key = "preset:" + name
    if (Object.keys(changes).length) next[key] = changes
    else delete next[key]
    return next
}

function resolve(memory, preset) {
    return Object.assign({}, preset.values, memory["preset:" + preset.name] || {}, { "config.presetName": preset.name })
}
