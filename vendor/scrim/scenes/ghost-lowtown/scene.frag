// Low town: a city after the last good year, in the rain. Black and white with haze; red only where something is lit red.
float h1(float n) { return fract(sin(n * 127.1) * 43758.5453); }
float h2(vec2 v) { return fract(sin(dot(v, vec2(127.1, 311.7))) * 43758.5453); }
float n2(vec2 v) { vec2 i = floor(v), f = fract(v); f = f * f * (3. - 2. * f); return mix(mix(h2(i), h2(i + vec2(1, 0)), f.x), mix(h2(i + vec2(0, 1)), h2(i + 1.), f.x), f.y); }
float fog(vec2 v) { return n2(v) * .55 + n2(v * 2.1 + 7.) * .3 + n2(v * 4.3 + 3.) * .15; }
float box(vec2 q, vec2 a, vec2 b) { return step(a.x, q.x) * step(q.x, b.x) * step(a.y, q.y) * step(q.y, b.y); }

const vec3 WARM = vec3(1., .83, .72), RED = vec3(1., .20, .17);
vec3 c;                                                   // the picture so far

// a far colossus: terraces stepping in towards the top, fins down its face, a few hundred thin windows
void colossus(vec2 q, float cx, float top, float base, float wTop, float wBase, float steps, float haze, float seed) {
    float k = clamp((q.y - top) / (base - top), 0., 1.), s = floor(k * steps) / steps;
    float w = mix(wTop, wBase, s * s * .55 + s * .45), d = q.x - cx;
    if (q.y < top || abs(d) > w) return;
    float edge = step(w - 1.5, abs(d)) * .4, lip = step(fract(k * steps), .07);
    float fin = step(.72, fract((d + 400.) / 9.));
    vec3 body = vec3(.055 + .02 * fin + .035 * lip + .02 * step(d, -w * .35)) + edge * .05;
    vec2 g = vec2(floor((q.x + seed) / 3.), floor(q.y / 4.));
    float lit = step(.80 + .10 * h1(g.y + seed), h2(g + seed)) * step(.5, fract(q.y / 4.)) * step(.34, fract((q.x + seed) / 3.));
    body += lit * (.24 + .42 * h2(g + 9.)) * WARM;
    c = mix(body, c, haze);
}

// a tower of the middle distance
void tower(vec2 q, float x0, float x1, float top, float seed, float light, float haze) {
    if (q.x < x0 || q.x > x1 || q.y < top) return;
    float u = q.x - x0, w = x1 - x0;
    vec3 b = vec3(.075) + .03 * step(u, 1.) + .05 * step(q.y, top + 1.) - .02 * step(w * .62, u);
    vec2 cell = vec2(4., 6.), g = floor(vec2(u, q.y - top) / cell), f = mod(vec2(u, q.y - top), cell);
    float r = h2(g + seed), slow = floor(t * .13 + r * 20.);
    float on = step(1. - light, h1(r * 91. + slow * step(.93, r))) * step(1., f.x) * step(f.x, 2.5) * step(2., f.y) * step(f.y, 4.5);
    float shaft = step(abs(u - w * .62), 1.2);
    b += on * (1. - shaft) * (.22 + .55 * h2(g + 3.)) * mix(vec3(1), WARM, h2(g + 5.));
    c = mix(b, c, haze);
}

// one stroke sign, cell of 3 x 5: made-up letters
float glyph(vec2 f, float s) {
    if (f.x < 0. || f.y < 0. || f.x >= 5. || f.y >= 5.) return 0.;
    float a = step(.42, h2(vec2(floor(f.x / 2.) + s * 3., floor(f.y) + s))), v = step(.5, h2(vec2(floor(f.x), s * 7.)));
    return mod(floor(f.y), 2.) < .5 ? a : v * step(.5, mod(floor(f.x) + 1., 2.));
}
void neon(vec2 q, vec2 at, float n, float seed, vec3 ink, float power) {
    vec2 d = q - at; float hgt = n * 8. + 3.;
    vec2 o = max(vec2(-d.x, -d.y), d - vec2(11., hgt)); float out_ = max(max(o.x, o.y), 0.);
    c += ink * power * .20 * exp(-out_ * .22);
    if (out_ > 0.) return;
    float rim = step(d.x, .99) + step(10., d.x) + step(d.y, .99) + step(hgt - 1., d.y);
    c = vec3(.03) + ink * power * min(1., rim + glyph(vec2(d.x - 3., mod(d.y - 3., 8.)), floor((d.y - 3.) / 8.) + seed));
}

// a flying car seen from the side: the small far one is a spark, the near one has a cabin and lamps
void car(vec2 q, float speed, float y, float phase, float s, float len) {
    float dir = sign(speed), span = 640. + len * 4., x = fract(t * abs(speed) / span + phase) * span - len * 2.;
    if (dir < 0.) x = 640. - x;
    float bob = floor(sin(t * .9 + phase * 40.) * s * .6);
    vec2 d = vec2((q.x - floor(x)) * dir, q.y - y - bob);
    float ahead = d.x - 15. * s;                          // the beam, in the haze
    if (ahead > 0. && ahead < 70. * s) c += vec3(1., .97, .92) * .30 * (1. - ahead / (70. * s)) * smoothstep(1., .0, abs(d.y - 1. * s) / (1. * s + ahead * .16));
    c += RED * .35 * exp(-length(d - vec2(-15. * s, 0)) / (3. * s));
    float hull = box(d, vec2(-15., -1.) * s, vec2(15., 3.) * s) * step(abs(d.x) + max(0., d.y - 1. * s) * 1.6, 15.5 * s);
    float cabin = step(-5. * s, d.y) * step(d.y, -1. * s) * step(abs(d.x + 1. * s), (9. + (d.y / s + 1.) * 1.1) * s);
    if (hull + cabin > .5) {
        c = vec3(.10) + .16 * step(d.y, -4. * s) + .12 * step(d.y, -.2 * s) * hull;
        c = mix(c, vec3(.42, .44, .46), cabin * step(-4. * s, d.y) * step(.8, mod(abs(d.x / s + 1.), 6.)));
    }
    if (box(d, vec2(-15.5, -.5) * s, vec2(-13.5, 1.5) * s) > .5) c = RED;
    if (box(d, vec2(13.5, .0) * s, vec2(15.5, 1.5) * s) > .5) c = vec3(1);
    if (s > .9 && box(d, vec2(-10., 3.) * s, vec2(-6., 4.) * s) + box(d, vec2(6., 3.) * s, vec2(10., 4.) * s) > .5) c = vec3(.75);
}
void spark(vec2 q, float speed, float y, float phase) {
    float x = fract(t * abs(speed) / 700. + phase) * 700. - 30.; if (speed < 0.) x = 640. - x;
    vec2 d = vec2((q.x - floor(x)) * sign(speed), floor(q.y - y));
    if (d.y == 0. && abs(d.x) < 4.) c = d.x > 2. ? vec3(1) : d.x < -2. ? RED * .9 : vec3(.33);
}

// the great screen: a girl with headphones, who looks at the street, blinks and nods to something only she hears
void girl(vec2 q, vec2 a, vec2 b) {
    if (box(q, a - 3., b + 3.) < .5) { vec2 o = max(a - 3. - q, q - b - 3.); c += vec3(.95, .97, 1.) * .15 * exp(-max(max(o.x, o.y), 0.) * .05); return; }
    if (box(q, a, b) < .5) { c = vec3(.05) + .10 * step(mod(q.x + q.y, 8.), 1.); return; }
    float beat = mod(t, 6.3), nod = floor(1.5 * (.5 + .5 * sin(t * 5.2)) * step(3., mod(t, 17.)));
    float tear = step(.985, h1(floor(t * 6.) + floor(q.y / 5.) * .13)) * 5.;                                  // the picture slips now and then
    vec2 f = vec2(q.x + tear, max(a.y, q.y - nod));
    vec3 v = at(layer0, rect0, f).rgb;
    if (beat > 5.9 || (beat > 5.5 && beat < 5.7)) { vec4 l = at(layer1, rect1, f); v = mix(v, l.rgb / max(l.a, .01), l.a); }
    v *= .80 + .20 * step(1., mod(q.y, 3.));
    v *= .94 + .06 * step(.5, h1(floor(t * 6.)));
    float roll = fract(t * .09) * 1.4 - .2; v += .10 * smoothstep(.05, .0, abs((q.y - a.y) / (b.y - a.y) - roll));
    c = v * .86;
    if (q.y > b.y - 10.) { float run = q.x - a.x + floor(t * 9.); c = mix(vec3(.04), RED, glyph(vec2(mod(run, 7.), q.y - b.y + 8.), floor(run / 7.))); }      // words that run by
}

void city(vec2 q) {
    float mist = fog(vec2(q.x * .008 - t * .02, q.y * .02 + t * .004));
    float glow = exp(-abs(q.y - 232.) * .012);
    c = vec3(.022) + glow * (.19 + .17 * mist) * vec3(1.05, .93, .87);
    c += .05 * smoothstep(120., 0., q.y) * mist;                          // the lid of cloud, lit from under
    // searchlights over the far side
    for (int i = 0; i < 3; ++i) {
        float a = -1.57 + .42 * sin(t * (.10 + float(i) * .037) + float(i) * 2.1), x = 250. + float(i) * 90.;
        vec2 d = q - vec2(x, 236.); float along = dot(d, vec2(cos(a), sin(a))), off = abs(dot(d, vec2(-sin(a), cos(a))));
        if (along > 0.) c += vec3(.9, .94, 1.) * .10 * exp(-along * .006) * smoothstep(1.5 + along * .055, 0., off) * (.6 + .6 * mist);
    }
    colossus(q, 236., 88., 262., 20., 104., 9., .34, 3.);
    colossus(q, 402., 58., 262., 13., 92., 12., .20, 11.);
    // the refinery: chimneys and what they burn off
    for (int i = 0; i < 4; ++i) {
        float x = 288. + float(i) * 17. + 7. * h1(float(i)), top = 168. - 20. * h1(float(i) + 5.);
        if (abs(q.x - x) < 1.6 + (q.y - top) * .012 && q.y > top) c = mix(vec3(.05), c, .25);
        float beat = fract(t * .09 + h1(float(i) + 2.)), burst = smoothstep(0., .03, beat) * smoothstep(.30, .10, beat);
        vec2 d = q - vec2(x + 1.5 * sin(t * 7. + q.y * .2), top - 1.);
        float hgt = 24. * burst * (.75 + .35 * n2(vec2(t * 8., float(i)))), k = -d.y / max(hgt, .01);
        if (burst > .02 && k > 0. && k < 1. && abs(d.x) < 4.5 * (1. - k) * (.35 + k * 1.6)) c = mix(vec3(1., .96, .86), RED * 1.1 + vec3(0, .18, .05), smoothstep(.25, .9, k));
        c += burst * vec3(1., .42, .26) * .30 * exp(-length((q - vec2(x, top - 12.)) * vec2(1., .8)) * .036);
    }
    c = mix(c, vec3(.21, .185, .172), smoothstep(176., 266., q.y) * .72 * (.5 + mist));     // the smog they stand in
    for (int i = 0; i < 7; ++i) spark(q, (h1(float(i)) > .5 ? 1. : -1.) * (14. + 16. * h1(float(i) + 3.)), 118. + 11. * float(i), h1(float(i) + 8.));

    tower(q, 150., 196., 126., 31., .20, .22);
    tower(q, 446., 486., 122., 17., .24, .20);
    tower(q, 318., 352., 176., 5., .20, .25);
    car(q, 26., 150., .10, .42, 15.);
    car(q, -31., 176., .55, .5, 15.);
    c = mix(c, vec3(.13, .117, .11), smoothstep(215., 270., q.y) * .5 * mist);
    tower(q, 88., 156., 92., 71., .30, .05);
    tower(q, 478., 570., 52., 43., .26, .05);
    car(q, 40., 128., .30, .72, 15.);
    girl(q, vec2(482., 58.), vec2(566., 164.));
    neon(q, vec2(100., 118.), 9., 4., RED, step(.06, h1(floor(t * 9.) * step(.80, h1(floor(t * .7))) + 1.)) * .95);
    neon(q, vec2(136., 150.), 6., 21., vec3(.95), 1.);
    neon(q, vec2(520., 178.), 6., 33., vec3(.95), .4 + .6 * step(.12, h1(floor(t * 5.))) );

    // the near walls of the street, black, with a ledge, pipes and one wet red light
    float left = 66. - 10. * step(q.y, 70.) + 8. * step(210., q.y), right = 590. + 14. * step(q.y, 44.) - 9. * step(236., q.y);
    if (q.x < left || q.x > right) {
        float u = q.x < left ? left - q.x : q.x - right;
        c = vec3(.026) + .055 * step(u, 1.) + .014 * step(.86, fract(q.y / 34.)) + .012 * step(fract(u / 13.), .12);
        vec2 g = floor(vec2(u, q.y) / vec2(11., 17.)); float on = step(.80, h2(g + (q.x < left ? 2. : 8.)));
        vec2 f = mod(vec2(u, q.y), vec2(11., 17.));
        if (on > .5 && box(f, vec2(3., 4.), vec2(8., 12.)) > .5) c = (.20 + .28 * h2(g)) * WARM * (.55 + .45 * step(1., mod(f.y, 2.)));
    }
    neon(q, vec2(46., 176.), 5., 51., RED, .9);
    neon(q, vec2(596., 150.), 8., 63., vec3(.9), .85);
    // cables across the street
    for (int i = 0; i < 4; ++i) { float a = 64. + float(i) * 23., s = 34. + 9. * float(i), y = a + s * (1. - pow((q.x - 320.) / 320., 2.)) * .5 + 6. * float(i) * (q.x / 640. - .5); if (abs(q.y - y) < .55 && !(q.x > 478. && q.x < 570. && q.y > 54.)) c *= .22; }
    car(q, -64., 206., .8, 1.25, 15.);
}

void main() {
    vec2 q = floor(p);
    const float ROAD = 268.;
    if (q.y < ROAD) city(q);
    else {
        // the street under water: the city again, torn by ripples, and rings where the drops land
        float k = (q.y - ROAD) / (360. - ROAD);
        vec2 m = vec2(q.x + floor((n2(vec2(q.x * .012, floor(q.y / 2.) * .55 - t * 1.1)) - .5) * (5. + 20. * k)), ROAD - (q.y - ROAD) * 1.9 - 2.);
        vec3 sum = vec3(0);                                 // smeared downwards, as wet asphalt does
        for (int i = 0; i < 3; ++i) { city(floor(m - vec2(0., float(i) * (3. + 9. * k)))); sum += c; }
        c = sum / 3. * 1.25;
        c = c * (.80 - .42 * k) * (.72 + .28 * step(1., mod(q.y + floor(t * 2.), 3.))) + .012;
        for (int i = 0; i < 10; ++i) {
            float ph = h1(float(i) * 3.) + t * .9, id = floor(ph), a = fract(ph);
            vec2 o = vec2(h2(vec2(id, float(i))) * 640., ROAD + 8. + h2(vec2(float(i), id)) * 82.), d = (q - o) * vec2(1., 2.6);
            c += .22 * (1. - a) * step(abs(length(d) - a * 13.), .8);
        }
    }
    // rain: three depths
    for (int i = 0; i < 3; ++i) {
        float s = 1. + float(i) * .7; vec2 r = vec2(q.x + q.y * .12, q.y);
        float col = floor(r.x / (3. / s + 2.)), v = h1(col + float(i) * 57.);
        float y = fract(r.y / 360. * (1.6 / s) - t * (.75 + .5 * v) * s * .55 + v * 13.);
        if (v > .45 && y < .030 * s && fract(r.x / (3. / s + 2.)) < .34) c += .055 + .035 * float(i);
    }
    vec2 e = q / size - .5; c *= 1. - dot(e, e) * .85;
    // few shades, laid out in a fine weave, as a small screen would
    float b = fract(dot(floor(mod(q, 4.)), vec2(.7548776, .5698403)));
    c = pow(max(c, 0.), vec3(.88));
    c = floor(c * 26. + b) / 26.;
    color = vec4(c, 1);
}
