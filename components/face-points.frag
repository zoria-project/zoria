#version 440
// Build with qsb --qt6 -o face-points.frag.qsb face-points.frag
// A picture as points (IdentScan.qml): each lit or not, never between, and set closer where the picture is brighter (ordered
// dither), so nothing is smeared. Edges are drawn a little stronger than they are; the brightest place keeps its gaps.
// `beam` is the scan line in rows: what it has not reached yet is dim; below zero there is no beam and all of it is lit.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 ink;
    vec4 faint;
    float cells;
    float beam;
};
layout(binding = 1) uniform sampler2D source;

float light(vec2 at) { return dot(texture(source, at).rgb, vec3(0.299, 0.587, 0.114)); }
float around(vec2 at, float reach) {                        // the light of a place, not of a point
    float sum = 0.0;
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) sum += light(clamp(at + vec2(i, j) * reach, 0.0, 1.0));
    return sum / 9.0;
}
float threshold(vec2 cell) {                                // Bayer's 4 x 4, 0..1
    ivec2 c = ivec2(mod(cell, 4.0));
    int x = c.x ^ c.y, y = c.y;
    return (float(((x & 1) << 3) | ((y & 1) << 2) | (x & 2) | ((y & 2) >> 1)) + 0.5) / 16.0;
}

void main() {
    float low = 1.0, high = 0.0;                            // a dark photograph and a pale one both use every density
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++) {
            float v = around((vec2(i, j) + 0.5) / 8.0, 0.02);
            low = min(low, v); high = max(high, v);
        }
    vec2 cell = floor(qt_TexCoord0 * cells), at = (cell + 0.5) / cells;
    float here = light(at);
    here += 0.8 * (here - around(at, 0.03));
    float v = clamp((here - low) / max(high - low, 0.08), 0.0, 1.0) * 0.86;
    vec4 c = beam < 0.0 || cell.y < beam ? ink : faint;
    fragColor = v > threshold(cell) ? c * qt_Opacity : vec4(0.0);
}
