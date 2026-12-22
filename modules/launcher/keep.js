.pragma library
// keep.js — what is selected when the list of results changes. For new words it is the first row. For the same words, when
// something was found late (a file, a page), the row that was selected stays selected wherever it went, so Enter does what it
// said; only in the first quarter of a second, before anyone could have read it, the first row is still the first. A bookmark
// has longer: a TRAWL that is not running takes nearly half a second to tell of it (services/Trawl.qml).

const SOON = 250, SOON_TRAWL = 800
function soon(r) { return r && (r.raw || r).kind === "trawl" ? SOON_TRAWL : SOON }

function key(r) {
    if (r.isMenuAction) return "menu:" + r.menuItem.label
    if (r.raw) return key(r.raw)
    return r.kind + ":" + (r.path || r.id || r.uid || (r.page ? r.page.url : "")) + ":" + (r.kind === "more" || r.kind === "file" ? "" : r.name) + (r.words ? "?" : "")
}
// Has the pointer itself moved? A row that comes up under one lying still must not take the selection. rest: { x, y }, kept by
// the caller; at: where the pointer is in the window. The first word of it only says where it lies.
function moved(rest, at) {
    const first = rest.x === undefined, far = !first && (Math.abs(at.x - rest.x) >= 1 || Math.abs(at.y - rest.y) >= 1)
    if (first || far) { rest.x = at.x; rest.y = at.y }
    return far
}
// held: { q, at, list }, kept by the caller between the calls; the answer is the row to select
function place(held, q, list, row, now) {
    const was = held.list[row]
    let to = 0
    if (held.q !== q) { held.q = q; held.at = now }
    else if (was && (row > 0 || now - held.at > soon(list[0]))) to = Math.max(0, list.findIndex(r => key(r) === key(was)))
    held.list = list
    return to
}
