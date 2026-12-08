#version 330 core

uniform float ball_dither_amount;

float Bayer4x4Threshold(ivec2 pixel)
{
    ivec2 cell = pixel % 4;
    vec4 row;
    if (cell.y == 0)
        row = vec4(0.0, 8.0, 2.0, 10.0);
    else if (cell.y == 1)
        row = vec4(12.0, 4.0, 14.0, 6.0);
    else if (cell.y == 2)
        row = vec4(3.0, 11.0, 1.0, 9.0);
    else
        row = vec4(15.0, 7.0, 13.0, 5.0);

    return (row[cell.x] + 0.5) / 16.0;
}

void main()
{
    if (Bayer4x4Threshold(ivec2(gl_FragCoord.xy)) < ball_dither_amount)
        discard;

    // A profundidade do fragmento no espaço da luz é gravada automaticamente no depth buffer do FBO
}
