#version 330 core

// Atributos de fragmentos recebidos como entrada ("in") pelo Fragment Shader.
in vec4 position_world;
in vec4 normal;

// Posição do vértice atual no sistema de coordenadas local do modelo.
in vec4 position_model;
in vec4 position_light_space;

// Coordenadas de textura obtidas do arquivo OBJ (se existirem!)
in vec2 texcoords;

// Matrizes computadas no código C++ e enviadas para a GPU
uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

// Identificador que define qual objeto está sendo desenhado no momento
#define SPHERE        0
#define BUNNY         1
#define PLANE         2
#define COIN          3
#define KEY           4
#define BANANA        5
#define BLOCK         6
#define SPIKES        7
#define EXIT_LOCKED   8
#define EXIT_UNLOCKED 9
uniform int object_id;

// Parâmetros da axis-aligned bounding box (AABB) do modelo
uniform vec4 bbox_min;
uniform vec4 bbox_max;

// Variáveis para acesso das imagens de textura
uniform sampler2D TextureImage0;
uniform sampler2D TextureImage1;
uniform sampler2D TextureImage2;
uniform sampler2D TextureImage3;
uniform sampler2D TextureImage5;
uniform sampler2D TextureImage6;
uniform sampler2D TextureImage7;
uniform sampler2D TextureImage8;
uniform sampler2D TextureImage9;
uniform sampler2D TextureImage10;
uniform sampler2D TextureImage11;
uniform sampler2D TextureImage12;
uniform sampler2D ShadowMap;

// Fontes de luz pontuais temporárias para brilhos coloridos na coleta (SPEC.md / Aula 17-18)
#define MAX_FLASH_LIGHTS 4
uniform int   num_flash_lights;
uniform vec4  flash_light_pos[MAX_FLASH_LIGHTS];
uniform vec3  flash_light_color[MAX_FLASH_LIGHTS];
uniform float flash_light_intensity[MAX_FLASH_LIGHTS];
uniform vec3  ball_glow_color;
uniform float ball_glow_intensity;
uniform int   block_dither_enabled;
uniform float ball_dither_amount;

// O valor de saída ("out") de um Fragment Shader é a cor final do fragmento.
out vec4 color;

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

// Constantes
#define M_PI   3.14159265358979323846
#define M_PI_2 1.57079632679489661923

// Ajusta a derivada da longitude para o delta periódico mais curto.
vec2 CorrectSphericalUvGradient(vec2 gradient)
{
    if (gradient.x > 0.5)
        gradient.x -= 1.0;
    else if (gradient.x < -0.5)
        gradient.x += 1.0;

    return gradient;
}

// Constrói uma base ortonormal tangente (T, B, N) no espaço do mundo a partir
// das derivadas espaciais de posição e UV, aplicando o normal map codificado em
// [0, 1] -> [-1, 1] conforme Aula 21 (p. 63).
vec4 PerturbNormalFromMap(vec3 geom_n, vec3 world_p, vec2 uv, vec3 map_rgb, float strength)
{
    vec3 n_ts = map_rgb * 2.0 - 1.0;
    n_ts.xy *= strength;
    n_ts = normalize(n_ts);

    vec3 dp1  = dFdx(world_p);
    vec3 dp2  = dFdy(world_p);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);

    float det = duv1.x * duv2.y - duv1.y * duv2.x;
    vec3 T;
    vec3 B;

    if (abs(det) > 1e-6)
    {
        float inv_det = 1.0 / det;
        T = (dp1 * duv2.y - dp2 * duv1.y) * inv_det;
        B = (-dp1 * duv2.x + dp2 * duv1.x) * inv_det;
        // Ortogonalização de Gram-Schmidt em torno de geom_n
        T = T - geom_n * dot(geom_n, T);
        float len_t = length(T);
        if (len_t > 1e-5)
        {
            T /= len_t;
            float handedness = (dot(cross(geom_n, T), B) < 0.0) ? -1.0 : 1.0;
            B = cross(geom_n, T) * handedness;
        }
        else
        {
            vec3 ref = (abs(geom_n.y) < 0.9) ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
            T = normalize(cross(ref, geom_n));
            B = cross(geom_n, T);
        }
    }
    else
    {
        vec3 ref = (abs(geom_n.y) < 0.9) ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        T = normalize(cross(ref, geom_n));
        B = cross(geom_n, T);
    }

    vec3 perturbed = normalize(T * n_ts.x + B * n_ts.y + geom_n * n_ts.z);
    return vec4(perturbed, 0.0);
}

const vec2 POISSON_DISK[16] = vec2[16](
    vec2(-0.94201624, -0.39906216),
    vec2( 0.94558609, -0.76890725),
    vec2(-0.09418410, -0.92938870),
    vec2( 0.34495938,  0.29387760),
    vec2(-0.91588581,  0.45771432),
    vec2(-0.81544232, -0.87912464),
    vec2(-0.38277543,  0.27676845),
    vec2( 0.97484398,  0.75648379),
    vec2( 0.44323325, -0.97511554),
    vec2( 0.53742981, -0.47373420),
    vec2(-0.26496911, -0.41893023),
    vec2( 0.79197514,  0.19090188),
    vec2(-0.24188840,  0.99706507),
    vec2(-0.81409955,  0.91437590),
    vec2( 0.19984126,  0.78641367),
    vec2( 0.14383161, -0.14100790)
);

// Avalia fator de sombra [0, 1] via PCF Poisson rotacionada
float ComputeShadowFactor(vec4 pos_ls, vec4 n_world, vec4 l_dir)
{
    float ndotl = dot(n_world, l_dir);
    if (ndotl <= 0.0)
        return 0.0;

    vec3 proj = pos_ls.xyz / max(pos_ls.w, 1e-6);
    proj = proj * 0.5 + 0.5;

    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0)
        return 0.0;

    float bias = max(0.0045 * (1.0 - ndotl), 0.0012);
    vec2 texel_size = 1.0 / vec2(textureSize(ShadowMap, 0));
    float random_angle = fract(
        sin(dot(position_world.xyz, vec3(12.9898, 78.233, 37.719))) *
        43758.5453) * (2.0 * M_PI);
    float rotation_cos = cos(random_angle);
    float rotation_sin = sin(random_angle);
    mat2 rotation = mat2(
        rotation_cos, rotation_sin,
        -rotation_sin, rotation_cos);

    float shadow = 0.0;
    for (int i = 0; i < 16; ++i)
    {
        vec2 sample_offset = rotation * POISSON_DISK[i] * texel_size * 2.0;
        float pcf_depth = texture(ShadowMap, proj.xy + sample_offset).r;
        shadow += (proj.z - bias > pcf_depth) ? 1.0 : 0.0;
    }
    return shadow / 16.0;
}

void main()
{
    // Posição da câmera via inversa da matriz view (Aula 08)
    vec4 origin = vec4(0.0, 0.0, 0.0, 1.0);
    vec4 camera_position = inverse(view) * origin;

    // Ponto do fragmento no sistema global (World)
    vec4 p = position_world;

    if (object_id == BLOCK && block_dither_enabled != 0 &&
        Bayer4x4Threshold(ivec2(gl_FragCoord.xy)) < 0.70)
    {
        discard;
    }
    if (object_id == SPHERE &&
        Bayer4x4Threshold(ivec2(gl_FragCoord.xy)) < ball_dither_amount)
    {
        discard;
    }

    // Normal geométrica normalizada no sistema global (w = 0.0, Aula 17-18)
    vec4 n = vec4(normalize(normal.xyz), 0.0);

    // Fontes de luz direcionais (principal + preenchimento para faces inferiores/paredes)
    vec4 l  = normalize(vec4(0.65, 1.0, 0.55, 0.0));
    vec4 l2 = normalize(vec4(-0.6, -0.7, -0.5, 0.0));

    vec3 I1 = vec3(1.00, 0.98, 0.94);
    vec3 I2 = vec3(0.32, 0.36, 0.44);
    vec3 Ia = vec3(0.24, 0.25, 0.28);

    // Vetor direção do fragmento até a câmera (w = 0.0)
    vec4 v = vec4(normalize((camera_position - p).xyz), 0.0);

    // Coordenadas de textura U e V
    float U = 0.0;
    float V = 0.0;

    // Parâmetros de material (Blinn-Phong)
    vec3  Kd0        = vec3(0.0);
    vec3  Ks0        = vec3(0.0);
    vec3  emissive   = vec3(0.0);
    float q_blinn    = 32.0;

    if ( object_id == SPHERE )
    {
        // Projeção esférica em coordenadas do modelo (acompanha o rolamento da bola, Aula 20 p. 150)
        vec4 bbox_center = (bbox_min + bbox_max) * 0.5;
        vec4 d = position_model - bbox_center;

        float rho   = max(length(d.xyz), 1e-6);
        float theta = atan(d.x, d.z);
        float phi   = asin(clamp(d.y / rho, -1.0, 1.0));

        U = (theta + M_PI) / (2.0 * M_PI);
        V = (phi + M_PI_2) / M_PI;

        // Corrige os gradientes da longitude no ponto onde U cruza 0/1.
        vec2 sphere_uv = vec2(U, V);
        vec2 sphere_uv_dx = CorrectSphericalUvGradient(dFdx(sphere_uv));
        vec2 sphere_uv_dy = CorrectSphericalUvGradient(dFdy(sphere_uv));
        vec3 base_tex = textureGrad(TextureImage5, sphere_uv, sphere_uv_dx, sphere_uv_dy).rgb;

        Kd0        = base_tex;
        Ks0        = vec3(0.45);
        q_blinn    = 1000.0;

        if (ball_glow_intensity > 0.001)
        {
            float rim = pow(1.0 - max(0.0, dot(n.xyz, v.xyz)), 1.8);
            emissive += ball_glow_color * ball_glow_intensity * (0.28 + 0.95 * rim);
        }
    }
    else if ( object_id == BUNNY )
    {
        float minx = bbox_min.x;
        float maxx = bbox_max.x;
        float miny = bbox_min.y;
        float maxy = bbox_max.y;

        U = (position_model.x - minx) / max(maxx - minx, 1e-6);
        V = (position_model.y - miny) / max(maxy - miny, 1e-6);

        Kd0     = texture(TextureImage0, vec2(U, V)).rgb;
        Ks0     = vec3(0.25, 0.25, 0.25);
        q_blinn = 36.0;
    }
    else if ( object_id == PLANE )
    {
        U = texcoords.x;
        V = texcoords.y;

        Kd0     = texture(TextureImage1, vec2(U, V)).rgb;
        Ks0     = vec3(0.08, 0.08, 0.08);
        q_blinn = 16.0;
    }
    else if ( object_id == COIN )
    {
        U = texcoords.x;
        V = texcoords.y;

        vec3 albedo = texture(TextureImage2, vec2(U, V)).rgb;
        float rough = texture(TextureImage8, vec2(U, V)).r;
        // Metal dourado: difusa contida e especular tingidos pelo metal
        Kd0        = albedo * 0.76;
        Ks0        = mix(vec3(1.0, 0.85, 0.40), albedo * 1.45, 0.6) * (1.25 - 0.55 * rough);
        q_blinn    = mix(96.0, 28.0, rough);
    }
    else if ( object_id == KEY )
    {
        U = texcoords.x;
        V = texcoords.y;

        vec3 albedo = texture(TextureImage3, vec2(U, V)).rgb;
        float rough = texture(TextureImage8, vec2(U, V)).r;
        // Metal dourado polido com brilho alto
        Kd0        = albedo * 0.80;
        Ks0        = mix(vec3(1.0, 0.90, 0.45), albedo * 1.5, 0.6) * (1.30 - 0.45 * rough);
        q_blinn    = mix(112.0, 36.0, rough);
    }
    else if ( object_id == BANANA )
    {
        U = texcoords.x;
        V = texcoords.y;

        Kd0     = texture(TextureImage7, vec2(U, V)).rgb;
        Ks0     = vec3(0.18, 0.18, 0.14);
        q_blinn = 28.0;
    }
    else if ( object_id == BLOCK )
    {
        U = texcoords.x;
        V = texcoords.y;

        vec3 normal_map = texture(TextureImage11, vec2(U, V)).rgb;
        n = PerturbNormalFromMap(n.xyz, p.xyz, vec2(U, V), normal_map, 0.55);

        vec3 stone = texture(TextureImage10, vec2(U, V)).rgb;
        float rough = texture(TextureImage12, vec2(U, V)).r;

        // Moldura sutil inspirada nos blocos entalhados do Kula World
        float edge_dist = min(min(U, 1.0 - U), min(V, 1.0 - V));
        float frame_shade = smoothstep(0.02, 0.09, edge_dist);
        float inner_groove = 1.0 - 0.14 * exp(-pow((edge_dist - 0.14) / 0.018, 2.0));

        Kd0     = stone * mix(0.76, 1.04, frame_shade) * inner_groove;
        Ks0     = vec3(0.12, 0.11, 0.09) * (1.0 - 0.5 * rough);
        q_blinn = mix(28.0, 10.0, rough);
    }
    else if ( object_id == SPIKES )
    {
        U = texcoords.x;
        V = texcoords.y;

        Kd0     = texture(TextureImage9, vec2(U, V)).rgb;
        Ks0     = vec3(0.45, 0.36, 0.36);
        q_blinn = 48.0;
    }
    else if ( object_id == EXIT_LOCKED )
    {
        U = texcoords.x;
        V = texcoords.y;

        vec3 tex_mod = mix(vec3(0.85), texture(TextureImage10, vec2(U, V)).rgb + vec3(0.35), 0.35);
        Kd0      = vec3(0.84, 0.16, 0.12) * tex_mod;
        Ks0      = vec3(0.55, 0.28, 0.22);
        emissive = vec3(0.10, 0.02, 0.01);
        q_blinn  = 48.0;
    }
    else if ( object_id == EXIT_UNLOCKED )
    {
        U = texcoords.x;
        V = texcoords.y;

        vec3 tex_mod = mix(vec3(0.90), texture(TextureImage10, vec2(U, V)).rgb + vec3(0.35), 0.25);
        Kd0      = vec3(0.12, 0.88, 0.38) * tex_mod;
        Ks0      = vec3(0.60, 0.98, 0.65);
        emissive = vec3(0.06, 0.26, 0.12);
        q_blinn  = 96.0;
    }

    // Modelo de iluminação Blinn-Phong (Aula 17-18, págs. 143-150 e 200)
    // Half-vectors unitários h = normalize(v + l)
    vec4 h1 = vec4(normalize((v + l).xyz), 0.0);
    vec4 h2 = vec4(normalize((v + l2).xyz), 0.0);

    float lambert1 = max(0.0, dot(n, l));
    float lambert2 = max(0.0, dot(n, l2));

    float spec1 = pow(max(0.0, dot(n, h1)), q_blinn);
    float spec2 = pow(max(0.0, dot(n, h2)), q_blinn);

    // Fontes pontuais temporárias dos brilhos coloridos de coleta com decaimento quadrático (Aula 17-18)
    vec3 flash_contrib = vec3(0.0);
    for (int i = 0; i < MAX_FLASH_LIGHTS; ++i)
    {
        if (i >= num_flash_lights)
            break;

        vec3 to_light = flash_light_pos[i].xyz - p.xyz;
        float dist = length(to_light);
        vec4 lf = vec4(to_light / max(dist, 1e-4), 0.0);
        vec4 hf = vec4(normalize((v + lf).xyz), 0.0);

        float atten = flash_light_intensity[i] / (1.0 + 0.35 * dist + 0.45 * dist * dist);
        float diff_f = max(0.0, dot(n, lf));
        float spec_f = pow(max(0.0, dot(n, hf)), q_blinn);
        flash_contrib += (Kd0 * diff_f + Ks0 * spec_f) * flash_light_color[i] * atten;
    }

    // Sombras projetadas por bola e itens exclusivamente sobre as plataformas (SPEC.md)
    float shadow = 0.0;
    if (object_id == BLOCK || object_id == PLANE)
    {
        shadow = ComputeShadowFactor(position_light_space, n, l);
    }

    // Termo ambiente somado uma única vez fora do somatório das fontes de luz
    vec3 ambient = Kd0 * Ia;
    vec3 direct1 = (1.0 - 0.68 * shadow) * (Kd0 * I1 * lambert1 + Ks0 * I1 * spec1);
    vec3 direct2 = Kd0 * I2 * lambert2 + Ks0 * I2 * (0.35 * spec2);

    color.rgb = ambient + direct1 + direct2 + flash_contrib + emissive;

    // Tone mapping por clamping (Aula 17-18, p. 25)
    color.rgb = min(color.rgb, vec3(1.0));

    vec3 fog_color = pow(vec3(191.0, 240.0, 255.0) / 255.0, vec3(2.2));
    float fog_distance = length((camera_position - p).xyz);
    float fog_amount = 0.9 * smoothstep(14.0, 50.0, fog_distance);
    color.rgb = mix(color.rgb, fog_color, fog_amount);

    // Alpha default = 1 = 100% opaco
    color.a = 1.0;

    // Correção gamma para monitor sRGB (Aula 01, p. 322)
    color.rgb = pow(color.rgb, vec3(1.0, 1.0, 1.0) / 2.2);
}
