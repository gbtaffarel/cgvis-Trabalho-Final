#version 330 core

layout (location = 0) in vec3 a_position;

uniform mat4 view;
uniform mat4 projection;

out vec3 tex_dir;

void main()
{
    tex_dir = a_position;

    // Remove a translação da câmera para manter o Environment Cube no infinito (Aula 21)
    mat4 view_no_translation = mat4(mat3(view));
    vec4 pos = projection * view_no_translation * vec4(a_position, 1.0);

    // Garante z/w = 1.0 (profundidade máxima no Z-buffer após divisão por w)
    gl_Position = pos.xyww;
}
