// barLayout.js — where the blocks of the bar stand (ROADMAP 7.2, Edit Desktop).
//
// The bar is a row of groups (Config.barGroups), each with its blocks. Config.barOrder is the order of the groups; a block
// taken out of its group stands in that list by itself, as "@clock", and the group's name then means the rest of it.
// Config.barMiddle names the blocks that stand in the middle of the bar, whatever is beside them. So a bar nobody has
// touched is described as it always was, and looks it.
.pragma library

const members = {
    launcher: ["launcher"], workspaces: ["workspaces", "overview"], media: ["media"], tasks: ["tasks"],
    load: ["cpu", "mem", "gpu", "temp"], transient: ["timer", "downloads", "game", "rec", "awake"],
    status: ["net", "bt", "vol", "mic", "bat", "kbd", "clip", "shot", "nite", "tray"],
    tail: ["panels", "admin", "control", "clock", "session"]
}
const groups = Object.keys(members)

function groupOf(block) { return groups.find(g => members[g].indexOf(block) >= 0) || "" }
function list(v) { return Array.isArray(v) ? v : [] }
function once(v) { return v.filter((x, i) => v.indexOf(x) === i) }

function middle(blocks) { return once(list(blocks)).filter(b => groupOf(b) !== "") }

// the order as it can be used: unknown names dropped, a group left out at its default place, a block that is in the middle not here
function order(want, inMiddle) {
    const mid = middle(inMiddle)
    const out = once(list(want)).filter(t => typeof t === "string"
        && (groups.indexOf(t) >= 0 || (t[0] === "@" && groupOf(t.slice(1)) !== "" && mid.indexOf(t.slice(1)) < 0)))
    groups.forEach((g, i) => { if (out.indexOf(g) < 0) out.splice(Math.min(i, out.length), 0, g) })
    return out
}
// the blocks that stand by themselves, out of their group
function alone(want, inMiddle) { return order(want, inMiddle).filter(t => t[0] === "@").map(t => t.slice(1)).concat(middle(inMiddle)) }

function chipOrder(want) {
    const out = once(list(want)).filter(c => members.status.indexOf(c) >= 0)
    members.status.forEach((c, i) => { if (out.indexOf(c) < 0) out.splice(Math.min(i, out.length), 0, c) })
    return out
}
// every block of the row, one after another
function flat(want, inMiddle, chips) {
    const out = [], taken = alone(want, inMiddle)
    for (const t of order(want, inMiddle)) {
        if (t[0] === "@") out.push(t.slice(1))
        else for (const b of t === "status" ? chipOrder(chips) : members[t]) if (taken.indexOf(b) < 0) out.push(b)
    }
    return out
}
// the row back as a list for barOrder: of each group its longest unbroken run goes under the group's name, the rest by themselves
function pack(blocks) {
    const runs = []
    for (const b of blocks) {
        const g = groupOf(b), last = runs[runs.length - 1]
        const follows = last && last.g === g && (g === "status" || members[g].indexOf(b) > members[g].indexOf(last.blocks[last.blocks.length - 1]))
        if (follows) last.blocks.push(b)
        else runs.push({ g: g, blocks: [b] })
    }
    const best = {}
    runs.forEach((r, i) => { if (best[r.g] === undefined || r.blocks.length > runs[best[r.g]].blocks.length) best[r.g] = i })
    const out = []
    runs.forEach((r, i) => { if (best[r.g] === i) out.push(r.g); else for (const b of r.blocks) out.push("@" + b) })
    return out
}
// one block put somewhere else: at = {before: block} | {after: block} | {middle: index}. What to write, as settings.
function moved(now, block, at) {
    let row = flat(now.barOrder, now.barMiddle, now.barStatusOrder).filter(b => b !== block)
    const mid = middle(now.barMiddle).filter(b => b !== block)
    if (at.middle !== undefined) mid.splice(Math.max(0, Math.min(mid.length, at.middle)), 0, block)
    else {
        const i = row.indexOf(at.before !== undefined ? at.before : at.after)
        const j = i < 0 ? row.length : at.before !== undefined ? i : i + 1
        row = row.slice(0, j).concat([block], row.slice(j))
    }
    return { barOrder: order(pack(row), mid), barMiddle: mid, barStatusOrder: chipOrder(row.filter(b => groupOf(b) === "status")) }
}

// ---- how much of its edge the bar takes: from and to in percent, never less than what it holds (need)
function span(want, room, need) {
    const v = Array.isArray(want) && want.length === 2 && want.every(x => isFinite(Number(x))) ? want.map(Number) : [0, 100]
    let a = Math.max(0, Math.min(100, v[0])) / 100 * room, b = Math.max(0, Math.min(100, v[1])) / 100 * room
    const min = Math.min(room, need)
    if (b - a < min) {
        const c = (a + b) / 2
        a = Math.max(0, Math.min(room - min, c - min / 2))
        b = a + min
    }
    return { from: Math.round(a), to: Math.round(b) }
}
// an end pulled to a place (px along the edge): level with the other end when it is close, whole when at the edge
function pulled(now, end, px, room, need) {
    const s = span(now, room, need), near = 12
    let a = s.from, b = s.to
    if (end === "from") {
        a = Math.max(0, Math.min(b - need, px))
        if (Math.abs(a - (room - b)) <= near) a = room - b
        if (a <= near) a = 0
    } else {
        b = Math.min(room, Math.max(a + need, px))
        if (Math.abs((room - b) - a) <= near) b = room - a
        if (room - b <= near) b = room
    }
    return [Math.round(a / room * 1000) / 10, Math.round(b / room * 1000) / 10]
}

// ---- which place a pointer means, among the blocks drawn: rects = [{name, a, b}] along the panel, without the carried one
function placeIn(rects, p) {
    const r = rects.slice().sort((x, y) => x.a - y.a)
    const i = r.findIndex(x => (x.a + x.b) / 2 > p)
    if (!r.length) return { index: 0 }
    if (i === 0) return { index: 0, before: r[0].name }
    if (i < 0) return { index: r.length, after: r[r.length - 1].name }
    // between two: hold to the nearer, so that a block let go in the free middle joins the side it is closer to
    return p - r[i - 1].b < r[i].a - p ? { index: i, after: r[i - 1].name } : { index: i, before: r[i].name }
}

// On a side bar pictures stand two or four in a row. For what comes before what, each row is read from the left: a part of
// a row counts as that part of the row's height, so one number still says where a thing is along the bar.
function read(r, area) { const h = r.h / Math.max(1, area.w); return { a: r.y + (r.x - area.x) * h, b: r.y + (r.x - area.x + r.w) * h } }
function readAt(rects, area, x, y) {
    const row = rects.find(r => y >= r.y && y <= r.y + r.h && r.w < area.w * 0.6)
    return row ? row.y + Math.max(0, Math.min(1, (x - area.x) / Math.max(1, area.w))) * row.h : y
}
