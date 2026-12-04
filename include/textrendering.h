#ifndef _TEXTRENDERING_H
#define _TEXTRENDERING_H

#include <string>

#include <GLFW/glfw3.h>
#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>

enum TextAlign {
    TEXT_ALIGN_LEFT   = 0,
    TEXT_ALIGN_CENTER = 1,
    TEXT_ALIGN_RIGHT  = 2
};

void  TextRendering_Init();
float TextRendering_LineHeight(GLFWwindow* window);
float TextRendering_CharWidth(GLFWwindow* window);
float TextRendering_MeasureStringWidth(GLFWwindow* window, const std::string &str, float scale = 1.0f);

void TextRendering_PrintString(GLFWwindow* window, const std::string &str, float x, float y, float scale = 1.0f);
void TextRendering_PrintStringColored(GLFWwindow* window, const std::string &str, float x, float y, float scale, glm::vec4 color, bool drop_shadow = true);

// Renderiza texto em coordenadas virtuais ortográficas (0..virtual_w, 0..virtual_h),
// alinhado perfeitamente ao sistema de coordenadas 2D da HUD.
float TextRendering_MeasureStringWidthOrtho(const std::string &str, float scale);
void  TextRendering_PrintStringOrtho(const std::string &str,
                                     float x_virt, float y_virt,
                                     float virtual_w, float virtual_h,
                                     float scale, glm::vec4 color,
                                     TextAlign align = TEXT_ALIGN_LEFT,
                                     bool drop_shadow = true);

void TextRendering_PrintMatrix(GLFWwindow* window, glm::mat4 M, float x, float y, float scale = 1.0f);
void TextRendering_PrintVector(GLFWwindow* window, glm::vec4 v, float x, float y, float scale = 1.0f);
void TextRendering_PrintMatrixVectorProduct(GLFWwindow* window, glm::mat4 M, glm::vec4 v, float x, float y, float scale = 1.0f);
void TextRendering_PrintMatrixVectorProductMoreDigits(GLFWwindow* window, glm::mat4 M, glm::vec4 v, float x, float y, float scale = 1.0f);
void TextRendering_PrintMatrixVectorProductDivW(GLFWwindow* window, glm::mat4 M, glm::vec4 v, float x, float y, float scale = 1.0f);

#endif // _TEXTRENDERING_H
