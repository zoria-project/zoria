import QtQuick
import QtTest
import "../../modules/desktop/burrow.js" as Life
import "../../modules/desktop/hareShape.js" as Shape

// The rabbit's days (modules/desktop/burrow.js): a room for each, one for a whole absence, and nothing ever lost.
TestCase {
    name: "Burrow"
    function at(d, h) { return new Date(2026, 11, d, h || 10).getTime() }
    function test_first_day() {
        const s = Life.advance(null, at(20))
        compare(s.rooms.length, 1)
        compare(s.rooms[0].finds, [])                                             // the day has not left anything yet
        compare(Life.days(s, at(20)), 1)
        compare(JSON.stringify(Life.advance(s, at(20))), JSON.stringify(s))       // looking again changes nothing
    }
    function test_days_and_absence() {
        let s = Life.advance(null, at(1))
        s = Life.advance(s, at(2))
        compare(s.rooms.map(r => r.away), [0, 0])
        s = Life.advance(JSON.parse(JSON.stringify(s)), at(9))
        compare(s.rooms.length, 4)                                                // one room for the six days away, one for today
        compare(s.rooms[2].away, 6)
        compare(Life.label(s.rooms[2], Life.day(at(9))), "6 days")
        compare(Life.label(s.rooms[3], Life.day(at(9))), "today")
        compare(s.rooms.map(r => r.n), [0, 1, 2, 3])
        compare(Life.advance(s, at(5)).rooms.length, 4)                           // a clock put back digs nothing
    }
    function test_wishes() {
        let s = Life.advance(null, at(3))
        verify(s.wish >= 0)
        const thing = Life.gift(s), bond = s.bond
        s = Life.act(s, at(3), "give")
        compare(s.wish, -1)
        compare(s.bond, bond + 1)
        verify(s.rooms[0].finds.indexOf(thing) >= 0)
        compare(Life.advance(s, at(3, 12)).wish, -1)                              // not another at once
        verify(Life.advance(s, at(3, 14)).wish >= 0)
        s = Life.act(Life.advance(s, at(3, 14)), at(3, 14), "leave")
        compare(s.wish, -1)
        compare(s.bond, bond + 1)                                                 // refusing costs nothing
        for (let i = 0; i < 20; i++) s = Life.act(s, at(3, 15), "give")
        verify(s.rooms[0].finds.length <= 7)
    }
    function test_what_the_day_leaves() {
        let s = Life.advance(null, at(3))
        for (const t of ["bolt", "bolt", "film", "scallop", "nonsense", "ember", "candle", "note"]) s = Life.put(s, t)
        compare(s.rooms[0].finds, ["bolt", "film", "scallop", "ember"])           // each once, four at most
        s = Life.act(s, at(3), "give")
        compare(s.rooms[0].finds.length, 5)                                       // and yours still fits
        compare(Life.found(s), "a bolt, a strip of film and more")
        compare(Life.told("bolt"), "a bolt: a long job")
        for (let i = 0; i < 14; i++) s = Life.noticed(s)
        s = Life.advance(s, at(4))
        compare(s.notices, 0)                                                     // counted by the day
        verify(s.rooms[0].finds.indexOf("mushroom") < 0)
        for (let i = 0; i < 14; i++) s = Life.noticed(s)
        compare(s.rooms[1].finds, [])
        compare(Life.noticed(s).rooms[1].finds, ["stamp"])
        s = Life.advance(s, at(5))
        compare(s.rooms[1].finds, ["mushroom"])                                   // a day that left nothing
    }
    function test_nest() {
        const room = (n, d, f) => ({ n: n, day: "2026-12-0" + d, away: 0, finds: f })
        let s = Life.advance({ v: 2, born: at(1), rooms: [room(0, 1, ["leaf"]), room(1, 2, ["bolt", "wool", "light"]), room(2, 3, ["film", "carrot"]), room(3, 4, ["note"])] }, at(4))
        compare(s.nest, 1)                                                        // the most of your gifts, of the last two
        const e = Life.errand(s, 4)
        compare([e.from, e.to, e.thing], [2, 1, "carrot"])                        // never what the day left
        s = Life.carry(s, e)
        compare(s.rooms[2].finds, ["film"])
        compare(s.rooms[1].finds, ["bolt", "wool", "light", "carrot"])
        compare(JSON.stringify(Life.carry(s, e)), JSON.stringify(s))              // once
        s = Life.advance(s, at(5))
        compare(s.nest, 1)                                                        // it keeps to it for a while
        s = Life.advance(Life.put(s, "leaf"), at(6))
        compare(s.nest, 4)
        compare(Life.advance(null, at(3)).nest, -1)
        compare(Life.errand(Life.advance(null, at(3)), 4), null)
    }
    function test_dressed() {
        const d = (head, body, itself, now, asleep, music) => { const w = Life.dressed(head, body, itself, now, asleep, music); return w.head + " " + w.body }
        compare(d("nothing", "nothing", false, at(3, 2), true, true), "nothing nothing")
        compare(d("nothing", "nothing", true, at(3, 13), true, false), "nightcap scarf")
        compare(d("nothing", "nothing", true, at(3, 18), false, true), "headphones scarf")
        compare(d("nothing", "nothing", true, at(3, 2), false, false), "glasses scarf")
        compare(d("nothing", "nothing", true, new Date(2026, 6, 3, 18).getTime(), false, false), "nothing nothing")
        compare(Life.dressed("nothing", "nothing", true, at(3, 23), false, false, true).head, "lamp")
        compare(d("hat", "cloak", true, at(3, 13), true, true), "hat cloak")      // what you chose stays on
    }
    function test_a_hand_on_it() {
        let s = Object.assign({}, Life.advance(null, at(3)), { wish: -1, answered: at(3) })
        const once = Life.act(s, at(3), "stroke")
        compare(once.bond, 1)
        compare(Life.act(once, at(3) + 60000, "stroke").bond, 1)                  // it counts once an hour
        compare(Life.act(once, at(3) + 4000000, "stroke").bond, 2)
        s = Life.act(Object.assign({}, once, { wish: 4 }), at(3) + 60000, "stroke")
        compare([s.bond, s.wish], [2, -1])                                        // company was what it wanted
        s = Life.advance(Object.assign({}, s, { home: .25 }), at(4))
        compare(s.home, .25)
        compare(Life.advance(Object.assign({}, s, { home: 7 }), at(4)).home, -1)
        compare(Life.act(s, at(4), "fetch").bond, 3)
    }
    function test_every_outfit_is_drawn() {
        const seen = ({})
        for (const pose in Shape.POSES) for (const head of Shape.HEADWEAR) for (const body of Shape.BODYWEAR) {
            const runs = Shape.runs(pose, { head: head, body: body })
            verify(runs.length > 60 && runs.every(r => r[0] >= 0 && r[0] + r[2] <= Shape.W && r[1] >= 0 && r[1] < Shape.H && !!r[3]), pose + head + body)
            const key = JSON.stringify(runs)
            verify(!seen[key], pose + " " + head + " " + body + " looks like " + seen[key])
            seen[key] = pose + " " + head + " " + body
        }
        for (const dye in Shape.DYES) for (const body of ["scarf", "cloak"]) {
            const key = JSON.stringify(Shape.runs("sit", { body: body, dye: dye }))
            verify(dye === "own" || dye === "red" || dye === "violet" || !seen[key], body + " " + dye)
        }
        verify(JSON.stringify(Shape.runs("sit", { low: true })) !== JSON.stringify(Shape.runs("sit")))      // stroked: its ears laid back
        compare(JSON.stringify(Shape.runs("sit", { head: "tiara", dye: "plaid" })), JSON.stringify(Shape.runs("sit")))
    }
    function test_phase() {
        const s = Object.assign({}, Life.advance(null, at(3)), { up: 0 })
        compare(Life.phase(s, at(3, 13)), "asleep")
        compare(Life.phase(s, at(3, 2)), "digging")
        compare(Life.phase(s, at(3, 19)), "out")
        compare(Life.phase(Life.act(s, at(3, 13), "wake"), at(3, 13)), "out")
    }
    function test_older_save() {                                                  // the pet of before 2026-12-22
        const s = Life.advance({ time: at(2), born: at(1), bond: 7, food: 0, joy: 3, clean: 1, energy: 2, sleeping: true }, at(4))
        compare(s.bond, 7)
        compare(Life.days(s, at(4)), 4)
        compare(s.rooms.length, 1)
        verify(s.food === undefined)
    }
    function test_broken_save() {
        for (const bad of [null, 5, "x", [], { rooms: "no" }, { rooms: [null, { day: "x", finds: [] }, { day: "2026-12-04", finds: ["nothing", 4, "key"] }], wish: 99, born: -3, up: 9e15 }]) {
            const s = Life.advance(bad, at(4))
            verify(s.rooms.length >= 1 && s.rooms.every(r => r.finds.every(f => !!Life.THINGS[f])))
            compare(s.up, 0)
            verify(s.wish < Life.WISHES.length)
        }
    }
    function test_many_days() {
        let s = null
        for (let i = 0; i < 400; i++) s = Life.advance(s, at(1) + i * 86400000)
        compare(s.rooms.length, 120)
        compare(s.rooms[119].n, 399)
    }
    function test_things_are_drawn() {
        for (const k in Life.THINGS) for (const row of Life.THINGS[k].rows) {
            compare(row.length, Life.THINGS[k].rows[0].length, k)
            for (const c of row) verify(c === "." || !!Life.COLORS[c], k)
        }
    }
}
