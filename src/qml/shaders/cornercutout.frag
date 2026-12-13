#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float radius;
} ubuf;

void main()
{
    float d = length(v_uv) - ubuf.radius;
    float eraseAlpha = smoothstep(-0.5, 0.5, d) * ubuf.qt_Opacity;
    fragColor = vec4(0.0, 0.0, 0.0, eraseAlpha);
}
