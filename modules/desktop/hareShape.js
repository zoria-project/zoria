.pragma library
// The rabbit, drawn on a grid of 44 × 46: black fur, a cream outline, as NOX's cat. Each pose is a handful of ovals; what
// comes out is the runs of one colour, row by row, worked out once and kept. What it wears is put on the same grid, so it
// fits every pose; under a hat or a nightcap the ears hang down.
const W = 44, H = 46, TOP = 8
const COLORS = ["", "#141016", "#ffffff", "#e58aa8", "#f2b01e", "#f3e9d2", "#7d7468",
    "#c8553d", "#8e3527", "#7f9bb3", "#4d5f73", "#3b3350", "#5a4f78", "#b9b0a2", "#26211f", "#8fae7a", "#5e7350", "#e0a63a", "#6d4c36", "#4f3626"]
const FUR = 1, WHITE = 2, PINK = 3, EYE = 4, LINE = 5, FOLD = 6
const RED = 7, WINE = 8, BLUE = 9, NAVY = 10, NIGHT = 11, VIOLET = 12, STEEL = 13, INK = 14, GOLD = EYE, CREAM = LINE
const LEAF = 15, MOSS = 16, OCHRE = 17, BROWN = 18, BARK = 19
// wool and cloth that take a dye (scarf, jumper, beret; cloak and hood), each with its shade: numbers past the colours above
const WOOL = 30, WOOL2 = 31, CLOTH = 32, CLOTH2 = 33
const DYES = {
    own: [RED, WINE, NIGHT, VIOLET].map(i => COLORS[i]), red: ["#c8553d", "#8e3527", "#7a2f24", "#a8442f"], blue: ["#4f6f94", "#33496a", "#2f4460", "#4f6f94"],
    green: ["#6f8f5b", "#4a6340", "#3c5234", "#5f7d4e"], violet: ["#7a69a6", "#4d4270", "#3b3350", "#5a4f78"], bone: ["#d9ccb0", "#a39a8d", "#a39a8d", "#d9ccb0"],
    black: ["#3a3634", "#26211f", "#26211f", "#46413e"]
}
const POSES = {
    sit: { ovals: [[25,26,11,9.5],[29,28,8,7.5],[13,19,7.5,6.5],[17,26,7,8],[12.5,7,2.3,8.5,-.12],[18,7.5,2.3,8.5,.22],[37,28,3.4,3.2],[27,34.5,8,2],[13,34.5,4,1.8]],
        ears: [[12.6,8,.9,5.5,-.12],[17.7,8.5,.9,5.5,.22]], breast: [[14.5,27,3.6,5]], eye: [9,18], nose: [5.5,20.5], tail: [37,28,2,1.8],
        folds: [[29,28,7,6.5,2.9,4.9],[13,19,6.5,6,.3,1.3]] },
    up: { ovals: [[24,24,8,11],[27,29,8.5,6.5],[18,13.5,7,6],[18,3,2.1,7,-.05],[23,3.5,2.1,7,.25],[35,31,3.2,3],[26,35,8,1.9],[16,23,2.6,1.8]],
        ears: [[18,4,.8,4.5,-.05],[22.7,4.5,.8,4.5,.25]], breast: [[20,24,3.6,7]], eye: [14,12.5], nose: [10.8,15], tail: [35,31,1.9,1.7],
        folds: [[27,29,7,6,3,4.9],[18,13.5,6,5.5,.4,1.7]] },
    sleep: { ovals: [[25,28.5,14,7.5],[11,29.5,7.5,6],[21,23.5,9,2.2,.12],[20,26,9,2.2,.2],[39,29,3.2,3]],
        ears: [[21,23.5,6,.8,.12]], breast: [[13,33.5,6,1.2]], shut: [7.5,29.5], nose: [3.8,31], tail: [39,29,1.9,1.7],
        folds: [[30,29,8,5.5,3,4.7],[11,29.5,7,5.5,-1,.6]] },
    hop: { ovals: [[25,20,12,7.5,-.18],[33,22,7,6.5],[10,16,7,6],[17,9,8,2.2,.35],[18,12,8,2.2,.2],[18,14,5,2.5],[41,18,2.8,2.6],[38,30,6.5,2,.7],[12,27,5,1.8,-.8]],
        ears: [[17,9,5,.8,.35]], breast: [[21,25,8,1.6,-.12]], eye: [6.5,15], nose: [3,17.5], tail: [41,18,1.6,1.5], folds: [[33,22,6,5.5,2.4,4.4]] },
    dig: { ovals: [[27,20,10,9,.5],[31,24,8,8],[13,29,7,5.8],[19,20.5,2.2,7,-.9],[22,24,2.2,7,-1.1],[38,16,3.2,3],[30,35,8,1.9],[8,34.5,5,1.6,.3]],
        ears: [[19,20.5,.8,4.5,-.9]], breast: [[20,31,5,2]], eye: [10,29], nose: [6.6,32], tail: [38,16,1.9,1.7], folds: [[31,24,7,7,1.8,3.9]] }
}
// the same poses to a tailor: which ovals are the head, the ears, the trunk and the hip; where a knot sits at the neck; how
// low a cloak reaches; and an ear that hangs, with its pink
const CUT = {
    sit:   { head: 2, ears: [4, 5], trunk: [0, 3], hip: [1], knot: [12, 26], hem: 33, lop: [17.6,22,2.7,7.6,-.12], lopInner: [17.7,23,1,5,-.12] },
    up:    { head: 2, ears: [3, 4], trunk: [0], hip: [1], knot: [18, 20], hem: 34, lop: [22.4,17,2.6,7.6,-.15], lopInner: [22.5,18,1,5,-.15] },
    sleep: { head: 1, ears: [2, 3], trunk: [0], hip: [], knot: [17, 33], hem: 34, lop: [20,29.5,2.5,5.8,-.45], lopInner: [20.2,30,1,3.6,-.45] },
    hop:   { head: 2, ears: [3, 4, 5], trunk: [0], hip: [1], knot: [14, 23], hem: 28, lop: [18.5,15.5,7.6,2.6,.3], lopInner: [19.5,15.8,5,.9,.3] },
    dig:   { head: 2, ears: [3, 4], trunk: [0], hip: [1], knot: [23, 30], hem: 33, lop: [20,29,2.6,7,-.35], lopInner: [20.2,29.8,1,4.6,-.35] }
}
const HEADWEAR = ["nothing", "hat", "nightcap", "headphones", "glasses", "pointed hat", "beret", "lamp", "hood", "wreath", "crown"]
const BODYWEAR = ["nothing", "scarf", "jumper", "cloak", "bell", "raincoat", "satchel", "ruff", "wings"]
const COVERS = ["hat", "nightcap", "pointed hat", "beret", "lamp", "hood"]      // the ears hang under these
const SEWN = {                      // from the head's middle: how far left it starts, and how many of its rows cover the head
    hat: { left: -9, over: 2, ink: { k: VIOLET, r: GOLD }, rows: [".....kkkkkk......", "....kkkkkkkk.....", "....kkkkkkkk.....", "....kkkkkkkk.....",
        "....kkkkkkkk.....", "....rrrrrrrr.....", "....rrrrrrrr.....", ".kkkkkkkkkkkkkkk.", "kkkkkkkkkkkkkkkkk"] },
    nightcap: { left: -7, over: 7, ink: { b: BLUE, c: NAVY, w: CREAM }, rows: ["......bbbbb...........", "....bbbbbbbbb.........", "...bbbbbbbbbbbb.......",
        "..bbbbbbccbbbbbbb.....", "..bbbbbbbbccbbbbbbb...", ".bbbbbbbbbbbbccbbbbb..", ".bbbbbbbbbbbbb.ccbbb..", "wwwwwwwwwwwwwww.bbbbb.",
        "wwwwwwwwwwwwwww..bbbb.", ".................www..", "................wwwww.", "................wwwww.", ".................www.."] },
    "pointed hat": { left: -10, over: 2, ink: { k: NIGHT, v: VIOLET, r: GOLD }, rows: ["............kkk......", "..........kkkkk......", ".........kkkkkk......",
        ".........kkkkv.......", "........kkkkkv.......", "........kkkkkv.......", ".......kkkkkkvv......", ".......kkkkkkkv......", "......kkkkkkkkvv.....",
        "......rrrrrrrrrr.....", "......kkkkkkkkkv.....", ".kkkkkkkkkkkkkkkkkk..", "kkkkkkkkkkkkkkkkkkkk."] },
    beret: { left: -9, over: 4, ink: { r: WOOL, w: WOOL2 }, rows: [".........rr.........", "....rrrrrrrrrr......", "..rrrrrrrrrrrrrr....", ".rrrrrrrrrrrrrrrr...",
        ".rrrrrrrrrrrrrrrw...", "..wwrrrrrrrrrwww....", "....wwwwwwwww......."] },
    lamp: { left: -9, over: 4, ink: { y: OCHRE, d: BROWN, l: WHITE, k: INK }, rows: ["......yyyyyy.....", "....yyyyyyyyyy...", "...yyyyyyyyyyyy..", ".kkyyyyyyyyyyyy..",
        "lllkyyyyyyyyyyyy.", "lllkyyyyyyyyyyyy.", ".kkddddddddddddd.", ".dddddddddddddddd"] }
}
const kept = {}
// as: { closed: its eyes, breath: the back a pixel higher (asleep), low: its ears laid back, head, body, dye: what it wears }.
// A name that is not in HEADWEAR, BODYWEAR or DYES is nothing.
function runs(pose, as) {
    as = as || {}
    if (!POSES[pose]) pose = "sit"
    const head = HEADWEAR.indexOf(as.head) > 0 ? as.head : "", body = BODYWEAR.indexOf(as.body) > 0 ? as.body : ""
    const dye = DYES[as.dye] ? as.dye : "own", closed = !!as.closed, breath = !!as.breath
    const hangs = !!as.low || COVERS.indexOf(head) >= 0
    const key = [pose, closed, breath, hangs, head, body, dye].join()
    if (kept[key]) return kept[key]
    const p = POSES[pose], cut = CUT[pose]
    const g = Array.from({ length: H }, () => new Array(W).fill(0))
    function put(x, y, v) { x = Math.round(x); y = Math.round(y + TOP); if (x >= 0 && y >= 0 && x < W && y < H) g[y][x] = v }
    function inside(o, x, y, more) {
        const cos = Math.cos(o[4] || 0), sin = Math.sin(o[4] || 0), dx = x - o[0], dy = y - o[1] - TOP
        const a = (dx * cos + dy * sin) / (o[2] + (more || 0)), b = (-dx * sin + dy * cos) / (o[3] + (more || 0))
        return a * a + b * b <= 1
    }
    function each(f) { for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) f(x, y) }
    function oval(o, v) { each((x, y) => { if (inside(o, x, y)) g[y][x] = v }) }
    const face = p.ovals[cut.head], trunk = cut.trunk.map(i => p.ovals[i]), back = trunk.concat(cut.hip.map(i => p.ovals[i]))
    function covered(x, y) { return inside(face, x, y) || (!hangs && cut.ears.some(i => inside(p.ovals[i], x, y))) }      // no cloth over the head
    const mid = trunk[0]
    if (body === "wings") {                                               // a moth's, behind its back
        const x0 = Math.min(mid[0] + 3, W - 13), y0 = mid[1] - mid[3] + 3
        const pair = [[x0 + 7, y0 - 3, 3.4, 6.5, .85], [x0 + 1, y0 - 6, 4, 8.6, .3]]
        pair.forEach((o, i) => {
            each((x, y) => { if (inside(o, x, y, 1.1)) g[y][x] = BROWN })
            oval(o, i ? CREAM : STEEL)
            each((x, y) => { if (inside(o, x, y, -.6) && !inside(o, x, y, -1.5) && y - TOP < o[1]) g[y][x] = OCHRE })
            for (let k = 0; k < 4; k++) put(o[0] + k % 2, o[1] - 2 + (k > 1 ? 1 : 0), INK)
        })
    }
    p.ovals.forEach((o, i) => { if (!hangs || cut.ears.indexOf(i) < 0) oval(breath && i === 0 ? [o[0], o[1] - .6, o[2], o[3] + .6] : o, FUR) })
    if (!hangs) p.ears.forEach(o => oval(o, PINK))
    p.breast.forEach(o => oval(o, WHITE))
    oval(p.tail, WHITE)
    for (const f of hangs ? p.folds.slice(0, 1) : p.folds) for (let t = f[4]; t <= f[5]; t += .04) put(f[0] + Math.cos(t) * f[2], f[1] + Math.sin(t) * f[3], FOLD)
    if (body === "jumper") each((x, y) => {
        if (covered(x, y) || !trunk.some(o => inside(o, x, y)) || cut.hip.some(i => inside(p.ovals[i], x, y, -1.4))) return
        g[y][x] = Math.floor(Math.hypot(x - face[0], y - TOP - face[1]) / 2.6) % 2 ? CREAM : WOOL
    })
    if (body === "cloak") each((x, y) => {
        if (covered(x, y) || y - TOP > cut.hem || !back.some(o => inside(o, x, y, .8)) || (pose !== "sleep" && inside(p.breast[0], x, y))) return
        g[y][x] = Math.round(x * .8 + y * .28) % 7 === 0 ? CLOTH2 : CLOTH
    })
    if (body === "raincoat") each((x, y) => {
        if (covered(x, y) || y - TOP > cut.hem - 1 || !back.some(o => inside(o, x, y, .8))) return
        g[y][x] = y - TOP > cut.hem - 2 || Math.abs(Math.hypot(x - face[0], y - TOP - face[1]) - face[2] - 6) < .5 ? BROWN : OCHRE
    })
    if (body === "satchel") {
        each((x, y) => { if (!covered(x, y) && back.some(o => inside(o, x, y)) && Math.abs(Math.hypot(x - face[0], y - TOP - face[1]) - face[2] - 4) < .9) g[y][x] = BARK })
        for (let j = 0; j < 9; j++) for (let i = 0; i < 11; i++)
            if (i % 10 || j % 8) put(mid[0] - 1 + i, mid[1] - mid[3] - 3 + j, j === 4 || i % 10 === 0 ? BARK : i === 5 && j === 5 ? GOLD : BROWN)
    }
    if (body === "ruff" || body === "raincoat") {                         // round the neck, wider than a scarf; the raincoat's collar
        const to = [mid[0] - face[0], mid[1] - face[1]], far = Math.hypot(to[0], to[1]), ruff = body === "ruff"
        each((x, y) => {
            if (covered(x, y) || !inside(face, x, y, ruff ? (pose === "dig" ? 6.4 : 3.8) : 1.8) || !back.some(o => inside(o, x, y, ruff ? 2.4 : 1.2))) return
            const dx = x - face[0], dy = y - TOP - face[1]
            if ((dx * to[0] + dy * to[1]) / (Math.hypot(dx, dy) * far) < .05) return
            g[y][x] = !ruff ? BROWN : Math.floor(Math.atan2(dy, dx) * 7 + 40) % 2 ? WHITE : STEEL
        })
    }
    if (body === "scarf" || body === "bell" || body === "cloak") {        // a band where the neck is: beside the head, on the body's side
        const wide = body === "scarf" ? 3.4 : 1.6, to = [trunk[0][0] - face[0], trunk[0][1] - face[1]], far = Math.hypot(to[0], to[1])
        each((x, y) => {
            if (covered(x, y) || !inside(face, x, y, wide) || !back.some(o => inside(o, x, y, 1.2))) return
            const dx = x - face[0], dy = y - TOP - face[1]
            if ((dx * to[0] + dy * to[1]) / (Math.hypot(dx, dy) * far) < (pose === "sleep" ? .45 : .2)) return
            g[y][x] = body === "cloak" ? GOLD : body === "scarf" && (x + y) % 5 === 0 ? WOOL2 : body === "scarf" ? WOOL : RED
        })
        const k = cut.knot
        if (body === "scarf") {
            const long = pose === "sleep" ? 3 : 8, flies = pose === "hop"
            for (let j = 0; j < long; j++) for (let i = 0; i < 4; i++) put(k[0] + i + (flies ? j * .8 : 0), k[1] + j * (flies ? .4 : 1), j === long - 2 ? CREAM : j % 3 === 1 ? WOOL2 : WOOL)
        } else if (body === "cloak") for (let i = 0; i < 4; i++) put(k[0] + i % 2, k[1] + (i > 1 ? 1 : 0), GOLD)
        else {
            for (let j = -1; j < 3; j++) for (let i = -1; i < 3; i++) if (Math.abs(i - .5) + Math.abs(j - .5) < 2.6) put(k[0] + i, k[1] + j + 1, GOLD)
            put(k[0], k[1] + 3, INK)
        }
    }
    if (p.shut) for (let i = 0; i < 4; i++) put(p.shut[0] + i, p.shut[1] + (i === 0 || i === 3 ? 0 : 1), LINE)
    else if (closed) for (let i = -1; i < 2; i++) put(p.eye[0] + i, p.eye[1] + 1, LINE)
    else for (let i = 0; i < 2; i++) for (let j = 0; j < 2; j++) put(p.eye[0] + i, p.eye[1] + j, EYE)
    put(p.nose[0], p.nose[1], PINK); put(p.nose[0] + 1, p.nose[1], PINK)
    if (hangs) {
        each((x, y) => { if (g[y][x] && inside(cut.lop, x, y, 1)) g[y][x] = LINE })
        oval(cut.lop, FUR)
        oval(cut.lopInner, PINK)
    }
    if (head === "hood") {
        each((x, y) => {
            const a = (x - face[0]) / (face[2] + 1.6) * .75 - (y - TOP - face[1]) / (face[3] + 1.6) * .8
            if (inside(face, x, y, 1.6) && a > .12) g[y][x] = a < .3 ? CLOTH2 : CLOTH
        })
        for (let i = 0; i < 4; i++) for (let j = 0; j < 4 - i; j++) put(face[0] + face[2] * .5 + i, face[1] - face[3] - 1 + j, CLOTH)
    } else if (SEWN[head]) {
        const worn = SEWN[head], top = face[1] - face[3] - worn.rows.length + worn.over
        worn.rows.forEach((row, j) => { for (let i = 0; i < row.length; i++) if (row[i] !== ".") put(face[0] + worn.left + i, top + j, worn.ink[row[i]]) })
    } else if (head === "headphones") {
        const x = face[0] + 2.4, y = face[1]
        for (let t = -Math.PI; t <= 0; t += .03) for (let i = 0; i < 2; i++) put(x - 1.4 + Math.cos(t) * (2.4 + i * .2), y - 1 + Math.sin(t) * (face[3] + i), STEEL)
        for (let j = -3; j < 4; j++) for (let i = -2; i < 3; i++) if (Math.abs(i) + Math.abs(j) < 5) put(x + i, y + 1 + j, i === 0 && Math.abs(j) < 2 ? RED : STEEL)
    } else if (head === "crown") {
        const y = face[1] - face[3]
        for (let i = -5; i < 6; i++) {
            put(face[0] + i, y + 1, GOLD); put(face[0] + i, y, GOLD)
            if (i % 5 === 0 || i % 2) put(face[0] + i, y - 1, GOLD)
            if (i % 5 === 0) put(face[0] + i, y - 2, i ? GOLD : RED)
        }
    } else if (head === "wreath") {
        for (let i = -6; i < 7; i++) {
            const y = face[1] - face[3] + 1 + i * i / 16
            put(face[0] + i, y + 1, MOSS); put(face[0] + i, y, LEAF); put(face[0] + i, y - 1, i % 2 ? LEAF : MOSS)
        }
        for (let i = -4; i < 6; i += 4) for (let k = 0; k < 4; k++) put(face[0] + i + k % 2, face[1] - face[3] + (k > 1 ? 1 : 0) + i * i / 16, [WHITE, RED, PINK][i / 4 + 1])
    } else if (head === "glasses") {
        const e = p.eye || [p.shut[0] + 1, p.shut[1]]
        for (let j = -2; j < 4; j++) for (let i = -2; i < 4; i++) if ((i === -2 || i === 3) !== (j === -2 || j === 3)) put(e[0] + i, e[1] + j, GOLD)
        for (let i = 4; i < 8; i++) put(e[0] + i, e[1], GOLD)
    }
    const edge = []
    for (let y = 0; y < H; y++) for (let x = 0; x < W; x++)
        if (!g[y][x] && [[1,0],[-1,0],[0,1],[0,-1]].some(d => g[y + d[1]] && g[y + d[1]][x + d[0]])) edge.push([x, y])
    for (const e of edge) g[e[1]][e[0]] = LINE
    const out = []
    for (let y = 0; y < H; y++) for (let x = 0; x < W;) {
        const v = g[y][x]
        let w = 1
        while (x + w < W && g[y][x + w] === v) w++
        if (v) out.push([x, y, w, v < WOOL ? COLORS[v] : DYES[dye][v - WOOL]])
        x += w
    }
    return kept[key] = out
}
