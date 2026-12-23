// Matrices, counted: C = A x B, eight by eight, really multiplied. One cell of C at a time: the row of A (red) and the
// column of B (teal) light up, their eight products are added on the right, the sum goes into its cell. When C is full it
// moves to A's place and the next one is counted against a new B.
const float N = 8., CELL = .5;                        // CELL: seconds to count one cell
const vec2 S = vec2(23., 15.);
const vec3 INK = vec3(.949, .933, .965), RED = vec3(1., .165, .333), TEAL = vec3(.10, .70, .61), YEL = vec3(.949, .831, .227), ICE = vec3(.45, .78, 1.), BG = vec3(.047, .039, .063);
const int FONT[11] = int[11](31599, 9367, 29671, 29647, 23497, 31183, 31215, 29257, 31727, 31695, 448);      // 3 x 5 bits, 0-9 and minus
vec3 c;

float h2(vec2 v) { return fract(sin(dot(v, vec2(127.1, 311.7))) * 43758.5453); }
float bitOf(int d, vec2 f) { return f.x < 0. || f.y < 0. || f.x >= 3. || f.y >= 5. ? 0. : float((FONT[d] >> (14 - (int(f.x) + 3 * int(f.y)))) & 1); }
// the digits of v, its right edge at x = 0, `z` pixels to a dot
float number(vec2 q, int v, float z) {
    vec2 f = floor(q / z); if (f.y < 0. || f.y >= 5. || f.x >= 0.) return 0.;
    int a = abs(v), k = int(floor(-f.x - 1.)) / 4, n = a > 999 ? 4 : a > 99 ? 3 : a > 9 ? 2 : 1;
    if (k > n || (k == n && v >= 0)) return 0.;
    int d = k == n ? 10 : k == 0 ? a % 10 : k == 1 ? a / 10 % 10 : k == 2 ? a / 100 % 10 : a / 1000;
    return bitOf(d, vec2(f.x + 4. * float(k + 1) , f.y));
}
int val(float m, float i, float j) { return int(floor(h2(vec2(i + 9. * m, j + 31.7 * m)) * 8.999)) - 3; }
int A(float e, float i, float j) { return val(e * 2., i, j); }
int B(float e, float i, float j) { return val(e * 2. + 1., i, j); }
int C(float e, float i, float j, float upTo) { int s = 0; for (float k = 0.; k < upTo; ++k) s += A(e, i, k) * B(e, k, j); return s; }

void plate(vec2 q, vec2 o, vec3 ink) {
    vec2 d = q - o + 6., w = S * N + 9.; vec2 e = max(-d, d - w); float out_ = max(max(e.x, e.y), 0.);
    c += ink * .055 * exp(-out_ * .09);
    if (out_ > 0.) return;
    c = BG * 1.15 + .008;
    if (d.x < 1. || d.y < 1. || d.x > w.x - 1. || d.y > w.y - 1.) c = ink * .42;
    vec2 k = min(d, w - d); if (max(k.x, k.y) < 9. && min(k.x, k.y) < 1.5) c = ink;               // lit corners
}
void cell(vec2 f, int v, vec3 ink, float heat, float lit) {
    vec2 w = S - 3.; if (f.x >= w.x || f.y >= w.y) return;
    c = mix(BG, ink, heat * (.16 + .66 * lit));
    if (f.x < 1. || f.y < 1. || f.x >= w.x - 1. || f.y >= w.y - 1.) c = ink * mix(.24, 1., lit);
    if (number(f - vec2(w.x * .5 + (abs(v) > 99 ? 6. : abs(v) > 9 ? 4. : 2.) + (v < 0 ? 1. : 0.), 4.), v, 1.) > .5) c = mix(ink * .55 + .12, INK, lit);
}

void main() {
    vec2 q = floor(p);
    const float ROUND = N * N * CELL + 6.;
    float e = floor(t / ROUND), in_ = t - e * ROUND, k = min(floor(in_ / CELL), N * N), ph = fract(in_ / CELL), full = step(N * N, k), leave = clamp((in_ - N * N * CELL - 3.) / 2.4, 0., 1.);
    float r = floor(k / N), cc = k - r * N, terms = full > .5 ? N : floor(ph * 10.) + 1.; terms = min(terms, N);

    // the night the plates hang in: a red ground, a few falling numbers far behind, the rain
    float y = q.y / 360.;
    c = mix(BG * .8, vec3(.15, .03, .075), pow(y, 2.2));
    vec2 g = vec2(floor(q.x / 14.), floor(q.y / 10.)); float sp = .5 + 1.6 * h2(vec2(g.x, 3.)), head = fract(t * sp * .07 + h2(vec2(g.x, 8.))) * 58. - 8., back = head - g.y;
    if (h2(vec2(g.x, 5.)) > .45 && back > 0. && back < 13.) c += mix(RED, vec3(.55, .2, .9), h2(g)) * number(mod(q, vec2(14., 10.)) - vec2(10., 2.), int(h2(g + floor(t * .8 + h2(g) * 5.)) * 19.) - 9, 1.) * .20 * (1. - back / 13.);

    vec2 oC = vec2(218., 182.), oA = oC - vec2(N * S.x + 21., 0.), oB = oC - vec2(0., N * S.y + 21.);
    vec2 shift = (oA - oC) * smoothstep(0., 1., leave);                       // C goes to A's place
    plate(q, oA, RED); plate(q, oB, TEAL); plate(q, oC, YEL);

    if (full < .5) {                                                          // the two beams that meet in the counted cell
        vec2 a = oA + vec2(-2., r * S.y - 2.), b = vec2(oC.x + (cc + 1.) * S.x - 1., oA.y + (r + 1.) * S.y - 1.);
        if (q.x >= a.x && q.x < b.x && q.y >= a.y && q.y < b.y) c += RED * (.13 + .22 * smoothstep(24., 0., abs(q.x - mix(a.x, b.x, ph))));
        a = oB + vec2(cc * S.x - 2., -2.), b = vec2(oB.x + (cc + 1.) * S.x - 1., oC.y + (r + 1.) * S.y - 1.);
        if (q.x >= a.x && q.x < b.x && q.y >= a.y && q.y < b.y) c += TEAL * (.13 + .22 * smoothstep(24., 0., abs(q.y - mix(a.y, b.y, ph))));
    }
    vec2 d = (q - oA) / S, i = floor(d);
    if (all(greaterThanEqual(i, vec2(0))) && all(lessThan(i, vec2(N)))) { int v = A(e, i.y, i.x); cell(mod(q - oA, S), v, RED * (1. - leave), abs(float(v)) / 5., (1. - full) * step(abs(i.y - r), .1) * (i.x < terms ? 1. : .45)); }
    d = (q - oB) / S, i = floor(d);
    if (all(greaterThanEqual(i, vec2(0))) && all(lessThan(i, vec2(N)))) { int v = B(e, i.y, i.x); cell(mod(q - oB, S), v, TEAL * (1. - leave), abs(float(v)) / 5., (1. - full) * step(abs(i.x - cc), .1) * (i.y < terms ? 1. : .45)); }
    d = (q - oC - shift) / S, i = floor(d);
    if (all(greaterThanEqual(i, vec2(0))) && all(lessThan(i, vec2(N)))) {
        float n = i.y * N + i.x; vec2 f = mod(q - oC - shift, S);
        if (n < k) { int v = C(e, i.y, i.x, N); cell(f, v, mix(v < 0 ? ICE : YEL, RED, leave), min(1., .25 + abs(float(v)) / 45.), max(.32, 1. - (k - n + ph) / 6.) * (1. - .4 * leave)); }
        else if (n == k) cell(f, C(e, i.y, i.x, terms), INK, .25, 1.);
        else { vec2 w = S - 3.; if (f.x < w.x && f.y < w.y && (f.x < 1. || f.y < 1. || f.x >= w.x - 1. || f.y >= w.y - 1.)) c = vec3(.15, .11, .18); }
    }

    // the sum as it is counted
    vec2 o = vec2(434., 47.); d = q - o;
    if (abs(d.x + 13.) < .6 && d.y > -8. && d.y < 200.) c = RED * .45;
    float rr = full > .5 ? N - 1. : r, qc = full > .5 ? N - 1. : cc, fade = 1. - leave;
    float row = floor(d.y / 18.); vec2 f = vec2(d.x, d.y - row * 18.);
    if (row >= 0. && row < N) {
        int a = A(e, rr, row), b = B(e, row, qc), m = a * b; float lit = row < terms ? 1. : .22; lit *= fade;
        float x = max(number(f - vec2(16., 0.), a, 2.) * 1., 0.);
        if (x > .5) c = RED * lit; if (number(f - vec2(52., 0.), b, 2.) > .5) c = TEAL * lit;
        vec2 z = f - vec2(24., 3.); if (z.x >= 0. && z.y >= 0. && z.x < 5. && z.y < 5. && (z.x == z.y || z.x == 4. - z.y)) c = INK * .6 * lit;
        z = f - vec2(62., 2.); if (z.x >= 0. && z.x < 9. && (z.y == 1. || z.y == 5.)) c = INK * .6 * lit;
        if (lit > .3) {
            if (number(f - vec2(104., 0.), m, 2.) > .5) c = INK * lit;
            float L = abs(float(m)) * 2.2; if (f.x > 112. && f.x < 113. + L && f.y >= 0. && f.y < 10.) c = (m < 0 ? ICE : YEL) * lit * (.70 + .30 * step(1., mod(f.x - 112., 3.)));
        }
    }
    if (abs(d.y - 150.) < .6 && d.x > -4. && d.x < 178.) c = RED;
    { int s = C(e, rr, qc, terms); vec2 u = d - vec2(108., 162.); if (number(u, s, 7.) > .5) c = (terms >= N ? INK : RED) * fade; else c += (s < 0 ? ICE : YEL) * .05 * exp(-length((u - vec2(-30., 16.)) * vec2(.6, 1.)) * .035); }
    if (d.y > 208. && d.y < 212. && d.x > -4. && d.x < 178.) c = mix(vec3(.13, .07, .12), RED, step(d.x + 4., 182. * (k + ph * (1. - full)) / (N * N)));      // how much of C there is

    vec2 rn = vec2(q.x + q.y * .10, q.y); float col = floor(rn.x / 5.), v = h2(vec2(col, 1.));
    if (v > .55 && fract(rn.x / 5.) < .2 && fract(rn.y / 360. * 1.3 - t * (.7 + v * .4) + v * 9.) < .03) c += .06;
    c *= .90 + .10 * step(1., mod(q.y, 3.));
    vec2 w = q / size - .5; c *= 1. - dot(w, w) * .55;
    color = vec4(c, 1);
}
