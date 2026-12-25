.pragma library
// cron.js — a schedule as ALMANAC takes it ("daily", "Mon..Fri 09:00", "*-*-* 18:30", "every 15min", or cron's own five
// fields) as cron says it. "" when cron cannot say it: nothing is guessed. Where there is no systemd (OpenRC), your timers
// are lines of your crontab.
const DAYS = ["sun", "mon", "tue", "wed", "thu", "fri", "sat"]

function day(w) { return DAYS.indexOf(String(w).slice(0, 3).toLowerCase()) }

function days(s) {                                       // "Mon..Fri", "Mon,Wed", "Sat-Sun" → "1-5", "1,3", "6,0"
    const out = []
    for (const part of s.split(",")) {
        const m = part.match(/^([a-z]+)(?:(?:\.\.|-)([a-z]+))?$/i)
        if (!m || day(m[1]) < 0 || (m[2] && day(m[2]) < 0)) return ""
        const a = day(m[1]), b = m[2] ? day(m[2]) : a
        out.push(a === b ? String(a) : a < b ? a + "-" + b : a + "-6," + (b ? "0-" + b : "0"))      // over the end of the week
    }
    return out.join(",")
}

function every(n, unit) {
    const u = unit.toLowerCase()
    if (/^(m|min|mins|minute|minutes)$/.test(u)) return n === 1 ? "* * * * *" : n < 60 && 60 % n === 0 ? "*/" + n + " * * * *" : n % 60 === 0 ? every(n / 60, "h") : ""
    if (/^(h|hr|hour|hours)$/.test(u)) return n === 1 ? "0 * * * *" : n < 24 && 24 % n === 0 ? "0 */" + n + " * * *" : n === 24 ? "0 0 * * *" : ""
    if (/^(d|day|days)$/.test(u)) return n === 1 ? "0 0 * * *" : n === 7 ? "0 0 * * 0" : ""
    if (/^(w|week|weeks)$/.test(u)) return n === 1 ? "0 0 * * 0" : ""
    return ""
}

function cron(schedule) {
    const s = String(schedule).trim().replace(/\s+/g, " ")
    if (/^@?(hourly|daily|weekly|monthly|yearly|annually|reboot|midnight)$/i.test(s)) return "@" + s.replace("@", "").toLowerCase()
    const e = s.match(/^every (\d{1,4}) ?([a-z]+)$/i)
    if (e) return Number(e[1]) > 0 ? every(Number(e[1]), e[2]) : ""
    const f = s.split(" ")
    if (f.length === 5 && f.every(x => /^[\d*\/,a-z-]+$/i.test(x)) && f.slice(0, 3).every(x => /^[\d*\/,-]+$/.test(x))) return s      // cron's own
    let week = "*", dom = "*", month = "*", time = ["0", "0"], said = false
    for (const x of f) {
        let m
        if ((m = x.match(/^(\d{1,2}):(\d{2})(?::00)?$/)) && Number(m[1]) < 24 && Number(m[2]) < 60) time = [String(Number(m[2])), String(Number(m[1]))], said = true
        else if ((m = x.match(/^\*-(\*|\d{1,2})-(\*|\d{1,2})$/)) && (m[1] === "*" || Number(m[1]) > 0 && Number(m[1]) < 13) && (m[2] === "*" || Number(m[2]) > 0 && Number(m[2]) < 32)) {
            month = m[1] === "*" ? "*" : String(Number(m[1])), dom = m[2] === "*" ? "*" : String(Number(m[2])), said = true
        } else if (days(x) !== "") week = days(x), said = true
        else return ""
    }
    // cron runs on either of the two when both are given, systemd only when both agree
    return said && !(week !== "*" && dom !== "*") ? time[0] + " " + time[1] + " " + dom + " " + month + " " + week : ""
}

// the lines of a crontab: a mark that says whose, then the job. cron turns a bare % into a new line
function line(name, desc, schedule, command) {
    const one = s => String(s).trim().replace(/[\r\n]+/g, " ")
    return "# ZORIA: " + one(name) + (one(desc) ? " — " + one(desc) : "") + "\n" + cron(schedule) + " " + String(command).trim().replace(/[\r\n]+/g, "; ").replace(/%/g, "\\%") + "\n"
}
