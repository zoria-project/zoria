import QtQuick
import QtTest
import "../../modules/desktop/burrow.js" as Life

// The rabbit's days (modules/desktop/burrow.js): a room for each, one for a whole absence, and nothing ever lost.
TestCase {
    name: "Burrow"
    function at(d, h) { return new Date(2026, 11, d, h || 10).getTime() }
    function test_first_day() {
        const s = Life.advance(null, at(20))
        compare(s.rooms.length, 1)
        compare(s.rooms[0].finds.length, 1)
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
        verify(s.rooms[0].finds.length <= 4)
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
