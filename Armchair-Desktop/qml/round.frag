#version 440
// A picture cut to a rounded rectangle, filling it like Image.PreserveAspectCrop. After a change, from this folder:
//   qsb --glsl "100 es,120,150" --hlsl 50 --msl 12 -o round.frag.qsb round.frag
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float radius;
    float below;  // how far the shape goes on below the item: the bottom corners are then square
    float dpr;
    vec2 size;
    vec2 part;    // the part of the picture that is shown, 0 to 1 each way
};
layout(binding = 1) uniform sampler2D source;

void main() {
    vec2 half_size = 0.5 * vec2(size.x, size.y + below);
    vec2 q = abs(qt_TexCoord0 * size - half_size) - half_size + radius;
    float outside = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
    float cover = clamp(0.5 - outside * dpr, 0.0, 1.0);
    fragColor = texture(source, 0.5 + (qt_TexCoord0 - 0.5) * part) * cover * qt_Opacity;
}
