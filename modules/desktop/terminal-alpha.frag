#version 440
// Build with qsb --qt6 -o terminal-alpha.frag.qsb terminal-alpha.frag
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 background;
};
layout(binding = 1) uniform sampler2D source;
void main() {
    vec4 pixel = texture(source, qt_TexCoord0);
    // QMLTermWidget forces the default background opaque. Keep ANSI colours
    // intact and feather just the nearly empty pixels around glyphs.
    float coverage = smoothstep(0.002, 0.075, distance(pixel.rgb, background.rgb));
    fragColor = pixel * (coverage * qt_Opacity);
}
