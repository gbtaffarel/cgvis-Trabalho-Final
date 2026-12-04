#version 330 core

layout (location = 0) in vec4 a_pos;
layout (location = 1) in vec2 a_uv;

uniform mat4 projection;
uniform mat4 model;
uniform vec4 uv_rect; // (u0, v0, u_size, v_size)

out vec2 v_uv;

void main()
{
    // Projeção paralela ortográfica (somente matriz M, sem P — Aula 09)
    gl_Position = projection * model * a_pos;
    v_uv = uv_rect.xy + a_uv * uv_rect.zw;
}
