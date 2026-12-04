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
uniform sampler2D TextureImage4;
uniform sampler2D TextureImage5;
uniform sampler2D TextureImage6;
uniform sampler2D TextureImage7;
uniform sampler2D TextureImage8;
uniform sampler2D TextureImage9;
uniform sampler2D TextureImage10;
uniform sampler2D TextureImage11;
uniform sampler2D TextureImage12;
uniform samplerCube SkyboxCubeMap;
uniform sampler2D ShadowMap;

// Fontes de luz pontuais temporárias para brilhos coloridos na coleta (SPEC.md / Aula 17-18)
#define MAX_FLASH_LIGHTS 4
uniform int   num_flash_lights;
uniform vec4  flash_light_pos[MAX_FLASH_LIGHTS];
uniform vec3  flash_light_color[MAX_FLASH_LIGHTS];
uniform float flash_light_intensity[MAX_FLASH_LIGHTS];
uniform vec3  ball_glow_color;
uniform float ball_glow_intensity;

// O valor de saída ("out") de um Fragment Shader é a cor final do fragmento.
out vec4 color;

// Constantes
#define M_PI   3.14159265358979323846
#define M_PI_2 1.57079632679489661923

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

// Avalia fator de sombra [0, 1] via Shadow Map com filtragem PCF 3x3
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

    float shadow = 0.0;
    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
        {
            float pcf_depth = texture(ShadowMap, proj.xy + vec2(float(x), float(y)) * texel_size).r;
            shadow += (proj.z - bias > pcf_depth) ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}

void main()
{
    // Posição da câmera via inversa da matriz view (Aula 08)
    vec4 origin = vec4(0.0, 0.0, 0.0, 1.0);
    vec4 camera_position = inverse(view) * origin;

    // Ponto do fragmento no sistema global (World)
    vec4 p = position_world;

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

    // Parâmetros de material (Blinn-Phong + Reflection Mapping do Skybox, Aulas 17-18 e 21)
    vec3  Kd0        = vec3(0.0);
    vec3  Ks0        = vec3(0.0);
    vec3  emissive   = vec3(0.0);
    float q_blinn    = 32.0;
    float env_factor = 0.0;
    vec3  env_tint   = vec3(1.0);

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

        // 6 gomos coloridos clássicos da bola de praia do Kula World
        int sector = int(floor(U * 6.0)) % 6;
        vec3 stripe_color = vec3(0.95, 0.95, 0.96);
        if (sector == 0)      stripe_color = vec3(0.96, 0.78, 0.06); // Amarelo
        else if (sector == 1) stripe_color = vec3(0.96, 0.96, 0.97); // Branco
        else if (sector == 2) stripe_color = vec3(0.88, 0.13, 0.09); // Vermelho
        else if (sector == 3) stripe_color = vec3(0.96, 0.96, 0.97); // Branco
        else if (sector == 4) stripe_color = vec3(0.10, 0.70, 0.20); // Verde
        else                  stripe_color = vec3(0.08, 0.34, 0.88); // Azul

        // Calotas polares brancas com leve linha de costura entre os gomos
        if (V < 0.13 || V > 0.87)
            stripe_color = vec3(0.96, 0.96, 0.97);

        float seam = abs(fract(U * 6.0) - 0.5);
        if (seam > 0.485 && V >= 0.13 && V <= 0.87)
            stripe_color *= 0.86;

        // Aspecto plástico polido (dielétrico: especular branco intenso + leve Fresnel ambiental)
        Kd0        = stripe_color;
        Ks0        = vec3(0.72, 0.72, 0.74);
        q_blinn    = 128.0;
        env_factor = 0.14;
        env_tint   = vec3(1.0, 1.0, 1.0);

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
        // Metal dourado: difusa contida + especular e reflexão ambiental tingidos pelo metal (Aula 21)
        Kd0        = albedo * 0.76;
        Ks0        = mix(vec3(1.0, 0.85, 0.40), albedo * 1.45, 0.6) * (1.25 - 0.55 * rough);
        q_blinn    = mix(96.0, 28.0, rough);
        env_factor = 0.34 * (1.0 - 0.45 * rough);
        env_tint   = mix(vec3(1.0, 0.86, 0.42), albedo, 0.5);
    }
    else if ( object_id == KEY )
    {
        U = texcoords.x;
        V = texcoords.y;

        vec3 albedo = texture(TextureImage3, vec2(U, V)).rgb;
        float rough = texture(TextureImage8, vec2(U, V)).r;
        // Metal dourado polido com brilho alto e reflexão do Skybox
        Kd0        = albedo * 0.80;
        Ks0        = mix(vec3(1.0, 0.90, 0.45), albedo * 1.5, 0.6) * (1.30 - 0.45 * rough);
        q_blinn    = mix(112.0, 36.0, rough);
        env_factor = 0.38 * (1.0 - 0.4 * rough);
        env_tint   = mix(vec3(1.0, 0.90, 0.48), albedo, 0.5);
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

    // Reflection Mapping com o Environment Cube no infinito (Aula 21, págs. 26-36)
    vec3 env_refl = vec3(0.0);
    if (env_factor > 0.0)
    {
        vec3 refl_dir = reflect(-v.xyz, n.xyz);
        vec3 env_sample = texture(SkyboxCubeMap, refl_dir).rgb;
        float fresnel = mix(0.35, 1.0, pow(1.0 - max(0.0, dot(n.xyz, v.xyz)), 3.0));
        env_refl = env_sample * env_tint * env_factor * fresnel;
    }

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

    color.rgb = ambient + direct1 + direct2 + flash_contrib + env_refl + emissive;

    // Tone mapping por clamping (Aula 17-18, p. 25)
    color.rgb = min(color.rgb, vec3(1.0));

    // Alpha default = 1 = 100% opaco
    color.a = 1.0;

    // Correção gamma para monitor sRGB (Aula 01, p. 322)
    color.rgb = pow(color.rgb, vec3(1.0, 1.0, 1.0) / 2.2);
}
