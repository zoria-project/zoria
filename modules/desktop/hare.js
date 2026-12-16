// Derive elapsed time from the saved checkpoint, while the pet is visible.
function clamp(n) { return Math.max(0, Math.min(100, n)) }
function advance(saved, now) {
    const s = saved || {}
    const hours = Math.max(0, now - (s.time ?? now)) / 3600000
    const energy = clamp(s.energy ?? 90)
    const sleep = s.sleeping ? Math.min(hours, (100 - energy) / 30) : 0
    const awake = hours - sleep
    return {
        time: now, born: s.born ?? now, bond: s.bond ?? 0,
        food: clamp((s.food ?? 80) - 5 * awake - 2 * sleep),
        joy: clamp((s.joy ?? 80) - 4 * awake),
        clean: clamp((s.clean ?? 100) - 3 * hours),
        energy: clamp(energy + 30 * sleep - 6 * awake),
        sleeping: !!s.sleeping && energy + 30 * sleep < 100
    }
}
function care(saved, now, action) {
    const s = advance(saved, now)
    if (action === "sleep") s.sleeping = !s.sleeping && s.energy < 100
    else if (!s.sleeping) {
        if (action === "feed" && s.food < 100) {
            s.food = clamp(s.food + 25)
            s.clean = clamp(s.clean - 3)
        } else if (action === "play" && s.energy >= 10 && s.food >= 5) {
            s.joy = clamp(s.joy + 20)
            s.energy -= 10
            s.food -= 5
            s.clean = clamp(s.clean - 5)
        } else if (action === "wash" && s.clean < 100) s.clean = 100
        else return s
        s.bond++
    }
    return s
}
function mood(s) {
    if (s.sleeping) return "Zzz"
    if (s.food < 20) return "Hungry"
    if (s.energy < 15) return "Sleepy"
    if (s.clean < 30) return "Muddy"
    if (s.joy < 35) return "Bored"
    return s.joy > 85 ? "Delighted" : "Happy"
}
