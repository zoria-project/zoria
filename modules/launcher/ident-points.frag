#version 440
// Build with qsb --qt6 -o ident-points.frag.qsb ident-points.frag
// GHOST's identification card (IdentCard.qml): the sign as a grid of points, its outline bright and its inside sparse and
// dim, as the head on the lock screen (components/GhostScan.qml). `beam` is the scan line in grid rows: what it has not
// reached yet is dim; below zero there is no beam and the sign stands still.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 ink;
    vec4 faint;
    float cells;
    float beam;
    float dotSize;      // a point's side, as a share of its cell
};
layout(binding = 1) uniform sampler2D source;

float cover(vec2 cell) {
    if (cell.x < 0.0 || cell.y < 0.0 || cell.x >= cells || cell.y >= cells) return 0.0;
    float sum = 0.0;
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            vec4 p = texture(source, (cell + (vec2(i, j) + 0.5) / 3.0) / cells);
            sum += dot(p.rgb, vec3(0.299, 0.587, 0.114));       // premultiplied: nothing there counts as dark
        }
    return sum / 9.0;
}

void main() {
    vec2 at = qt_TexCoord0 * cells;
    vec2 cell = floor(at);
    vec2 off = abs(fract(at) - 0.5);
    float here = cover(cell);
    if (max(off.x, off.y) > dotSize * 0.5 || here < 0.4) { fragColor = vec4(0.0); return; }
    float around = min(min(cover(cell + vec2(1, 0)), cover(cell - vec2(1, 0))), min(cover(cell + vec2(0, 1)), cover(cell - vec2(0, 1))));
    bool edge = around < 0.4;
    if (!edge && mod(cell.x + cell.y, 2.0) > 0.5) { fragColor = vec4(0.0); return; }
    bool lit = beam < 0.0 ? edge : abs(cell.y - beam) < 1.2 || (edge && cell.y < beam);
    fragColor = (lit ? ink : faint) * qt_Opacity;
}
