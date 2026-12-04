// Based on http://hamelot.io/visualization/opengl-text-without-any-external-libraries/
//   and on https://github.com/rougier/freetype-gl
#include <cstdio>
#include <string>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>

#include "utils.h"
#include "dejavufont.h"
#include "textrendering.h"

GLuint CreateGpuProgram(GLuint vertex_shader_id, GLuint fragment_shader_id); // Função definida em main.cpp

const GLchar* const textvertexshader_source = ""
"#version 330\n"
"layout (location = 0) in vec4 position;\n"
"out vec2 texCoords;\n"
"void main()\n"
"{\n"
    "gl_Position = vec4(position.xy, 0.0, 1.0);\n"
    "texCoords = position.zw;\n"
"}\n"
"\0";

const GLchar* const textfragmentshader_source = ""
"#version 330\n"
"uniform sampler2D tex;\n"
"uniform vec4 text_color;\n"
"in vec2 texCoords;\n"
"out vec4 fragColor;\n"
"void main()\n"
"{\n"
    "float alpha = texture(tex, texCoords).r * text_color.a;\n"
    "fragColor = vec4(text_color.rgb, alpha);\n"
"}\n"
"\0";

void TextRendering_LoadShader(const GLchar* const shader_string, GLuint shader_id)
{
    glShaderSource(shader_id, 1, &shader_string, NULL);
    glCompileShader(shader_id);

    GLint compiled_ok;
    glGetShaderiv(shader_id, GL_COMPILE_STATUS, &compiled_ok);

    GLint log_length = 0;
    glGetShaderiv(shader_id, GL_INFO_LOG_LENGTH, &log_length);

    GLchar* log = new GLchar[log_length];
    glGetShaderInfoLog(shader_id, log_length, &log_length, log);

    if ( log_length != 0 )
    {
        std::string output;
        if ( !compiled_ok )
            output += "ERROR: OpenGL compilation failed.\n";
        else
            output += "WARNING: OpenGL compilation.\n";
        output += "== Start of compilation log\n";
        output += log;
        output += "== End of compilation log\n";
        fprintf(stderr, "%s", output.c_str());
    }

    delete [] log;
}

GLuint textVAO;
GLuint textVBO;
GLuint textprogram_id;
GLuint texttexture_id;
GLint  textcolor_uniform = -1;

void TextRendering_Init()
{
    GLuint sampler;

    glGenBuffers(1, &textVBO);
    glGenVertexArrays(1, &textVAO);
    glGenTextures(1, &texttexture_id);
    glGenSamplers(1, &sampler);
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glCheckError();

    GLuint textvertexshader_id = glCreateShader(GL_VERTEX_SHADER);
    TextRendering_LoadShader(textvertexshader_source, textvertexshader_id);
    glCheckError();

    GLuint textfragmentshader_id = glCreateShader(GL_FRAGMENT_SHADER);
    TextRendering_LoadShader(textfragmentshader_source, textfragmentshader_id);
    glCheckError();

    textprogram_id = CreateGpuProgram(textvertexshader_id, textfragmentshader_id);
    glCheckError();

    GLint texttex_uniform = glGetUniformLocation(textprogram_id, "tex");
    textcolor_uniform     = glGetUniformLocation(textprogram_id, "text_color");
    glCheckError();

    GLuint textureunit = 31;
    glActiveTexture(GL_TEXTURE0 + textureunit);
    glBindTexture(GL_TEXTURE_2D, texttexture_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, dejavufont.tex_width, dejavufont.tex_height, 0, GL_RED, GL_UNSIGNED_BYTE, dejavufont.tex_data);
    glBindSampler(textureunit, sampler);
    glCheckError();

    glBindVertexArray(textVAO);

    glBindBuffer(GL_ARRAY_BUFFER, textVBO);
    glBufferData(GL_ARRAY_BUFFER, 24 * sizeof(float), NULL, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(0);
    glCheckError();

    glUseProgram(textprogram_id);
    glUniform1i(texttex_uniform, textureunit);
    glUniform4f(textcolor_uniform, 0.0f, 0.0f, 0.0f, 1.0f);
    glUseProgram(0);
    glCheckError();

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    glCheckError();
}

float textscale = 1.5f;

static texture_glyph_t* FindGlyph(char ch)
{
    uint32_t cp = (uint32_t)(unsigned char)ch;
    for (size_t j = 0; j < dejavufont.glyphs_count; ++j)
    {
        if (dejavufont.glyphs[j].codepoint == cp)
            return &dejavufont.glyphs[j];
    }
    return NULL;
}

static void RenderStringNDC(const std::string &str, float x, float y, float sx, float sy, glm::vec4 color)
{
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDepthFunc(GL_ALWAYS);

    glUseProgram(textprogram_id);
    glUniform4f(textcolor_uniform, color.r, color.g, color.b, color.a);
    glBindVertexArray(textVAO);
    glBindBuffer(GL_ARRAY_BUFFER, textVBO);

    for (size_t i = 0; i < str.size(); i++)
    {
        texture_glyph_t *glyph = FindGlyph(str[i]);
        if (!glyph)
            continue;

        if (glyph->kerning_count > 0)
            x += glyph->kerning[0].kerning * sx;

        float x0 = (float)(x + glyph->offset_x * sx);
        float y0 = (float)(y + glyph->offset_y * sy);
        float x1 = (float)(x0 + glyph->width * sx);
        float y1 = (float)(y0 - glyph->height * sy);

        float s0 = glyph->s0 - 0.5f / dejavufont.tex_width;
        float t0 = glyph->t0 - 0.5f / dejavufont.tex_height;
        float s1 = glyph->s1 - 0.5f / dejavufont.tex_width;
        float t1 = glyph->t1 - 0.5f / dejavufont.tex_height;

        struct { float x, y, s, t; } data[6] = {
            { x0, y0, s0, t0 },
            { x0, y1, s0, t1 },
            { x1, y1, s1, t1 },
            { x0, y0, s0, t0 },
            { x1, y1, s1, t1 },
            { x1, y0, s1, t0 }
        };

        glBufferSubData(GL_ARRAY_BUFFER, 0, 24 * sizeof(float), data);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        x += (glyph->advance_x * sx);
    }

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    glUseProgram(0);
    glDepthFunc(GL_LESS);
    glDisable(GL_BLEND);
}

float TextRendering_MeasureStringWidth(GLFWwindow* window, const std::string &str, float scale)
{
    scale *= textscale;
    int width, height;
    glfwGetWindowSize(window, &width, &height);
    if (width <= 0) width = 800;
    float sx = scale / (float)width;

    float total = 0.0f;
    for (size_t i = 0; i < str.size(); ++i)
    {
        texture_glyph_t *glyph = FindGlyph(str[i]);
        if (!glyph) continue;
        if (glyph->kerning_count > 0)
            total += glyph->kerning[0].kerning * sx;
        total += glyph->advance_x * sx;
    }
    return total;
}

void TextRendering_PrintStringColored(GLFWwindow* window, const std::string &str, float x, float y, float scale, glm::vec4 color, bool drop_shadow)
{
    scale *= textscale;
    int width, height;
    glfwGetWindowSize(window, &width, &height);
    if (width <= 0) width = 800;
    if (height <= 0) height = 600;
    float sx = scale / (float)width;
    float sy = scale / (float)height;

    if (drop_shadow)
    {
        glm::vec4 shadow_col(0.0f, 0.0f, 0.0f, 0.75f * color.a);
        RenderStringNDC(str, x + 2.0f * sx, y - 2.0f * sy, sx, sy, shadow_col);
    }
    RenderStringNDC(str, x, y, sx, sy, color);
}

void TextRendering_PrintString(GLFWwindow* window, const std::string &str, float x, float y, float scale)
{
    TextRendering_PrintStringColored(window, str, x, y, scale, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f), false);
}

float TextRendering_MeasureStringWidthOrtho(const std::string &str, float scale)
{
    float total = 0.0f;
    for (size_t i = 0; i < str.size(); ++i)
    {
        texture_glyph_t *glyph = FindGlyph(str[i]);
        if (!glyph) continue;
        if (glyph->kerning_count > 0)
            total += glyph->kerning[0].kerning * scale;
        total += glyph->advance_x * scale;
    }
    return total;
}

void TextRendering_PrintStringOrtho(const std::string &str,
                                    float x_virt, float y_virt,
                                    float virtual_w, float virtual_h,
                                    float scale, glm::vec4 color,
                                    TextAlign align,
                                    bool drop_shadow)
{
    if (virtual_w <= 1.0f || virtual_h <= 1.0f || str.empty())
        return;

    float str_w = TextRendering_MeasureStringWidthOrtho(str, scale);
    float draw_x = x_virt;
    if (align == TEXT_ALIGN_CENTER)
        draw_x -= str_w * 0.5f;
    else if (align == TEXT_ALIGN_RIGHT)
        draw_x -= str_w;

    float ndc_x = (2.0f * draw_x / virtual_w) - 1.0f;
    float ndc_y = (2.0f * y_virt / virtual_h) - 1.0f;
    float sx = (2.0f * scale) / virtual_w;
    float sy = (2.0f * scale) / virtual_h;

    if (drop_shadow)
    {
        float off_x = (2.0f * (1.45f * scale)) / virtual_w;
        float off_y = (2.0f * (1.45f * scale)) / virtual_h;
        glm::vec4 shadow_col(0.04f, 0.04f, 0.06f, 0.85f * color.a);
        RenderStringNDC(str, ndc_x + off_x, ndc_y - off_y, sx, sy, shadow_col);
    }
    RenderStringNDC(str, ndc_x, ndc_y, sx, sy, color);
}

float TextRendering_LineHeight(GLFWwindow* window)
{
    int width, height;
    glfwGetWindowSize(window, &width, &height);
    if (height <= 0) height = 600;
    return dejavufont.height / height * textscale;
}

float TextRendering_CharWidth(GLFWwindow* window)
{
    int width, height;
    glfwGetWindowSize(window, &width, &height);
    if (width <= 0) width = 800;
    return dejavufont.glyphs[32].advance_x / width * textscale;
}

void TextRendering_PrintMatrix(GLFWwindow* window, glm::mat4 M, float x, float y, float scale)
{
    char buffer[40];
    float lineheight = TextRendering_LineHeight(window) * scale;

    snprintf(buffer, 40, "[%+0.2f %+0.2f %+0.2f %+0.2f]", M[0][0], M[1][0], M[2][0], M[3][0]);
    TextRendering_PrintString(window, buffer, x, y, scale);
    snprintf(buffer, 40, "[%+0.2f %+0.2f %+0.2f %+0.2f]", M[0][1], M[1][1], M[2][1], M[3][1]);
    TextRendering_PrintString(window, buffer, x, y - lineheight, scale);
    snprintf(buffer, 40, "[%+0.2f %+0.2f %+0.2f %+0.2f]", M[0][2], M[1][2], M[2][2], M[3][2]);
    TextRendering_PrintString(window, buffer, x, y - 2*lineheight, scale);
    snprintf(buffer, 40, "[%+0.2f %+0.2f %+0.2f %+0.2f]", M[0][3], M[1][3], M[2][3], M[3][3]);
    TextRendering_PrintString(window, buffer, x, y - 3*lineheight, scale);
}

void TextRendering_PrintVector(GLFWwindow* window, glm::vec4 v, float x, float y, float scale)
{
    char buffer[16];
    float lineheight = TextRendering_LineHeight(window) * scale;

    snprintf(buffer, sizeof(buffer), "[%+0.2f]", v.x);
    TextRendering_PrintString(window, buffer, x, y, scale);
    snprintf(buffer, sizeof(buffer), "[%+0.2f]", v.y);
    TextRendering_PrintString(window, buffer, x, y - lineheight, scale);
    snprintf(buffer, sizeof(buffer), "[%+0.2f]", v.z);
    TextRendering_PrintString(window, buffer, x, y - 2*lineheight, scale);
    snprintf(buffer, sizeof(buffer), "[%+0.2f]", v.w);
    TextRendering_PrintString(window, buffer, x, y - 3*lineheight, scale);
}

void TextRendering_PrintMatrixVectorProduct(GLFWwindow* window, glm::mat4 M, glm::vec4 v, float x, float y, float scale)
{
    char buffer[70];
    float lineheight = TextRendering_LineHeight(window) * scale;

    auto r = M*v;
    snprintf(buffer, 70, "[%+0.2f %+0.2f %+0.2f %+0.2f][%+0.2f]     [%+0.2f]\n", M[0][0], M[1][0], M[2][0], M[3][0], v[0], r[0]);
    TextRendering_PrintString(window, buffer, x, y, scale);
    snprintf(buffer, 70, "[%+0.2f %+0.2f %+0.2f %+0.2f][%+0.2f]     [%+0.2f]\n", M[0][1], M[1][1], M[2][1], M[3][1], v[1], r[1]);
    TextRendering_PrintString(window, buffer, x, y - lineheight, scale);
    snprintf(buffer, 70, "[%+0.2f %+0.2f %+0.2f %+0.2f][%+0.2f] --> [%+0.2f]\n", M[0][2], M[1][2], M[2][2], M[3][2], v[2], r[2]);
    TextRendering_PrintString(window, buffer, x, y - 2*lineheight, scale);
    snprintf(buffer, 70, "[%+0.2f %+0.2f %+0.2f %+0.2f][%+0.2f]     [%+0.2f]\n", M[0][3], M[1][3], M[2][3], M[3][3], v[3], r[3]);
    TextRendering_PrintString(window, buffer, x, y - 3*lineheight, scale);
}

void TextRendering_PrintMatrixVectorProductMoreDigits(GLFWwindow* window, glm::mat4 M, glm::vec4 v, float x, float y, float scale)
{
    char buffer[70];
    float lineheight = TextRendering_LineHeight(window) * scale;

    auto r = M*v;
    snprintf(buffer, 70, "[%5.1f %5.1f %5.1f %5.1f][%5.2f]     [%+6.1f]\n", M[0][0], M[1][0], M[2][0], M[3][0], v[0], r[0]);
    TextRendering_PrintString(window, buffer, x, y, scale);
    snprintf(buffer, 70, "[%5.1f %5.1f %5.1f %5.1f][%5.2f]     [%+6.1f]\n", M[0][1], M[1][1], M[2][1], M[3][1], v[1], r[1]);
    TextRendering_PrintString(window, buffer, x, y - lineheight, scale);
    snprintf(buffer, 70, "[%5.1f %5.1f %5.1f %5.1f][%5.2f] --> [%+6.1f]\n", M[0][2], M[1][2], M[2][2], M[3][2], v[2], r[2]);
    TextRendering_PrintString(window, buffer, x, y - 2*lineheight, scale);
    snprintf(buffer, 70, "[%5.1f %5.1f %5.1f %5.1f][%5.2f]     [%+6.1f]\n", M[0][3], M[1][3], M[2][3], M[3][3], v[3], r[3]);
    TextRendering_PrintString(window, buffer, x, y - 3*lineheight, scale);
}

void TextRendering_PrintMatrixVectorProductDivW(GLFWwindow* window, glm::mat4 M, glm::vec4 v, float x, float y, float scale)
{
    auto r = M*v;
    auto w = r[3];

    char buffer[90];
    float lineheight = TextRendering_LineHeight(window) * scale;

    snprintf(buffer, 90, "[%+0.2f %+0.2f %+0.2f %+0.2f][%+0.2f]     [%+0.2f]        [%+0.2f]\n", M[0][0], M[1][0], M[2][0], M[3][0], v[0], r[0], r[0]/w);
    TextRendering_PrintString(window, buffer, x, y, scale);
    snprintf(buffer, 90, "[%+0.2f %+0.2f %+0.2f %+0.2f][%+0.2f]     [%+0.2f] div. w [%+0.2f]\n", M[0][1], M[1][1], M[2][1], M[3][1], v[1], r[1], r[1]/w);
    TextRendering_PrintString(window, buffer, x, y - lineheight, scale);
    snprintf(buffer, 90, "[%+0.2f %+0.2f %+0.2f %+0.2f][%+0.2f] --> [%+0.2f] -----> [%+0.2f]\n", M[0][2], M[1][2], M[2][2], M[3][2], v[2], r[2], r[2]/w);
    TextRendering_PrintString(window, buffer, x, y - 2*lineheight, scale);
    snprintf(buffer, 90, "[%+0.2f %+0.2f %+0.2f %+0.2f][%+0.2f]     [%+0.2f]        [%+0.2f]\n", M[0][3], M[1][3], M[2][3], M[3][3], v[3], r[3], r[3]/w);
    TextRendering_PrintString(window, buffer, x, y - 3*lineheight, scale);
}
