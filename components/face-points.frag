#version 440
// Build with qsb --qt6 -o face-points.frag.qsb face-points.frag
// A picture as points (IdentScan.qml): each as big as its place is bright, between the darkest and the brightest there is.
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

float light(vec2 cell) {
    float sum = 0.0;
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            vec4 p = texture(source, (cell + (vec2(i, j) + 0.5) / 3.0) / cells);
            sum += dot(p.rgb, vec3(0.299, 0.587, 0.114));
        }
    return sum / 9.0;
}

void main() {
    float low = 1.0, high = 0.0;                            // a dark photograph and a pale one both use every size of point
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++) {
            float v = light(floor((vec2(i, j) + 0.5) / 8.0 * cells));
            low = min(low, v); high = max(high, v);
        }
    vec2 at = qt_TexCoord0 * cells;
    vec2 cell = floor(at);
    float v = clamp((light(cell) - low) / max(high - low, 0.08), 0.0, 1.0);
    float radius = 0.46 * pow(v, 0.7);                      // the brightest still stand apart: a pale wall stays points
    float soft = max(fwidth(at.x), 0.001);
    float dot_ = v < 0.04 ? 0.0 : 1.0 - smoothstep(radius - soft, radius + soft * 0.5, length(fract(at) - 0.5));
    vec4 c = beam < 0.0 || cell.y < beam ? ink : faint;
    fragColor = c * dot_ * qt_Opacity;
}
