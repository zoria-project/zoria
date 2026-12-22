.pragma library
// arcana.js — the drawings of the tarot pieces (Config.arcana: VESPER, LANTERN, ASHEN; PRESETS D59). Line art of our own
// after the old trumps, as SVG text in the preset's colours: `c` is { ink, brass, card, lamp }, each "#rrggbb".

var NAMES = { fool: "The Fool", hermit: "The Hermit", wheel: "The Wheel", death: "Death", moon: "The Moon", sun: "The Sun" }
var NUMBERS = { fool: "0", hermit: "IX", wheel: "X", death: "XIII", moon: "XVIII", sun: "XIX" }

function roman(n) {
    var signs = [[50, "L"], [40, "XL"], [10, "X"], [9, "IX"], [5, "V"], [4, "IV"], [1, "I"]], out = ""
    for (var i = 0; i < signs.length; i++) while (n >= signs[i][0]) { out += signs[i][1]; n -= signs[i][0] }
    return out
}

function path(d, stroke, width, fill, more) {
    return "<path d='" + d + "' stroke='" + (stroke || "none") + "' stroke-width='" + (width || 1) + "' fill='" + (fill || "none")
        + "' stroke-linejoin='round' stroke-linecap='round' " + (more || "") + "/>"
}
function circle(x, y, r, stroke, fill, width) {
    return "<circle cx='" + x + "' cy='" + y + "' r='" + r + "' stroke='" + (stroke || "none") + "' stroke-width='" + (width || 1) + "' fill='" + (fill || "none") + "'/>"
}
function rays(x, y, from, to, n, colour, width) {
    var d = ""
    for (var k = 0; k < n; k++) {
        var a = k * 2 * Math.PI / n, r = k % 2 ? from + (to - from) * 0.62 : to
        d += "M" + (x + Math.cos(a) * from).toFixed(2) + "," + (y + Math.sin(a) * from).toFixed(2) + "L" + (x + Math.cos(a) * r).toFixed(2) + "," + (y + Math.sin(a) * r).toFixed(2)
    }
    return path(d, colour, width)
}
// a moon with a face looking right, its lit half to the left
function face(x, y, r, c) {
    var p = function (dx, dy) { return (x + r * dx).toFixed(2) + "," + (y + r * dy).toFixed(2) }
    return circle(x, y, r, c.ink, c.card)
        + path("M" + p(-0.1, -1) + "A" + r + "," + r + " 0 0 0 " + p(-0.1, 1) + "C" + p(0.3, 0.6) + " " + p(0.1, 0.42) + " " + p(0.22, 0.3) + "L" + p(0.12, 0.2)
               + "L" + p(0.42, 0.02) + "L" + p(0.14, -0.24) + "C" + p(0.24, -0.5) + " " + p(0.12, -0.8) + " " + p(-0.1, -1) + "Z", c.ink, 1, c.ink)
        + path("M" + p(-0.18, -0.2) + "Q" + p(-0.06, -0.3) + " " + p(0.06, -0.2), c.card, 1.1)
}
function tower(x, y, w, h, c) {
    var s = w / 5
    return path("M" + x + "," + (y + h) + "V" + y + "h" + s + "v4h" + s + "v-4h" + s + "v4h" + s + "v-4h" + s + "V" + (y + h), c.ink, 1, c.card)
        + path("M" + (x + w / 2 - 2) + "," + (y + h * 0.45) + "v-6q2,-4 4,0v6z", c.ink, 0.8, c.lamp)
}
function drop(x, y, c) { return path("M" + x + "," + y + "c3,5 3.4,8 0,8.6c-3.4,-.6 -3,-3.6 0,-8.6Z", c.brass, 0.8, c.brass) }

var plates = {
    moon: function (c) {
        var s = rays(50, 46, 25, 38, 32, c.brass, 0.9) + face(50, 46, 20, c), at = [[22, 74], [34, 84], [50, 88], [66, 84], [78, 74]]
        for (var i = 0; i < at.length; i++) s += drop(at[i][0], at[i][1], c)
        return s + tower(6, 88, 16, 40, c) + tower(78, 88, 16, 40, c) + path("M0,128Q25,118 50,128T100,128M46,148C40,138 60,134 50,124C46,120 52,116 50,108", c.ink, 0.9)
    },
    sun: function (c) {
        var s = rays(50, 50, 27, 44, 32, c.brass, 1.1) + circle(50, 50, 22, c.ink, c.card)
            + path("M40,46q3,-3 6,0M54,46q3,-3 6,0M50,47v7h-3M42,59q8,6 16,0", c.ink, 1.1)
            + path("M4,122H96M4,132H96M4,142H96M20,122V132M48,122V132M76,122V132M34,132V142M62,132V142", c.ink, 0.9)
        var at = [16, 84]
        for (var i = 0; i < 2; i++) {
            s += path("M" + at[i] + ",122V106", c.brass, 1.2)
            for (var k = 0; k < 8; k++) s += path("M0,-4C-3,-7 -2,-10 0,-11C2,-10 3,-7 0,-4Z", c.brass, 0.8, c.card, "transform='translate(" + at[i] + " 100) rotate(" + k * 45 + ")'")
            s += circle(at[i], 100, 3.6, c.ink, c.lamp)
        }
        return s
    },
    hermit: function (c) {
        return path("M50,30C38,34 34,52 32,70L24,136H72L66,72C64,52 60,34 50,30Z", c.ink, 1.1, c.card) + path("M50,36C44,40 43,50 46,56H56C58,50 56,40 50,36Z", c.ink, 0.9, c.card)
            + path("M22,52V138", c.brass, 1.8) + path("M66,66L82,62", c.ink) + "<circle cx='84' cy='74' r='22' fill='" + c.lamp + "' fill-opacity='.10'/>"
            + path("M84,60V64M78,64H90L88,84H80Z", c.ink, 1, c.card) + path("M84,68l1.6,4 4,.4 -3,2.6 1,4 -3.6,-2.2 -3.6,2.2 1,-4 -3,-2.6 4,-.4z", c.brass, 0.8, c.lamp)
            + path("M6,140Q30,130 52,139T96,136", c.brass)
    },
    fool: function (c) {
        return rays(80, 28, 10, 17, 16, c.brass, 0.9) + circle(80, 28, 8, c.brass) + path("M4,118L40,112L58,118L62,148M58,118L98,148", c.ink)
            + path("M44,112L42,84C40,74 50,66 55,74L60,96L64,114", c.ink, 1, c.card) + circle(50, 62, 7, c.ink, c.card) + path("M43,60Q50,48 59,56", c.brass, 1.2)
            + path("M56,80L72,72M28,42L62,84", c.brass, 1.4) + path("M28,42c-10,-4 -14,8 -4,10c6,1 8,-6 4,-10Z", c.brass, 1, c.card)
            + path("M22,112l4,-8 8,0 3,6M26,104l-4,-5", c.ink)
    },
    wheel: function (c) {
        var d = "", s = circle(50, 76, 38, c.ink, c.card) + circle(50, 76, 26, c.brass)
        for (var k = 0; k < 8; k++) { var a = k * Math.PI / 4; d += "M" + (50 + Math.cos(a) * 8).toFixed(2) + "," + (76 + Math.sin(a) * 8).toFixed(2) + "L" + (50 + Math.cos(a) * 38).toFixed(2) + "," + (76 + Math.sin(a) * 38).toFixed(2) }
        s += path(d, c.ink, 0.9) + circle(50, 76, 8, c.ink, c.lamp)
        var at = [[10, 24], [90, 24], [10, 130], [90, 130]]
        for (var i = 0; i < 4; i++) s += path("M" + at[i][0] + "," + (at[i][1] - 6) + "l1.6,4.4 4.4,1.6 -4.4,1.6 -1.6,4.4 -1.6,-4.4 -4.4,-1.6 4.4,-1.6z", c.brass, 0.8)
        return s
    },
    death: function (c) {                       // the scythe and the white rose of the old card's banner
        var s = path("M20,142L74,22", c.brass, 1.8) + path("M74,22C54,12 28,18 12,38C34,28 54,29 71,31Z", c.ink, 1, c.card), g = ""
        for (var k = 0; k < 5; k++) g += path("M0,-4C-12,-12 -10,-25 0,-28C10,-25 12,-12 0,-4Z", c.ink, 1, c.card, "transform='rotate(" + k * 72 + ")'")
        for (var i = 0; i < 5; i++) g += path("M0,-3C-6,-8 -5,-14 0,-16C5,-14 6,-8 0,-3Z", c.ink, 0.9, c.card, "transform='rotate(" + (i * 72 + 36) + ")'")
        return s + "<g transform='translate(60 92)'>" + g + circle(0, 0, 4.5, "none", c.lamp) + "</g>" + path("M62,122C64,132 60,141 52,148M63,131q12,-8 18,0q-9,7 -18,2", c.brass)
    }
}

function svg(w, h, body) {
    return "data:image/svg+xml;utf8," + encodeURIComponent("<svg xmlns='http://www.w3.org/2000/svg' width='" + w + "' height='" + h + "' viewBox='0 0 " + w + " " + h + "'>" + body + "</svg>")
}
function plate(name, c) { return plates[name] ? svg(100, 150, plates[name](c)) : "" }
function emblem(c) { return svg(28, 28, rays(14, 14, 8.6, 13.4, 16, c.brass, 1.1) + face(14, 14, 7, c)) }       // the launcher's button
function sunburst(c) { return svg(38, 38, rays(19, 19, 10, 18, 12, c.brass, 1) + circle(19, 19, 7, c.brass, c.card, 1.4) + circle(19, 19, 3, "none", c.ink)) }

// the aces as tracks, `w` x 44: the hilt and the blade; the staff with its leaves. What is filled in is the slider's.
var HILT = 46                                    // where the blade begins
function sword(w, c) {
    var e = w - 1, d = ""
    for (var x = 20; x < 42; x += 7) d += "M" + x + ",19v6"
    return svg(w, 44, path("M" + HILT + ",16H" + (e - 20) + "L" + e + ",22L" + (e - 20) + ",28H" + HILT + "Z", c.ink, 1, c.card)
        + path("M14,22H42", c.brass, 5) + path(d, c.card, 1.2) + circle(8, 22, 5, c.brass, c.card) + path("M43,7q-4,15 0,30M39,7h8M39,37h8", c.brass, 1.8))
}
function wand(w, c) {
    var s = path("M4,22H" + (w - 4), c.brass, 4) + path("M4,22H" + (w - 4), c.card, 2)
    for (var k = 1; k <= 4; k++) {
        var x = Math.round(w * k / 5), up = k % 2 ? 1 : -1
        s += path("M" + x + ",22q8," + -11 * up + " 18," + -10 * up + "q-2," + 9 * up + " -18," + 10 * up, c.brass, 1, c.card)
    }
    return svg(w, 44, s)
}
