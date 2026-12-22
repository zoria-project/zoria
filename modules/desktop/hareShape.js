.pragma library
// The rabbit, drawn on a grid of 44 × 46: black fur, a cream outline, as NOX's cat. Each pose is a handful of ovals; what
// comes out is the runs of one colour, row by row, worked out once and kept.
const W = 44, H = 46, TOP = 8
const COLORS = ["", "#141016", "#ffffff", "#e58aa8", "#f2b01e", "#f3e9d2", "#7d7468"]
const FUR = 1, WHITE = 2, PINK = 3, EYE = 4, LINE = 5, FOLD = 6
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
const kept = {}
// breath: the back a pixel higher, asleep
function runs(pose, closed, breath) {
    const key = pose + (closed ? "-" : "") + (breath ? "+" : "")
    if (kept[key]) return kept[key]
    const p = POSES[pose] || POSES.sit
    const g = Array.from({ length: H }, () => new Array(W).fill(0))
    function put(x, y, v) { x = Math.round(x); y = Math.round(y + TOP); if (x >= 0 && y >= 0 && x < W && y < H) g[y][x] = v }
    function oval(o, v) {
        const cos = Math.cos(o[4] || 0), sin = Math.sin(o[4] || 0)
        for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
            const dx = x - o[0], dy = y - o[1] - TOP, a = (dx * cos + dy * sin) / o[2], b = (-dx * sin + dy * cos) / o[3]
            if (a * a + b * b <= 1) g[y][x] = v
        }
    }
    p.ovals.forEach((o, i) => oval(breath && i === 0 ? [o[0], o[1] - .6, o[2], o[3] + .6] : o, FUR))
    p.ears.forEach(o => oval(o, PINK))
    p.breast.forEach(o => oval(o, WHITE))
    oval(p.tail, WHITE)
    for (const f of p.folds) for (let t = f[4]; t <= f[5]; t += .04) put(f[0] + Math.cos(t) * f[2], f[1] + Math.sin(t) * f[3], FOLD)
    if (p.shut) for (let i = 0; i < 4; i++) put(p.shut[0] + i, p.shut[1] + (i === 0 || i === 3 ? 0 : 1), LINE)
    else if (closed) for (let i = -1; i < 2; i++) put(p.eye[0] + i, p.eye[1] + 1, LINE)
    else for (let i = 0; i < 2; i++) for (let j = 0; j < 2; j++) put(p.eye[0] + i, p.eye[1] + j, EYE)
    put(p.nose[0], p.nose[1], PINK); put(p.nose[0] + 1, p.nose[1], PINK)
    const edge = []
    for (let y = 0; y < H; y++) for (let x = 0; x < W; x++)
        if (!g[y][x] && [[1,0],[-1,0],[0,1],[0,-1]].some(d => g[y + d[1]] && g[y + d[1]][x + d[0]])) edge.push([x, y])
    for (const e of edge) g[e[1]][e[0]] = LINE
    const out = []
    for (let y = 0; y < H; y++) for (let x = 0; x < W;) {
        const v = g[y][x]
        let w = 1
        while (x + w < W && g[y][x + w] === v) w++
        if (v) out.push([x, y, w, COLORS[v]])
        x += w
    }
    return kept[key] = out
}
