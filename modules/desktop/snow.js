.pragma library

function enabled(mode, month, locked, battery, reduced) {
    return !locked && !battery && !reduced
        && (mode === "on" || (mode === "winter" && (month === 11 || month === 0 || month === 1)))
}

function screens(outputs, windows) {
    return outputs.filter(s => !windows.some(w => w.fullscreen && !w.minimized
        && w.screens.indexOf(s) >= 0))
}

// Wayfire gives output-local coordinates, Hyprland uses the virtual desktop.
function ledges(rects, output, globalCoords) {
    const out = []
    for (const r of rects) {
        if (r.output && r.output !== output.name) continue
        const x = r.x - (globalCoords ? output.x : 0)
        const y = r.y - (globalCoords ? output.y : 0)
        if (y > 0 && y <= output.height && x < output.width && x + r.w > 0)
            out.push({ x, y, w: r.w })
    }
    return out
}

// Hit the first edge crossed even when the compositor dropped a frame.
function landing(edges, x, from, to) {
    let hit = null
    for (const e of edges)
        if (from < e.y && to >= e.y && x >= e.x && x < e.x + e.w && (!hit || e.y < hit.y)) hit = e
    return hit
}

function supported(edges, old) {
    return edges.some(e => e.x === old.x && e.y === old.y && e.w === old.w)
}
