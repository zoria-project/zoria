#version 440
// Build with qsb --qt6 -o portrait-scan.frag.qsb portrait-scan.frag
// A picture as the scan shows it (IdentScan.qml): the photograph itself in the preset's ink, from its darkest place to its
// brightest, with every third row a little fainter. `flip` is 1 where the ink is dark on a light ground: there the dark
// places take it, so a face is never a negative. `beam` is the scan line in rows: what it has not reached yet is dim; below
// zero there is no beam and all of it is lit.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 ink;
    vec4 faint;
    float cells;
    float beam;
    float flip;
};
layout(binding = 1) uniform sampler2D source;

float light(vec2 at) { return dot(texture(source, at).rgb, vec3(0.299, 0.587, 0.114)); }
float around(vec2 at, float reach) {                        // the light of a place, not of a point
    float sum = 0.0;
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) sum += light(clamp(at + vec2(i, j) * reach, 0.0, 1.0));
    return sum / 9.0;
}
void main() {
    float low = 1.0, high = 0.0;                            // a dark photograph and a pale one both use every shade
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++) {
            float v = around((vec2(i, j) + 0.5) / 8.0, 0.02);
            low = min(low, v); high = max(high, v);
        }
    vec2 cell = floor(qt_TexCoord0 * cells), at = qt_TexCoord0;      // the rows are cells, the photograph is not
    float v = clamp((light(at) - low) / max(high - low, 0.08), 0.0, 1.0);
    v = mix(v, 1.0 - v, flip) * 0.92 * texture(source, at).a;
    if (mod(cell.y, 3.0) > 1.5) v *= 0.72;
    vec4 c = beam < 0.0 || cell.y < beam ? ink : faint;
    fragColor = c * v * qt_Opacity;
}
