#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include <glm/gtc/type_ptr.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <stb_image.h>

#include "textrendering.h"
#include "utils.h"

// Funções auxiliares compiladas em main.cpp (mesmo padrão de textrendering.cpp)
GLuint LoadShader_Vertex(const char* filename);
GLuint LoadShader_Fragment(const char* filename);
GLuint CreateGpuProgram(GLuint vertex_shader_id, GLuint fragment_shader_id);

glm::mat4 Matrix_Translate(float tx, float ty, float tz);
glm::mat4 Matrix_Scale(float sx, float sy, float sz);
glm::mat4 Matrix_Rotate_Z(float angle);
glm::mat4 Matrix_Orthographic(float l, float r, float b, float t, float n, float f);

namespace {

const GLuint HUD_TEXTURE_UNIT = 15;
const float  HUD_VIRTUAL_H    = 720.0f;
const float  HUD_QUAD_Z       = -1.0f; // Estritamente dentro de 0 > n (-0.1) > z (-1.0) > f (-10.0)

GLuint g_HudProgramID          = 0;
GLuint g_HudVAO                = 0;
GLuint g_HudAtlasTexID         = 0;
GLuint g_HudAtlasSamplerID     = 0;
GLuint g_HudFontTexID          = 0;
GLuint g_HudFontSamplerID      = 0;
GLint  g_hud_projection_loc    = -1;
GLint  g_hud_model_loc         = -1;
GLint  g_hud_uv_rect_loc       = -1;
GLint  g_hud_use_texture_loc   = -1;
GLint  g_hud_color_tint_loc    = -1;
GLint  g_hud_desaturate_loc    = -1;

// Atlas 4x2 (512x256): row 0 = topo (v in [0.5, 1.0]), row 1 = base (v in [0.0, 0.5])
struct AtlasCell {
    float u0, v0, uw, vh;
};

AtlasCell GetAtlasCell(int col, int row,
                       float sub_v0 = 0.0f, float sub_v1 = 1.0f)
{
    const float cell_w = 0.25f;
    const float cell_h = 0.50f;
    float base_u = col * cell_w;
    float base_v = (1 - row) * cell_h; // Flip vertical do stb_image
    // Pequeno inset de 0.5 texel para evitar vazamento bilinear nas bordas das células
    const float pad_u = 0.5f / 512.0f;
    const float pad_v = 0.5f / 256.0f;

    float u0 = base_u + pad_u;
    float uw = cell_w - 2.0f * pad_u;
    float v0 = base_v + pad_v + sub_v0 * (cell_h - 2.0f * pad_v);
    float vh = (sub_v1 - sub_v0) * (cell_h - 2.0f * pad_v);
    return { u0, v0, uw, vh };
}

void LoadTextureRGBAWithFilter(const char* filename, GLuint& out_tex, GLuint& out_sampler, GLint filter_mode)
{
    printf("Carregando textura HUD \"%s\"... ", filename);
    stbi_set_flip_vertically_on_load(true);
    int w = 0, h = 0, ch = 0;
    unsigned char* data = stbi_load(filename, &w, &h, &ch, 4);
    if (!data)
    {
        fprintf(stderr, "ERROR: Cannot open HUD texture \"%s\".\n", filename);
        std::exit(EXIT_FAILURE);
    }
    printf("OK (%dx%d RGBA).\n", w, h);

    glGenTextures(1, &out_tex);
    glGenSamplers(1, &out_sampler);

    glSamplerParameteri(out_sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(out_sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(out_sampler, GL_TEXTURE_MIN_FILTER, filter_mode);
    glSamplerParameteri(out_sampler, GL_TEXTURE_MAG_FILTER, filter_mode);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glActiveTexture(GL_TEXTURE0 + HUD_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, out_tex);
    // GL_RGBA8 direto (espaço sRGB para saída 8-bit sem iluminação, Aula 17)
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glBindSampler(HUD_TEXTURE_UNIT, out_sampler);

    stbi_image_free(data);
    glCheckError();
}

void DrawQuad2D(float cx, float cy, float w, float h, float angle_rad,
                bool use_texture, const AtlasCell& uv,
                glm::vec4 tint, float desaturate)
{
    // Quad unitário centrado em (0,0) -> rotação e escala atuam em torno do centro (pivô arbitrário, Aula 06)
    glm::mat4 model = Matrix_Translate(cx, cy, HUD_QUAD_Z)
                    * Matrix_Rotate_Z(angle_rad)
                    * Matrix_Scale(w, h, 1.0f);

    glUniformMatrix4fv(g_hud_model_loc, 1, GL_FALSE, glm::value_ptr(model));
    glUniform4f(g_hud_uv_rect_loc, uv.u0, uv.v0, uv.uw, uv.vh);
    glUniform1i(g_hud_use_texture_loc, use_texture ? 1 : 0);
    glUniform4f(g_hud_color_tint_loc, tint.r, tint.g, tint.b, tint.a);
    glUniform1f(g_hud_desaturate_loc, desaturate);

    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void DrawRect2D(float cx, float cy, float w, float h, glm::vec4 color)
{
    AtlasCell dummy = {0.0f, 0.0f, 1.0f, 1.0f};
    DrawQuad2D(cx, cy, w, h, 0.0f, false, dummy, color, 0.0f);
}

void DrawSprite2D(int col, int row, float cx, float cy, float w, float h,
                  float angle_rad, glm::vec4 tint, float desaturate,
                  bool drop_shadow = true)
{
    AtlasCell cell = GetAtlasCell(col, row);
    if (drop_shadow)
    {
        DrawQuad2D(cx + 4.0f, cy - 4.0f, w, h, angle_rad, true, cell,
                   glm::vec4(0.0f, 0.0f, 0.0f, 0.55f * tint.a), 1.0f);
    }
    DrawQuad2D(cx, cy, w, h, angle_rad, true, cell, tint, desaturate);
}

void DrawSpriteSubV(int col, int row, float cx, float cy, float w, float h,
                    float sub_v0, float sub_v1, glm::vec4 tint)
{
    if (sub_v1 <= sub_v0 + 1e-4f)
        return;

    AtlasCell cell = GetAtlasCell(col, row, sub_v0, sub_v1);
    float sub_h = (sub_v1 - sub_v0) * h;
    float bottom_y = cy - 0.5f * h;
    float sub_cy = bottom_y + (sub_v0 + 0.5f * (sub_v1 - sub_v0)) * h;
    DrawQuad2D(cx, sub_cy, w, sub_h, 0.0f, true, cell, tint, 0.0f);
}

// Fonte bitmap pixelada estilo Kula World (PS1): atlas 16x6 (ASCII 32..126), amostragem GL_NEAREST
float MeasurePixelTextWidth(const std::string& str, float char_size)
{
    if (str.empty()) return 0.0f;
    float advance = char_size * 0.84f;
    return (float)(str.size() - 1) * advance + char_size;
}

void DrawPixelText(const std::string& str, float x, float y, float char_size,
                   glm::vec4 color, TextAlign align = TEXT_ALIGN_LEFT)
{
    if (str.empty()) return;

    float advance = char_size * 0.84f;
    float total_w = MeasurePixelTextWidth(str, char_size);
    float start_x = x;
    if (align == TEXT_ALIGN_CENTER)
        start_x -= total_w * 0.5f;
    else if (align == TEXT_ALIGN_RIGHT)
        start_x -= total_w;

    const float cell_u = 1.0f / 16.0f;
    const float cell_v = 1.0f / 6.0f;
    float shadow_off = std::max(1.5f, char_size * 0.09f);

    for (size_t i = 0; i < str.size(); ++i)
    {
        unsigned char c = (unsigned char)str[i];
        if (c < 32 || c > 126) c = ' ';
        if (c == ' ') continue;

        int idx = (int)c - 32;
        int col = idx % 16;
        int row = idx / 16;

        AtlasCell cell;
        cell.u0 = col * cell_u;
        cell.v0 = (5 - row) * cell_v; // Flip vertical do stb_image
        cell.uw = cell_u;
        cell.vh = cell_v;

        float cx = start_x + i * advance + char_size * 0.5f;
        // Sombra projetada pixelada discreta
        DrawQuad2D(cx + shadow_off, y - shadow_off, char_size, char_size, 0.0f,
                   true, cell, glm::vec4(0.02f, 0.02f, 0.05f, 0.72f * color.a), 1.0f);
        // Glifo colorido com contorno escuro embutido no atlas
        DrawQuad2D(cx, y, char_size, char_size, 0.0f, true, cell, color, 0.0f);
    }
}

} // namespace

void Hud_ReloadShaders()
{
    GLuint vs = LoadShader_Vertex("../../src/shader_hud_vertex.glsl");
    GLuint fs = LoadShader_Fragment("../../src/shader_hud_fragment.glsl");
    if (g_HudProgramID != 0)
        glDeleteProgram(g_HudProgramID);

    g_HudProgramID = CreateGpuProgram(vs, fs);

    g_hud_projection_loc  = glGetUniformLocation(g_HudProgramID, "projection");
    g_hud_model_loc       = glGetUniformLocation(g_HudProgramID, "model");
    g_hud_uv_rect_loc     = glGetUniformLocation(g_HudProgramID, "uv_rect");
    g_hud_use_texture_loc = glGetUniformLocation(g_HudProgramID, "u_UseTexture");
    g_hud_color_tint_loc  = glGetUniformLocation(g_HudProgramID, "u_ColorTint");
    g_hud_desaturate_loc  = glGetUniformLocation(g_HudProgramID, "u_Desaturate");

    glUseProgram(g_HudProgramID);
    glUniform1i(glGetUniformLocation(g_HudProgramID, "HudAtlas"), HUD_TEXTURE_UNIT);
    glUseProgram(0);
    glCheckError();
}

void Hud_Init()
{
    Hud_ReloadShaders();
    LoadTextureRGBAWithFilter("../../data/texture/hud_atlas.png", g_HudAtlasTexID, g_HudAtlasSamplerID, GL_LINEAR);
    // GL_NEAREST (Nearest Neighbor, Aula 20) preserva a nitidez pixelada da fonte estilo PS1
    LoadTextureRGBAWithFilter("../../data/texture/hud_font_pixel.png", g_HudFontTexID, g_HudFontSamplerID, GL_NEAREST);

    // Quad unitário centrado em [-0.5, 0.5]^2 (orientação CCW)
    static const float quad_pos[] = {
        -0.5f, -0.5f, 0.0f, 1.0f,
         0.5f, -0.5f, 0.0f, 1.0f,
         0.5f,  0.5f, 0.0f, 1.0f,
        -0.5f, -0.5f, 0.0f, 1.0f,
         0.5f,  0.5f, 0.0f, 1.0f,
        -0.5f,  0.5f, 0.0f, 1.0f
    };
    static const float quad_uv[] = {
        0.0f, 0.0f,
        1.0f, 0.0f,
        1.0f, 1.0f,
        0.0f, 0.0f,
        1.0f, 1.0f,
        0.0f, 1.0f
    };

    GLuint vbo_pos = 0, vbo_uv = 0;
    glGenVertexArrays(1, &g_HudVAO);
    glBindVertexArray(g_HudVAO);

    glGenBuffers(1, &vbo_pos);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_pos);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad_pos), quad_pos, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(0);

    glGenBuffers(1, &vbo_uv);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_uv);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad_uv), quad_uv, GL_STATIC_DRAW);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    glCheckError();
}

void Hud_ResetAnimations(HudState& hud)
{
    hud.score_pop_timer = 0.0f;
    hud.key_pop_timer   = 0.0f;
    hud.bonus_pop_timer = 0.0f;
    hud.elapsed_time    = 0.0f;
}

void Hud_TriggerScorePop(HudState& hud) { hud.score_pop_timer = 0.30f; }
void Hud_TriggerKeyPop(HudState& hud)   { hud.key_pop_timer   = 0.45f; }
void Hud_TriggerBonusPop(HudState& hud) { hud.bonus_pop_timer = 0.45f; }

void Hud_Update(HudState& hud, float dt)
{
    if (dt > 0.05f) dt = 0.05f;
    if (dt <= 0.0f) return;

    hud.elapsed_time += dt;
    hud.score_pop_timer = std::max(0.0f, hud.score_pop_timer - dt);
    hud.key_pop_timer   = std::max(0.0f, hud.key_pop_timer - dt);
    hud.bonus_pop_timer = std::max(0.0f, hud.bonus_pop_timer - dt);
}

void Hud_Render(GLFWwindow* /*window*/, const HudState& hud, float screen_ratio,
                bool show_controls_help, int camera_mode)
{
    if (screen_ratio < 0.25f) screen_ratio = 1.0f;
    const float virt_h = HUD_VIRTUAL_H;
    const float virt_w = virt_h * screen_ratio;

    // Projeção paralela ortográfica (somente M, sem P; convenção 0 > n > f da Aula 09)
    glm::mat4 ortho = Matrix_Orthographic(0.0f, virt_w, 0.0f, virt_h, -0.1f, -10.0f);

    // =========================================================================
    // PASSE 1 DA HUD: SPRITES E PAINÉIS 2D (ordem back-to-front, GL_BLEND ativo)
    // =========================================================================
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glUseProgram(g_HudProgramID);
    glUniformMatrix4fv(g_hud_projection_loc, 1, GL_FALSE, glm::value_ptr(ortho));
    glActiveTexture(GL_TEXTURE0 + HUD_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, g_HudAtlasTexID);
    glBindSampler(HUD_TEXTURE_UNIT, g_HudAtlasSamplerID);
    glBindVertexArray(g_HudVAO);

    // 1) TOPO CENTRAL — Ampulheta (Tempo restante, estilo Kula World)
    float time_ratio = (hud.max_time > 1e-4f)
                     ? std::max(0.0f, std::min(1.0f, hud.time_remaining / hud.max_time))
                     : 0.0f;
    bool low_time = (!hud.level_completed && hud.time_remaining <= 15.0f && hud.time_remaining > 0.0f);
    float urgency_pulse = low_time ? (0.5f + 0.5f * std::sin(hud.elapsed_time * 10.0f)) : 0.0f;

    float hg_cx = virt_w * 0.5f;
    float hg_cy = virt_h - 68.0f;
    float hg_size = 104.0f * (1.0f + 0.06f * urgency_pulse);
    float hg_angle = low_time ? (0.07f * std::sin(hud.elapsed_time * 14.0f)) : 0.0f;

    // Sombra projetada 2D da ampulheta
    DrawSprite2D(0, 0, hg_cx + 5.0f, hg_cy - 5.0f, hg_size, hg_size, hg_angle,
                 glm::vec4(0.0f, 0.0f, 0.0f, 0.50f), 1.0f, false);

    // Areia câmara superior (recorte UV vertical de 0.512 até 0.812)
    glm::vec4 sand_tint = low_time
                        ? glm::vec4(1.0f, 0.42f + 0.40f * (1.0f - urgency_pulse), 0.35f, 1.0f)
                        : glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
    float upper_v0 = 0.512f;
    float upper_v1 = upper_v0 + time_ratio * (0.812f - upper_v0);
    if (time_ratio > 0.01f)
        DrawSpriteSubV(1, 0, hg_cx, hg_cy, hg_size, hg_size, upper_v0, upper_v1, sand_tint);

    // Areia câmara inferior (acumula de 0.188 até 0.453)
    float lower_v0 = 0.188f;
    float lower_v1 = lower_v0 + (1.0f - time_ratio) * (0.453f - lower_v0);
    if (1.0f - time_ratio > 0.01f)
        DrawSpriteSubV(2, 0, hg_cx, hg_cy, hg_size, hg_size, lower_v0, lower_v1, sand_tint);

    // Fio de areia caindo enquanto o relógio corre
    if (time_ratio > 0.01f && !hud.level_completed && !hud.is_dead)
    {
        float stream_alpha = 0.65f + 0.35f * std::sin(hud.elapsed_time * 18.0f);
        DrawSprite2D(3, 0, hg_cx, hg_cy, hg_size, hg_size, 0.0f,
                     glm::vec4(sand_tint.r, sand_tint.g, sand_tint.b, stream_alpha), 0.0f, false);
    }

    // Moldura de madeira/vidro da ampulheta por cima da areia
    glm::vec4 frame_tint = low_time
                         ? glm::vec4(1.0f, 0.72f + 0.28f * (1.0f - urgency_pulse), 0.72f + 0.28f * (1.0f - urgency_pulse), 1.0f)
                         : glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
    DrawSprite2D(0, 0, hg_cx, hg_cy, hg_size, hg_size, hg_angle, frame_tint, 0.0f, false);

    // 2) INFERIOR ESQUERDO — Slots de Chaves + Emblema da Saída
    float bottom_y = 60.0f;
    float left_margin = 44.0f;
    float key_size = 64.0f;
    float key_spacing = 52.0f;
    float key_pop = (hud.key_pop_timer > 0.0f)
                  ? (1.0f + 0.24f * std::sin((hud.key_pop_timer / 0.45f) * 3.14159265f))
                  : 1.0f;

    int num_keys = std::max(1, hud.total_keys);
    for (int i = 0; i < num_keys; ++i)
    {
        bool collected = (i < hud.keys_collected);
        bool newest = collected && (i == hud.keys_collected - 1);
        float s = key_size * (newest ? key_pop : 1.0f);
        float kx = left_margin + i * key_spacing;
        DrawSprite2D(0, 1, kx, bottom_y, s, s, 0.0f,
                     collected ? glm::vec4(1.0f, 1.0f, 1.0f, 1.0f) : glm::vec4(0.85f, 0.85f, 0.90f, 0.88f),
                     collected ? 0.0f : 1.0f, true);
    }

    // Indicador discreto de estado da saída ao lado das chaves
    float exit_x = left_margin + num_keys * key_spacing + 14.0f;
    float exit_pulse = hud.exit_unlocked ? (1.0f + 0.07f * std::sin(hud.elapsed_time * 5.0f)) : 1.0f;
    DrawSprite2D(3, 1, exit_x, bottom_y, 44.0f * exit_pulse, 44.0f * exit_pulse, 0.0f,
                 hud.exit_unlocked ? glm::vec4(1.0f, 1.0f, 1.0f, 1.0f) : glm::vec4(0.75f, 0.72f, 0.72f, 0.65f),
                 hud.exit_unlocked ? 0.0f : 1.0f, true);

    // 3) INFERIOR DIREITO — Frutas Bônus (bananas) + Ícone de Moedas
    float right_margin = virt_w - 46.0f;
    float fruit_size = 58.0f;
    float fruit_spacing = 54.0f;
    float bonus_pop = (hud.bonus_pop_timer > 0.0f)
                    ? (1.0f + 0.24f * std::sin((hud.bonus_pop_timer / 0.45f) * 3.14159265f))
                    : 1.0f;

    int num_bonus = (int)hud.bonus_collected.size();
    for (int i = 0; i < num_bonus; ++i)
    {
        bool collected = hud.bonus_collected[i];
        // Dispostos da esquerda para a direita ancorados na margem direita
        float fx = right_margin - (num_bonus - 1 - i) * fruit_spacing;
        float s = fruit_size * (collected ? bonus_pop : 1.0f);
        DrawSprite2D(2, 1, fx, bottom_y, s, s, 0.0f,
                     collected ? glm::vec4(1.0f, 1.0f, 1.0f, 1.0f) : glm::vec4(0.82f, 0.84f, 0.88f, 0.85f),
                     collected ? 0.0f : 1.0f, true);
    }

    // Ícone da moeda logo acima da fileira de frutas para contador compacto
    float coin_y = bottom_y + 52.0f;
    float coin_icon_x = right_margin - 78.0f;
    DrawSprite2D(1, 1, coin_icon_x, coin_y, 32.0f, 32.0f, 0.0f,
                 glm::vec4(1.0f, 1.0f, 1.0f, 1.0f), 0.0f, true);

    // 4) BANNER CONTEXTUAL (fundo translúcido suave quando houver mensagem)
    float banner_alpha = 0.0f;
    if (!hud.status_message.empty() && hud.status_timer > 0.0f)
    {
        banner_alpha = (hud.status_timer < 0.35f) ? (hud.status_timer / 0.35f) : 1.0f;
        float text_w = MeasurePixelTextWidth(hud.status_message, 17.0f);
        float box_w = std::max(260.0f, text_w + 42.0f);
        float box_h = 38.0f;
        float box_y = virt_h - 166.0f;
        DrawRect2D(virt_w * 0.5f, box_y, box_w, box_h,
                   glm::vec4(0.06f, 0.09f, 0.16f, 0.68f * banner_alpha));
    }

    // 5) PAINEL MODAL CENTRALIZADO DE AJUDA DE CONTROLES [H] (sem sobrepor ampulheta, banner ou debug)
    float help_pw = std::min(550.0f, virt_w - 40.0f);
    float help_ph = 216.0f;
    float help_px = virt_w * 0.5f;
    float help_py = virt_h * 0.48f;
    if (show_controls_help)
    {
        DrawRect2D(help_px, help_py, help_pw + 4.0f, help_ph + 4.0f,
                   glm::vec4(0.62f, 0.82f, 1.0f, 0.45f));
        DrawRect2D(help_px, help_py, help_pw, help_ph,
                   glm::vec4(0.05f, 0.08f, 0.14f, 0.86f));
    }

    // =========================================================================
    // PASSE 2 DA HUD: FONTE PIXELADA ESTILO KULA WORLD (PS1, GL_NEAREST)
    // =========================================================================
    glActiveTexture(GL_TEXTURE0 + HUD_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, g_HudFontTexID);
    glBindSampler(HUD_TEXTURE_UNIT, g_HudFontSamplerID);

    // Timer numérico centralizado logo abaixo da ampulheta
    int secs = (int)std::ceil(hud.time_remaining);
    if (secs < 0) secs = 0;
    char timer_buf[24];
    snprintf(timer_buf, sizeof(timer_buf), "%02d:%02d", secs / 60, secs % 60);
    glm::vec4 timer_col = low_time
                        ? glm::vec4(1.0f, 0.25f + 0.30f * (1.0f - urgency_pulse), 0.22f, 1.0f)
                        : (hud.time_remaining <= 30.0f
                               ? glm::vec4(1.0f, 0.82f, 0.28f, 1.0f)
                               : glm::vec4(0.98f, 0.98f, 1.0f, 1.0f));
    DrawPixelText(timer_buf, hg_cx, hg_cy - 62.0f, 20.0f, timer_col, TEXT_ALIGN_CENTER);

    // Placar Inferior Central: Score atual (dourado) acima da Meta/Recorde (prata), estilo PS1
    float score_pop = (hud.score_pop_timer > 0.0f)
                    ? (1.0f + 0.18f * std::sin((hud.score_pop_timer / 0.30f) * 3.14159265f))
                    : 1.0f;
    char score_buf[32];
    char target_buf[32];
    snprintf(score_buf, sizeof(score_buf), "%d", hud.score);
    snprintf(target_buf, sizeof(target_buf), "%d", hud.target_score);

    DrawPixelText(score_buf, virt_w * 0.5f, 74.0f, 36.0f * score_pop,
                  glm::vec4(1.0f, 0.84f, 0.18f, 1.0f), TEXT_ALIGN_CENTER);
    DrawPixelText(target_buf, virt_w * 0.5f, 32.0f, 26.0f,
                  glm::vec4(0.78f, 0.82f, 0.88f, 1.0f), TEXT_ALIGN_CENTER);

    // Contador compacto de moedas ao lado do ícone de moeda (canto inferior direito)
    char coins_buf[24];
    snprintf(coins_buf, sizeof(coins_buf), "%d/%d", hud.coins_collected, hud.total_coins);
    DrawPixelText(coins_buf, coin_icon_x + 22.0f, coin_y, 18.0f,
                  glm::vec4(1.0f, 0.90f, 0.42f, 1.0f), TEXT_ALIGN_LEFT);

    // Texto do banner contextual
    if (banner_alpha > 0.01f)
    {
        glm::vec4 msg_col(1.0f, 0.96f, 0.78f, banner_alpha);
        if (hud.is_dead)
            msg_col = glm::vec4(1.0f, 0.42f, 0.36f, banner_alpha);
        else if (hud.level_completed)
            msg_col = glm::vec4(0.45f, 1.0f, 0.62f, banner_alpha);

        DrawPixelText(hud.status_message, virt_w * 0.5f, virt_h - 166.0f, 17.0f, msg_col, TEXT_ALIGN_CENTER);
    }

    // Dica compacta no canto superior esquerdo e painel centralizado [H] quando ativo
    const char* top_hint = show_controls_help ? "[H] Fechar Ajuda  [F3] Debug" : "[H] Controles  [F3] Debug";
    DrawPixelText(top_hint, 18.0f, virt_h - 26.0f, 13.0f,
                  glm::vec4(0.95f, 0.97f, 1.0f, 0.86f), TEXT_ALIGN_LEFT);

    if (show_controls_help)
    {
        const char* cam_names[3] = { "3a Pessoa", "1a Pessoa", "Orbital Mouse" };
        const char* cam_label = (camera_mode >= 0 && camera_mode < 3) ? cam_names[camera_mode] : "3a Pessoa";
        char cam_line[64];
        snprintf(cam_line, sizeof(cam_line), "[C] Camera (%s)  [Q/E] Orbitar", cam_label);

        float lx = help_px - help_pw * 0.5f + 22.0f;
        float top_y = help_py + help_ph * 0.5f - 28.0f;
        float step = 26.0f;
        glm::vec4 title_col(1.0f, 0.86f, 0.28f, 1.0f);
        glm::vec4 body_col(0.92f, 0.95f, 1.0f, 1.0f);

        DrawPixelText("CONTROLES - KULA WORLD", help_px, top_y, 17.0f, title_col, TEXT_ALIGN_CENTER);
        DrawPixelText("[W/UP] Avancar       [S/DOWN] Recuar", lx, top_y - 1.15f * step, 14.0f, body_col, TEXT_ALIGN_LEFT);
        DrawPixelText("[A/LEFT] Girar -90   [D/RIGHT] Girar +90", lx, top_y - 2.15f * step, 14.0f, body_col, TEXT_ALIGN_LEFT);
        DrawPixelText("[SPACE] Saltar (Curva Bezier)", lx, top_y - 3.15f * step, 14.0f, body_col, TEXT_ALIGN_LEFT);
        DrawPixelText(cam_line, lx, top_y - 4.15f * step, 14.0f, body_col, TEXT_ALIGN_LEFT);
        DrawPixelText("[BACKSPACE] Reset [R] Shaders [P/O] Proj", lx, top_y - 5.15f * step, 14.0f, body_col, TEXT_ALIGN_LEFT);
        DrawPixelText("[H] Fechar Ajuda  [F2] HUD  [F3] Debug", help_px, top_y - 6.25f * step, 13.0f, glm::vec4(0.75f, 0.88f, 1.0f, 1.0f), TEXT_ALIGN_CENTER);
    }

    glBindVertexArray(0);
    glUseProgram(0);
    glDisable(GL_BLEND);

    // Restaura estado do pipeline 3D
    glEnable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
}
