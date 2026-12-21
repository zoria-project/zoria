// aq.js — the Anglossic Qabbala for GHOST's launcher card (IdentCard.qml, PRESETS D55): A is 10, B 11, … Z 35, a digit is
// itself, and a name is the sum of its letters. Names with the same sum stand for each other. ZORIA = GHOST = 114.
.pragma library

function value(name) {
    let sum = 0
    for (const c of String(name).replace(/[Łł]/g, "L").replace(/[Øø]/g, "O").normalize("NFD").toUpperCase()) {
        const code = c.charCodeAt(0)
        if (code >= 65 && code <= 90) sum += code - 55
        else if (code >= 48 && code <= 57) sum += code - 48
    }
    return sum
}

// number -> the names that have it, in the order given, each once
function index(names) {
    const out = {}
    for (const name of names) {
        const n = value(name)
        if (n === 0) continue
        const list = out[n] || (out[n] = [])
        if (!list.some(x => x.toUpperCase() === String(name).toUpperCase())) list.push(String(name))
    }
    return out
}

// "114 = GHOST = LEMUR", or the number alone when nothing else has it; "" for a name without a letter or a digit
function line(name, table) {
    const n = value(name)
    if (n === 0) return ""
    const others = (table[n] || []).filter(x => x.toUpperCase() !== String(name).trim().toUpperCase()).slice(0, 2)
    return [String(n)].concat(others).join(" = ")
}
