.pragma library
// The rabbit's life (ROADMAP 209), with nothing on the screen: a burrow under the desktop with a room for each day, what
// lies in them, and what it would like just now. It has no meters, it never dies, and being away costs nothing.
// What a day leaves in its room comes from what you did that day (HareDay.qml says so); only the kind of thing is kept,
// never a name of a file, a program or a person. A day with nothing in it leaves a mushroom. What you give it, it may carry
// to its nest, a room of the last days with the most of your gifts; what a day left stays where it is.
// Kept in hare.json: { v: 2, born, bond, rooms: [{ n, day, away, finds }], wish, answered, up, nest, notices, stroked, home }
const HOUR = 3600000
const KEEP = 120                    // rooms remembered
const ROOM = 4                      // things a day leaves in one
const FULL = 7                      // with what you gave it, and what it carried there
const NOTICES = 15                  // so many notices in a day are a day of messages
const COLORS = { o: "#f3e9d2", w: "#ffffff", p: "#e58aa8", a: "#f2b01e", g: "#8fae7a", r: "#c8553d", b: "#7f9bb3", k: "#5d564d" }
const THINGS = {
    bolt:     { name: "a bolt", from: "a long job", rows: [".bbbb.", "bbbbbb", ".obbo.", "..bb..", "..oo..", "..bb.."] },
    scallop:  { name: "a shell", from: "downloads", rows: ["..ooo..", ".opopo.", "opopopo", "opopopo", ".opopo.", "..ooo.."] },
    film:     { name: "a strip of film", from: "screenshots", rows: ["wwwwwww", ".w.w.w.", "wbbwrrw", "wbbwrrw", ".w.w.w.", "wwwwwww"] },
    stamp:    { name: "a stamp", from: "many notices", rows: ["w.w.w.w", "wrrrrrw", ".rwwwr.", "wrwrrrw", ".rrrrr.", "w.w.w.w"] },
    candle:   { name: "a candle end", from: "work after midnight", rows: ["...a..", "..aaa.", "..awa.", ".oooo.", ".ooow.", "kkkkkk"] },
    ember:    { name: "an ember", from: "a hot processor", rows: ["..r..", ".rar.", "rawar", ".rar.", "kkkkk"] },
    mushroom: { name: "a mushroom", from: "a quiet day", rows: ["..rrr..", ".rwrrr.", "rrrrwrr", "rrrrrrr", "..ooo..", "..ooo.."] },
    key:      { name: "a key", rows: [".oo..", "o..o.", ".oo..", "..o..", "..oo.", "..o.."] },
    thread:   { name: "a loose thread", rows: ["ppp...", "...p..", "..p..p", ".p...p", "..ppp."] },
    button:   { name: "a button", rows: [".www.", "wwwww", "w.w.w", "wwwww", ".www."] },
    shell:    { name: "a snail's shell", rows: [".ooo..", "o...o.", "o.oo.o", "o.o..o", ".oooo."] },
    feather:  { name: "a feather", rows: ["....ww", "..www.", ".www..", ".ww...", "o....."] },
    coin:     { name: "an old coin", rows: [".aaa.", "aa.aa", "a.a.a", "aa.aa", ".aaa."] },
    acorn:    { name: "an acorn", rows: ["..o..", "ooooo", ".aaa.", ".aaa.", "..a.."] },
    tape:     { name: "a tape", rows: ["ooooooo", "o.....o", "o.a.a.o", "ooooooo"] },
    stone:    { name: "a blue stone", rows: ["..bb.", ".bwbb", "bbbbb", ".bbb."] },
    note:     { name: "a tune", from: "music", rows: ["..oo.", "..o.o", "..o..", "ooo..", "ooo.."] },
    leaf:     { name: "a leaf from you", rows: ["...gg", ".gggg", "ggggg", "gggg.", "o...."] },
    carrot:   { name: "a carrot from you", rows: ["...g.g", "....g.", "..aa..", ".aaa..", "aaa...", "a....."] },
    wool:     { name: "some wool from you", rows: [".ppp.", "ppwpp", "pwppp", "pppwp", ".ppp."] },
    light:    { name: "a small light from you", rows: ["..a..", ".aaa.", ".awa.", ".aaa.", "..o.."] }
}
const BALL = { name: "its ball", rows: [".aaa.", "awaaa", "aaaaa", "aaaaa", ".aaa."] }
const GIFTS = ["leaf", "carrot", "wool", "light"]
const TRINKETS = ["key", "thread", "button", "shell", "feather", "coin", "acorn", "tape", "stone"]      // what it finds by itself, while you are away
const WISHES = [{ thing: "leaf", says: "would like something green" }, { thing: "carrot", says: "would like something sweet" },
                { thing: "wool", says: "would like something warm" }, { thing: "light", says: "would like a little light" },
                { thing: "", says: "would like some company" }]

function day(ms) { const d = new Date(ms); return d.getFullYear() + "-" + String(d.getMonth() + 1).padStart(2, "0") + "-" + String(d.getDate()).padStart(2, "0") }
function noon(key) { const p = key.split("-").map(Number); return new Date(p[0], p[1] - 1, p[2], 12).getTime() }
function between(a, b) { return Math.round((noon(b) - noon(a)) / (24 * HOUR)) }
function draw(key, salt, many) { let h = 7 + salt; for (const c of key) h = (h * 31 + c.charCodeAt(0)) % 2147483647; return h % many }      // the same day, the same thing
function valid(r) { return !!r && typeof r.day === "string" && /^\d{4}-\d\d-\d\d$/.test(r.day) && Array.isArray(r.finds) }

function advance(saved, now) {
    const s = saved && typeof saved === "object" ? saved : {}
    const today = day(now)
    let rooms = (Array.isArray(s.rooms) ? s.rooms : []).filter(valid)
        .map((r, i) => ({ n: Number.isInteger(r.n) ? r.n : i, day: r.day, away: r.away > 0 ? r.away : 0, finds: r.finds.filter(f => THINGS[f]).slice(0, FULL) }))
    const last = rooms[rooms.length - 1]
    const gap = last ? between(last.day, today) : 1
    if (gap > 0) {                  // a clock put back changes nothing
        let n = last ? last.n + 1 : 0
        if (last && !last.finds.some(f => GIFTS.indexOf(f) < 0)) last.finds = ["mushroom"].concat(last.finds)
        if (gap > 1) rooms.push({ n: n++, day: day(noon(today) - 24 * HOUR), away: gap - 1, finds: [TRINKETS[draw(today, 3, TRINKETS.length)]] })
        rooms.push({ n: n, day: today, away: 0, finds: [] })
    }
    rooms = rooms.slice(-KEEP)
    const born = s.born > 0 ? s.born : now
    const answered = s.answered > 0 ? Math.min(s.answered, now) : 0
    const up = s.up > now && s.up < now + HOUR ? s.up : 0
    let wish = Number.isInteger(s.wish) && WISHES[s.wish] && gap <= 0 ? s.wish : -1
    if (wish < 0 && now - answered >= 3 * HOUR) wish = draw(today, Math.floor(new Date(now).getHours() / 4) + 11, WISHES.length)
    return { v: 2, born: born, bond: s.bond > 0 ? s.bond : 0, rooms: rooms, wish: wish, answered: answered, up: up,
        nest: nested(rooms, Number.isInteger(s.nest) ? s.nest : -1), notices: gap <= 0 && s.notices > 0 ? s.notices : 0,
        stroked: s.stroked > 0 ? Math.min(s.stroked, now) : 0,                 // when you last stroked it
        home: s.home >= 0 && s.home <= 1 ? s.home : -1 }                       // where you put it down, along the desktop; -1: anywhere
}
function gifts(r) { return r.finds.filter(f => GIFTS.indexOf(f) >= 0).length }
// The room it sleeps in, by its number: it stays with one until that is four days down, then takes the better of the last two.
function nested(rooms, old) {
    const at = rooms.findIndex(r => r.n === old), back = rooms.length - 1 - at
    if (at >= 0 && back >= 1 && back <= 3) return old
    let best = -1, most = 0
    for (const r of rooms.slice(-3, -1)) if (gifts(r) >= most && gifts(r) > 0) { most = gifts(r); best = r.n }
    return best
}
function into(s, i, finds) {
    const rooms = s.rooms.slice()
    rooms[i] = Object.assign({}, rooms[i], { finds: finds })
    return Object.assign({}, s, { rooms: rooms })
}
function put(s, thing) {            // into today's room; a full one keeps what it has
    const i = s.rooms.length - 1, r = s.rooms[i]
    if (!r || !THINGS[thing] || r.finds.indexOf(thing) >= 0) return s
    if (r.finds.length >= FULL || (GIFTS.indexOf(thing) < 0 && r.finds.length - gifts(r) >= ROOM)) return s
    return into(s, i, r.finds.concat([thing]))
}
function noticed(s) {               // one more notice today
    const many = (s.notices || 0) + 1
    const next = Object.assign({}, s, { notices: many })
    return many >= NOTICES ? put(next, "stamp") : next
}
// What it could carry to its nest just now: a gift of yours, from a room up to `near` back, not today's. null: nothing.
function errand(s, near) {
    const to = s.rooms.findIndex(r => r.n === s.nest), end = s.rooms.length - 1
    if (to < 0 || s.rooms[to].finds.length >= FULL) return null
    for (let i = end - 1; i >= Math.max(0, end - near); i--) if (i !== to) {
        const thing = s.rooms[i].finds.find(f => GIFTS.indexOf(f) >= 0 && s.rooms[to].finds.indexOf(f) < 0)
        if (thing) return { from: s.rooms[i].n, to: s.nest, thing: thing }
    }
    return null
}
function carry(s, e) {
    const a = s.rooms.findIndex(r => r.n === e.from), b = s.rooms.findIndex(r => r.n === e.to)
    if (a < 0 || b < 0 || a === b || s.rooms[a].finds.indexOf(e.thing) < 0 || s.rooms[b].finds.length >= FULL) return s
    const left = s.rooms[a].finds.slice()
    left.splice(left.indexOf(e.thing), 1)
    return into(into(s, a, left), b, s.rooms[b].finds.concat([e.thing]))
}
// What it puts on by itself, when you let it: for music, for the night, for digging, for the cold, for late work. What you chose stays on.
function dressed(head, body, itself, now, asleep, music, digging) {
    const d = new Date(now), m = d.getMonth()
    const own = v => v && v !== "nothing"
    return { head: own(head) ? head : !itself ? "nothing" : asleep ? "nightcap" : music ? "headphones" : digging ? "lamp" : d.getHours() < 5 ? "glasses" : "nothing",
        body: own(body) ? body : itself && (m === 11 || m < 2) ? "scarf" : "nothing" }
}
// give: what it asked for (a carrot when it asked for nothing); play, stroke, fetch, found; leave: the wish goes, and that is all; wake
function act(saved, now, action) {
    let s = advance(saved, now)
    if (action === "leave") return Object.assign({}, s, { wish: -1, answered: now })
    if (action === "wake") return Object.assign({}, s, { up: now + HOUR / 3 })
    if (action === "stroke") {      // company, when it wants that; else it counts once an hour
        if (s.wish < 0 || WISHES[s.wish].thing) return now - s.stroked < HOUR ? s : Object.assign({}, s, { bond: s.bond + 1, stroked: now })
        s = Object.assign({}, s, { stroked: now })
    } else if (["give", "play", "fetch", "found"].indexOf(action) < 0) return s      // the ball brought back, and it was found
    if (action === "give") s = put(s, gift(s))
    return Object.assign({}, s, { bond: s.bond + 1, wish: -1, answered: now, up: now + HOUR / 3 })
}
function gift(s) { return s.wish >= 0 && WISHES[s.wish].thing || "carrot" }
function days(s, now) { return 1 + Math.max(0, between(day(s.born), day(now))) }
// Its day: about at dawn and in the evening, asleep in the early afternoon, digging at night. A visit wakes it for a while.
function phase(s, now) {
    const h = new Date(now).getHours()
    if (s.up > now) return "out"
    return h >= 12 && h < 15 ? "asleep" : h >= 23 || h < 5 ? "digging" : "out"
}
function says(s, now) {
    if (phase(s, now) === "asleep") return "is asleep"
    if (s.wish >= 0) return WISHES[s.wish].says
    return phase(s, now) === "digging" ? "is digging" : "wants for nothing"
}
function found(s) {                 // what today left so far
    const r = s.rooms[s.rooms.length - 1], l = r ? r.finds.filter(f => GIFTS.indexOf(f) < 0).map(f => THINGS[f].name) : []
    return l.length > 2 ? l.slice(0, 2).join(", ") + " and more" : l.join(", ")
}
function told(thing) { const t = THINGS[thing]; return t ? t.name + (t.from ? ": " + t.from : "") : "" }
function label(room, today) {
    if (room.day === today) return "today"
    if (room.away > 1) return room.away + " days"
    return between(room.day, today) < 7 ? ["Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"][new Date(noon(room.day)).getDay()]
        : Number(room.day.slice(8)) + "." + room.day.slice(5, 7)
}
