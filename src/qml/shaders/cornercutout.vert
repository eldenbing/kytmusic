#version 440

layout(location = 0) in vec4 a_vertex;
layout(location = 1) in vec2 a_uv;

layout(location = 0) out vec2 v_uv;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float radius;
} ubuf;

out gl_PerVertex { vec4 gl_Position; };

void main()
{
    v_uv = a_uv;
    gl_Position = ubuf.qt_Matrix * a_vertex;
}
