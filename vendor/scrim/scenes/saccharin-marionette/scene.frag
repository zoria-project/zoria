// The marionette: a stitched hare on four strings, and the things that hang beside her. The parts are drawn (the .svg
// files), the shader only moves them: a slow swing, a blink, hearts that beat, stars that come and go.
const vec3 MAG = vec3(.847, .016, .494), INK = vec3(.027, .059, .180), PALE = vec3(.969, .878, 1.), VIO = vec3(.353, .047, 1.);
const float TAU = 6.2831853;
vec3 c;

void over(vec4 l) { c = l.rgb + c * (1. - l.a); }
vec2 turn(vec2 q, vec2 o, float deg) { float a = radians(-deg); q -= o; return vec2(q.x * cos(a) - q.y * sin(a), q.x * sin(a) + q.y * cos(a)) + o; }
float wave(float seconds, float phase) { return sin(TAU * (t / seconds + phase)); }
float edge() { return size.y / screen.y; }                                         // one screen pixel, in the scene's own
void thread(vec2 q, float x, float y) { if (q.y < y) c = mix(c, INK, 1. - smoothstep(2. - edge(), 2. + edge(), abs(q.x - x))); }
void heart(vec2 q, vec2 o, float s, float deg, float beat) {
    q = turn(q, o, deg) - o; q /= s * 1.18 * (1. + .10 * beat);
    vec2 h = vec2(abs(q.x) / 47., -q.y / 47. + .08); h.y += .08;
    float d = h.x + h.y > 1. ? length(h - vec2(.25, .75)) - .3535 : min(length(h - vec2(0., 1.)), length(h - .5 * max(h.x + h.y, 0.))) * sign(h.x - h.y);
    float e = edge() / (47. * s);
    c = mix(c, mix(VIO, MAG, clamp((q.y + 46.) / 80., 0., 1.)), 1. - smoothstep(-e, e, d));
}
void star(vec2 q, vec2 o, float s, float phase) {
    s *= max(.12, .62 + .55 * wave(4.6, phase)); vec2 d = abs(q - o) / (2.6 * s);
    float e = edge() / (2.6 * s), k = pow(d.x, .5) + pow(d.y, .5);
    c = mix(c, PALE, 1. - smoothstep(1. - e * 2., 1. + e, k));
}

void main() {
    // the ground, and its dots that fade in downwards
    vec2 g = mod(vec2(p.x + p.y, p.y - p.x) * .7071, 22.) - 11.;
    c = mix(MAG, vec3(.753, 0., .435), (1. - smoothstep(4.2 - edge(), 4.2 + edge(), length(g))) * smoothstep(480., 1000., p.y));
    float b = pow(max(0., wave(1.9, 0.)), 6.) + .55 * pow(max(0., wave(1.9, -.17)), 8.);
    heart(p, vec2(1395., 330.), 2.1, 0., b); heart(p, vec2(1500., 470.), 1.2, 0., b); heart(p, vec2(585., 300.), 1.5, -14., b);
    over(at(layer7, rect7, p + vec2(0., 5. * wave(9., .3))));

    // what hangs beside her, each from its own nail over the edge of the screen
    vec2 q = turn(p, vec2(200., -260.), 1.7 * wave(8.3, .5)); thread(q, 200., 330.); over(at(layer5, rect5, q));
    q = turn(p, vec2(330., -260.), 1.5 * wave(9.7, .3)); thread(q, 330., 552.); over(at(layer2, rect2, q));
    q = turn(p, vec2(1560., -260.), 1.1 * wave(10.9, .1)); thread(q, 1560., 822.); over(at(layer4, rect4, q));
    q = turn(p, vec2(1716., -260.), 1.3 * wave(9.1, .7)); thread(q, 1716., 332.); over(at(layer3, rect3, q));
    over(at(layer6, rect6, p + vec2(0., 7. * wave(7.3, .2))));

    // she herself
    q = turn(p, vec2(985., -600.), .75 * wave(8., 0.)) + vec2(0., 6. * wave(4., .25) + 4.);
    thread(q, 712., 690.); thread(q, 1258., 690.); thread(q, 905., 300.); thread(q, 1105., 300.);
    over(at(layer0, rect0, q));
    float m = mod(t, 7.1);
    if (m > 6.72 && m < 6.90 || m > 5.1 && m < 5.24) over(at(layer1, rect1, q));

    star(p, vec2(470., 470.), 9., 0.); star(p, vec2(1480., 150.), 9., .3); star(p, vec2(1300., 880.), 8., .55);
    star(p, vec2(600., 820.), 7., .8); star(p, vec2(1730., 980.), 10., .15); star(p, vec2(90., 620.), 8., .65);
    color = vec4(c, 1);
}
