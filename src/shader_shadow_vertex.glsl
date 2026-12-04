#version 330 core

layout (location = 0) in vec4 model_coefficients;

uniform mat4 light_space_matrix;
uniform mat4 model;

void main()
{
    gl_Position = light_space_matrix * model * model_coefficients;
}
