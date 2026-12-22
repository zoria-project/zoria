.pragma library
// when.js — the day and the time a sentence names ("oddać klucze w piątek 14:30", "call Ada tomorrow"), in Polish and
// English. Only what is written out: a word for a day, a weekday, 2026-12-24, and a time as 14:30. And the links and
// paths in a text (pieces, below).

const words = [[/^(?:dziś|dzis|dzisiaj|today|tonight)$/, 0], [/^(?:jutro|tomorrow)$/, 1], [/^pojutrze$/, 2]]
const weekdays = [
    /^(?:niedziel[aęeiyą]|sunday)$/, /^(?:poniedzia[łl]e?k(?:u|iem)?|monday)$/, /^(?:wtor(?:ek|ku|kiem)|tuesday)$/,
    /^(?:[śs]rod[aęeyą]|wednesday)$/, /^(?:czwart(?:ek|ku|kiem)|thursday)$/, /^(?:pi[ąa]t(?:ek|ku|kiem)|friday)$/,
    /^(?:sobot[aęyą]|sobocie|saturday)$/,
]

// the day (a Date at midnight, or null), whether it was a weekday, and the time ("HH:MM" or "")
function find(text, now) {
    const today = new Date(now.getFullYear(), now.getMonth(), now.getDate())
    const plus = n => new Date(today.getFullYear(), today.getMonth(), today.getDate() + n)
    let day = null, at = "", weekday = false
    const said = String(text).slice(0, 2000).toLowerCase().replace(/\b(?:the )?day after tomorrow\b/g, "pojutrze")
    for (const raw of said.split(/[\s,;()"„”]+/)) {
        const word = raw.replace(/[.!?:]+$/, "")
        const clock = /^(\d{1,2}):(\d{2})$/.exec(word), date = /^(\d{4})-(\d{2})-(\d{2})$/.exec(word)
        if (clock && at === "" && Number(clock[1]) < 24 && Number(clock[2]) < 60) at = ("0" + clock[1]).slice(-2) + ":" + clock[2]
        else if (date && !day) {
            const d = new Date(Number(date[1]), Number(date[2]) - 1, Number(date[3]))
            if (d.getMonth() === Number(date[2]) - 1 && d >= today) day = d
        } else if (!day) {
            const near = words.find(w => w[0].test(word))
            const which = weekdays.findIndex(w => w.test(word))
            if (near) day = plus(near[1])
            else if (which >= 0) { day = plus((which - today.getDay() + 7) % 7); weekday = true }
        }
    }
    // "friday 9:00" said on a friday at noon is the next one
    if (weekday && at !== "" && moment(day, at) <= now) day = new Date(day.getFullYear(), day.getMonth(), day.getDate() + 7)
    return { day: day, at: at }
}
// how long there still is, a day at most: whole minutes first, so that 5 h 59 min 40 s is "6 h 0 min" and not "5 h 60 min"
function left(ms) {
    const min = Math.max(1, Math.round(ms / 60000))
    return min < 60 ? min + " min" : Math.floor(min / 60) + " h " + min % 60 + " min"
}
function moment(day, at) { return new Date(day.getFullYear(), day.getMonth(), day.getDate(), Number(at.slice(0, 2)), Number(at.slice(3))) }

// ---- the links and paths in a text, as the pieces it is made of: [text, thing or ""]
function pieces(text) {
    const out = [], find = /https?:\/\/[^\s<>"]+|~?\/[^\s<>"'\/]+\/[^\s<>"']+/gi
    const all = String(text || "")
    let from = 0, m
    while ((m = find.exec(all)) !== null) {
        let t = m[0].replace(/[.,;:!?'”]+$/, "")
        while (t.endsWith(")") && t.split(")").length > t.split("(").length) t = t.slice(0, -1).replace(/[.,;:!?]+$/, "")     // "(see https://…)"
        const link = /^https?:\/\/[^\/]/i.test(t)
        // a path begins a word: "and/or/not" and the tail of ftp://… are none
        if (t.length < 4 || !link && (/^https?:/i.test(t) || m.index > 0 && !/[\s("'„]/.test(all[m.index - 1]))) continue
        if (m.index > from) out.push([all.slice(from, m.index), ""])
        out.push([t, t])
        from = m.index + t.length
        find.lastIndex = from
    }
    if (from < all.length) out.push([all.slice(from), ""])
    return out
}
