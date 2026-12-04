#version 330 core

in vec3 tex_dir;

uniform samplerCube SkyboxCubeMap;

out vec4 color;

void main()
{
    vec3 sky_linear = texture(SkyboxCubeMap, normalize(tex_dir)).rgb;
    color = vec4(pow(min(sky_linear, vec3(1.0)), vec3(1.0 / 2.2)), 1.0);
}
