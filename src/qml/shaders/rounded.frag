#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 size;      // item size in pixels
    float radius;   // corner radius in pixels
    vec4 uvRect;    // x, y, w, h sub-rectangle of the texture (cover crop + zoom)
};

layout(binding = 1) uniform sampler2D src;

void main()
{
    vec2 p = qt_TexCoord0 * size - size * 0.5;
    vec2 q = abs(p) - (size * 0.5 - vec2(radius));
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
    float a = 1.0 - smoothstep(-0.75, 0.25, d);
    vec2 uv = uvRect.xy + qt_TexCoord0 * uvRect.zw;
    vec4 c = texture(src, uv);
    fragColor = c * a * qt_Opacity;
}
