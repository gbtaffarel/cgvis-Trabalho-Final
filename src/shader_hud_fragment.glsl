#version 330 core

in vec2 v_uv;

uniform sampler2D HudAtlas;
uniform int   u_UseTexture;
uniform vec4  u_ColorTint;
uniform float u_Desaturate;

out vec4 color;

void main()
{
    vec4 tex = (u_UseTexture != 0) ? texture(HudAtlas, v_uv) : vec4(1.0);

    // Decomposição luminância vs. crominância (Aula 17, p. 43) para slots não coletados
    float lum = dot(tex.rgb, vec3(0.2126, 0.7152, 0.0722));
    vec3 rgb = mix(tex.rgb, vec3(lum * 0.56), clamp(u_Desaturate, 0.0, 1.0));

    color = vec4(rgb * u_ColorTint.rgb, tex.a * u_ColorTint.a);
}
