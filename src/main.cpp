//     Universidade Federal do Rio Grande do Sul
//             Instituto de Informática
//       Departamento de Informática Aplicada
//
//    INF01047 Computação Gráfica e Visualização I
//               Prof. Eduardo Gastal
//
//     CÓDIGO BASE PARA O TRABALHO FINAL
//

// Arquivos "headers" padrões de C podem ser incluídos em um
// programa C++, sendo necessário somente adicionar o caractere
// "c" antes de seu nome, e remover o sufixo ".h". Exemplo:
//    #include <stdio.h> // Em C
//  vira
//    #include <cstdio> // Em C++
//
#include <cmath>
#include <cstdio>
#include <cstdlib>

// Headers abaixo são específicos de C++
#include <set>
#include <map>
#include <stack>
#include <string>
#include <vector>
#include <limits>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <algorithm>

// Headers das bibliotecas OpenGL
#include <glad/glad.h>   // Criação de contexto OpenGL 3.3
#include <GLFW/glfw3.h>  // Criação de janelas do sistema operacional

// Headers da biblioteca GLM: criação de matrizes e vetores.
#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <glm/gtc/type_ptr.hpp>

// Headers da biblioteca para carregar modelos obj
#include <tiny_obj_loader.h>

#include <stb_image.h>

// Headers locais, definidos na pasta "include/"
#include "utils.h"
#include "matrices.h"
#include "textrendering.h"
#include "ball_movement.h"
#include "level_objects.h"
#include "hud.h"

// Estrutura que representa um modelo geométrico carregado a partir de um
// arquivo ".obj". Veja https://en.wikipedia.org/wiki/Wavefront_.obj_file .
struct ObjModel
{
    tinyobj::attrib_t                 attrib;
    std::vector<tinyobj::shape_t>     shapes;
    std::vector<tinyobj::material_t>  materials;

    // Este construtor lê o modelo de um arquivo utilizando a biblioteca tinyobjloader.
    // Veja: https://github.com/syoyo/tinyobjloader
    ObjModel(const char* filename, const char* basepath = NULL, bool triangulate = true)
    {
        printf("Carregando objetos do arquivo \"%s\"...\n", filename);

        // Se basepath == NULL, então setamos basepath como o dirname do
        // filename, para que os arquivos MTL sejam corretamente carregados caso
        // estejam no mesmo diretório dos arquivos OBJ.
        std::string fullpath(filename);
        std::string dirname;
        if (basepath == NULL)
        {
            auto i = fullpath.find_last_of("/");
            if (i != std::string::npos)
            {
                dirname = fullpath.substr(0, i+1);
                basepath = dirname.c_str();
            }
        }

        std::string warn;
        std::string err;
        bool ret = tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err, filename, basepath, triangulate);

        if (!err.empty())
            fprintf(stderr, "\n%s\n", err.c_str());

        if (!ret)
            throw std::runtime_error("Erro ao carregar modelo.");

        for (size_t shape = 0; shape < shapes.size(); ++shape)
        {
            if (shapes[shape].name.empty())
            {
                fprintf(stderr,
                        "*********************************************\n"
                        "Erro: Objeto sem nome dentro do arquivo '%s'.\n"
                        "Veja https://www.inf.ufrgs.br/~eslgastal/fcg-faq-etc.html#Modelos-3D-no-formato-OBJ .\n"
                        "*********************************************\n",
                    filename);
                throw std::runtime_error("Objeto sem nome.");
            }
            printf("- Objeto '%s'\n", shapes[shape].name.c_str());
        }

        printf("OK.\n");
    }
};


// Declaração de funções utilizadas para pilha de matrizes de modelagem.
void PushMatrix(glm::mat4 M);
void PopMatrix(glm::mat4& M);

// Declaração de várias funções utilizadas em main().  Essas estão definidas
// logo após a definição de main() neste arquivo.
void BuildTrianglesAndAddToVirtualScene(ObjModel*); // Constrói representação de um ObjModel como malha de triângulos para renderização
void BuildCubeAndAddToVirtualScene(); // Constrói malha de cubo unitário [-1,1]^3 para os blocos das plataformas
void InitSkybox(); // Carrega o Cube Map do Skybox (Aula 21) e cria o VAO cúbico
void LoadSkyboxShaders(); // Carrega os shaders dedicados do Skybox
void DrawSkybox(const glm::mat4& view); // Desenha o Skybox no infinito após a cena opaca
void InitShadowMap(); // Cria FBO e textura de profundidade para sombras projetadas
void LoadShadowShaders(); // Carrega shaders do passe de profundidade (Shadow Mapping)
void RenderShadowPass(GLFWwindow* window, float current_time, const glm::mat4& light_space_matrix); // Passe 1 de sombra
void ComputeNormals(ObjModel* model); // Computa normais de um ObjModel, caso não existam.
void LoadShadersFromFiles(); // Carrega os shaders de vértice e fragmento, criando um programa de GPU
void LoadTextureImage(const char* filename, bool is_srgb = true, bool repeat_s = false); // Função que carrega imagens de textura
void DrawVirtualObject(const char* object_name); // Desenha um objeto armazenado em g_VirtualScene
GLuint LoadShader_Vertex(const char* filename);   // Carrega um vertex shader
GLuint LoadShader_Fragment(const char* filename); // Carrega um fragment shader
void LoadShader(const char* filename, GLuint shader_id); // Função utilizada pelas duas acima
bool SegmentIntersectsBlock(const glm::vec3& start, const glm::vec3& end,
                            const glm::vec3& center);

bool SegmentIntersectsBlock(const glm::vec3& start, const glm::vec3& end,
                            const glm::vec3& center)
{
    const glm::vec3 half_extent(BLOCK_HALF);
    const glm::vec3 bounds_min = center - half_extent;
    const glm::vec3 bounds_max = center + half_extent;
    const glm::vec3 direction = end - start;
    float t_enter = 0.0f;
    float t_exit = 1.0f;

    for (int axis = 0; axis < 3; ++axis)
    {
        if (std::fabs(direction[axis]) < 1e-6f)
        {
            if (start[axis] < bounds_min[axis] || start[axis] > bounds_max[axis])
                return false;
            continue;
        }

        float t1 = (bounds_min[axis] - start[axis]) / direction[axis];
        float t2 = (bounds_max[axis] - start[axis]) / direction[axis];
        if (t1 > t2)
            std::swap(t1, t2);

        t_enter = std::max(t_enter, t1);
        t_exit = std::min(t_exit, t2);
        if (t_enter > t_exit)
            return false;
    }

    return true;
}

GLuint CreateGpuProgram(GLuint vertex_shader_id, GLuint fragment_shader_id); // Cria um programa de GPU
void PrintObjModelInfo(ObjModel*); // Função para debugging

// Funções abaixo renderizam como texto na janela OpenGL informações técnicas
// de depuração (ativadas pela tecla F3). Definidas após main().
void TextRendering_ShowModelViewProjection(GLFWwindow* window, glm::mat4 projection, glm::mat4 view, glm::mat4 model, glm::vec4 p_model);
void TextRendering_ShowEulerAngles(GLFWwindow* window);
void TextRendering_ShowProjection(GLFWwindow* window);
void TextRendering_ShowFramesPerSecond(GLFWwindow* window);
void TextRendering_ShowBallHUD(GLFWwindow* window);

// Funções callback para comunicação com o sistema operacional e interação do
// usuário. Veja mais comentários nas definições das mesmas, abaixo.
void FramebufferSizeCallback(GLFWwindow* window, int width, int height);
void ErrorCallback(int error, const char* description);
void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mode);
void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
void CursorPosCallback(GLFWwindow* window, double xpos, double ypos);
void ScrollCallback(GLFWwindow* window, double xoffset, double yoffset);

void DisplaySampleObjects(glm::mat4 &model);



// Definimos uma estrutura que armazenará dados necessários para renderizar
// cada objeto da cena virtual.
struct SceneObject
{
    std::string  name;        // Nome do objeto
    size_t       first_index; // Índice do primeiro vértice dentro do vetor indices[] definido em BuildTrianglesAndAddToVirtualScene()
    size_t       num_indices; // Número de índices do objeto dentro do vetor indices[] definido em BuildTrianglesAndAddToVirtualScene()
    GLenum       rendering_mode; // Modo de rasterização (GL_TRIANGLES, GL_TRIANGLE_STRIP, etc.)
    GLuint       vertex_array_object_id; // ID do VAO onde estão armazenados os atributos do modelo
    glm::vec3    bbox_min; // Axis-Aligned Bounding Box do objeto
    glm::vec3    bbox_max;
};

// Abaixo definimos variáveis globais utilizadas em várias funções do código.

// A cena virtual é uma lista de objetos nomeados, guardados em um dicionário
// (map).  Veja dentro da função BuildTrianglesAndAddToVirtualScene() como que são incluídos
// objetos dentro da variável g_VirtualScene, e veja na função main() como
// estes são acessados.
std::map<std::string, SceneObject> g_VirtualScene;
const char* g_ExitModelParts[] = {"the_exit", "X", "I", "I.001"};
const size_t g_ExitModelPartCount =
    sizeof(g_ExitModelParts) / sizeof(g_ExitModelParts[0]);

// Pilha que guardará as matrizes de modelagem.
std::stack<glm::mat4>  g_MatrixStack;

// Razão de proporção da janela (largura/altura). Veja função FramebufferSizeCallback().
float g_ScreenRatio = 1.0f;

// Ângulos de Euler que controlam a rotação de um dos cubos da cena virtual
float g_AngleX = 0.0f;
float g_AngleY = 0.0f;
float g_AngleZ = 0.0f;

// "g_LeftMouseButtonPressed = true" se o usuário está com o botão esquerdo do mouse
// pressionado no momento atual. Veja função MouseButtonCallback().
bool g_LeftMouseButtonPressed = false;
bool g_RightMouseButtonPressed = false; // Análogo para botão direito do mouse
bool g_MiddleMouseButtonPressed = false; // Análogo para botão do meio do mouse

// Variáveis que definem a câmera em coordenadas esféricas, controladas pelo
// usuário através do mouse (veja função CursorPosCallback()). A posição
// efetiva da câmera é calculada dentro da função main(), dentro do loop de
// renderização.
float g_CameraTheta = 0.0f; // Ângulo no plano ZX em relação ao eixo Z
float g_CameraPhi = 0.0f;   // Ângulo em relação ao eixo Y
float g_CameraDistance = 3.5f; // Distância da câmera para a origem
const float INTRO_CAMERA_DISTANCE = 8.0f;
const float INTRO_CAMERA_HEIGHT = 2.8f;
const float INTRO_CAMERA_ORBIT_SPEED = 0.30f;
const float INTRO_CAMERA_TRANSITION_DURATION = 0.75f;
bool g_IntroCameraActive = true;
bool g_IntroCameraReturnRequested = false;
bool g_IntroCameraTransitioning = false;
float g_IntroCameraOrbitAngle = 0.0f;
float g_IntroCameraTransitionElapsed = 0.0f;
glm::vec4 g_IntroCameraStartPosition(0.0f, 0.0f, 0.0f, 1.0f);
glm::vec4 g_IntroCameraStartTarget(0.0f, 0.0f, 0.0f, 1.0f);
glm::vec4 g_IntroCameraStartUp(0.0f, 1.0f, 0.0f, 0.0f);
glm::vec4 g_LastCameraPosition(0.0f, 0.0f, 0.0f, 1.0f);
glm::vec4 g_LastCameraTarget(0.0f, 0.0f, 0.0f, 1.0f);
glm::vec4 g_LastCameraUp(0.0f, 1.0f, 0.0f, 0.0f);

enum LossSequencePhase
{
    LOSS_SEQUENCE_INACTIVE,
    LOSS_SEQUENCE_DITHERING,
    LOSS_SEQUENCE_RESPAWN_FALL
};

const float LOSS_DITHER_DURATION = 0.7f;
LossSequencePhase g_LossSequencePhase = LOSS_SEQUENCE_INACTIVE;
float g_LossSequenceElapsed = 0.0f;
float g_BallDitherAmount = 0.0f;

enum VictoryCameraPhase
{
    VICTORY_CAMERA_INACTIVE,
    VICTORY_CAMERA_ZOOM_OUT,
    VICTORY_CAMERA_ORBIT
};

const float VICTORY_CAMERA_DISTANCE = 15.0f;
const float VICTORY_CAMERA_ZOOM_DURATION = 2.0f;
const float VICTORY_CAMERA_ORBIT_DURATION = 1.4f;
const float VICTORY_CAMERA_ZOOM_BOUNCE_DURATION = 0.4f;
const float VICTORY_CAMERA_ZOOM_LEVELS[5] = {15.0f, 12.5f, 15.0f, 12.5f, 15.0f};
const float VICTORY_CAMERA_ORBIT_ANGLE = -3.14159265f / 2.0f;
VictoryCameraPhase g_VictoryCameraPhase = VICTORY_CAMERA_INACTIVE;
float g_VictoryCameraPhaseElapsed = 0.0f;
int g_VictoryCameraOrbitIndex = 0;
float g_VictoryCameraZoomBounceElapsed = 0.0f;
int g_VictoryCameraZoomBounceIndex = 0;
float g_VictoryCameraZoomDistance = VICTORY_CAMERA_DISTANCE;
glm::vec3 g_VictoryBallCenter(0.0f);
glm::vec3 g_VictoryForward(0.0f, 0.0f, -1.0f);
glm::vec3 g_VictoryUp(0.0f, 1.0f, 0.0f);
glm::vec3 g_VictoryRight(1.0f, 0.0f, 0.0f);
glm::vec4 g_VictoryCameraStartPosition(0.0f, 0.0f, 0.0f, 1.0f);
glm::vec4 g_VictoryCameraStartTarget(0.0f, 0.0f, 0.0f, 1.0f);
glm::vec3 g_VictoryCameraStartUp(0.0f, 1.0f, 0.0f);
glm::vec3 g_VictoryOrbitStartOffset(0.0f);
glm::vec3 g_VictoryOrbitStartUp(0.0f, 1.0f, 0.0f);
float g_VictoryCameraStartZoom = VICTORY_CAMERA_DISTANCE;

extern BallState g_Ball;

bool IsIntroCameraAnimating()
{
    return g_IntroCameraActive || g_IntroCameraTransitioning;
}

bool IsLossSequenceActive()
{
    return g_LossSequencePhase != LOSS_SEQUENCE_INACTIVE;
}

void StartVictoryCamera()
{
    g_VictoryCameraPhase = VICTORY_CAMERA_ZOOM_OUT;
    g_VictoryCameraPhaseElapsed = 0.0f;
    g_VictoryCameraOrbitIndex = 0;
    g_VictoryCameraZoomBounceElapsed = 0.0f;
    g_VictoryCameraZoomBounceIndex = 0;
    g_VictoryCameraZoomDistance = VICTORY_CAMERA_DISTANCE;
    g_VictoryBallCenter = glm::vec3(g_Ball.position_world);

    g_VictoryForward = glm::normalize(glm::vec3(g_Ball.forward));
    g_VictoryUp = glm::normalize(glm::vec3(g_Ball.up));
    g_VictoryRight = glm::normalize(glm::cross(g_VictoryForward, g_VictoryUp));
    g_VictoryUp = glm::normalize(glm::cross(g_VictoryRight, g_VictoryForward));

    g_VictoryCameraStartPosition = g_LastCameraPosition;
    g_VictoryCameraStartTarget = g_LastCameraTarget;
    g_VictoryCameraStartUp = glm::vec3(g_LastCameraUp);
    g_VictoryCameraStartZoom = g_CameraDistance;
}

void ApplyVictoryCamera(
    float dt,
    glm::vec4& camera_position,
    glm::vec4& camera_view_vector,
    glm::vec4& camera_up_vector,
    float& camera_zoom_distance)
{
    if (g_VictoryCameraPhase == VICTORY_CAMERA_INACTIVE)
        return;

    glm::vec3 overhead_position =
        g_VictoryBallCenter + VICTORY_CAMERA_DISTANCE * g_VictoryUp;

    if (g_VictoryCameraPhase == VICTORY_CAMERA_ZOOM_OUT)
    {
        g_VictoryCameraPhaseElapsed += dt;
        float t = std::min(
            1.0f,
            g_VictoryCameraPhaseElapsed / VICTORY_CAMERA_ZOOM_DURATION);
        float eased_t = t * t * (3.0f - 2.0f * t);
        glm::vec3 position = glm::mix(
            glm::vec3(g_VictoryCameraStartPosition),
            overhead_position,
            eased_t);
        glm::vec3 target = glm::mix(
            glm::vec3(g_VictoryCameraStartTarget),
            g_VictoryBallCenter,
            eased_t);
        glm::vec3 up = glm::mix(
            g_VictoryCameraStartUp,
            g_VictoryForward,
            eased_t);
        if (glm::length(up) > 1e-6f)
            up = glm::normalize(up);
        else
            up = g_VictoryForward;

        camera_position = glm::vec4(position, 1.0f);
        camera_view_vector = glm::vec4(target - position, 0.0f);
        camera_up_vector = glm::vec4(up, 0.0f);
        camera_zoom_distance = glm::mix(
            g_VictoryCameraStartZoom,
            VICTORY_CAMERA_DISTANCE,
            eased_t);

        if (t >= 1.0f)
        {
            g_VictoryCameraPhase = VICTORY_CAMERA_ORBIT;
            g_VictoryCameraPhaseElapsed = 0.0f;
            g_VictoryOrbitStartOffset = VICTORY_CAMERA_DISTANCE * g_VictoryUp;
            g_VictoryOrbitStartUp = g_VictoryForward;
        }
        return;
    }

    if (g_VictoryCameraPhase == VICTORY_CAMERA_ORBIT)
    {
        g_VictoryCameraPhaseElapsed += dt;
        g_VictoryCameraZoomBounceElapsed += dt;
        float zoom_t = std::min(
            1.0f,
            g_VictoryCameraZoomBounceElapsed / VICTORY_CAMERA_ZOOM_BOUNCE_DURATION);
        float eased_zoom_t = zoom_t * zoom_t * (3.0f - 2.0f * zoom_t);
        g_VictoryCameraZoomDistance = glm::mix(
            VICTORY_CAMERA_ZOOM_LEVELS[g_VictoryCameraZoomBounceIndex],
            VICTORY_CAMERA_ZOOM_LEVELS[g_VictoryCameraZoomBounceIndex + 1],
            eased_zoom_t);
        if (zoom_t >= 1.0f)
        {
            g_VictoryCameraZoomBounceIndex =
                (g_VictoryCameraZoomBounceIndex + 1) % 4;
            g_VictoryCameraZoomBounceElapsed = 0.0f;
        }

        float t = std::min(
            1.0f,
            g_VictoryCameraPhaseElapsed / VICTORY_CAMERA_ORBIT_DURATION);
        float eased_t = t * t * (3.0f - 2.0f * t);
        glm::vec3 axis;
        switch (g_VictoryCameraOrbitIndex % 3)
        {
            case 0: axis = g_VictoryForward; break;
            case 1: axis = g_VictoryUp; break;
            default: axis = g_VictoryRight; break;
        }

        glm::mat4 rotation = Matrix_Rotate(
            VICTORY_CAMERA_ORBIT_ANGLE * eased_t,
            glm::vec4(axis, 0.0f));
        glm::vec3 rotated_offset = glm::vec3(
            rotation * glm::vec4(g_VictoryOrbitStartOffset, 0.0f));
        glm::vec3 offset =
            glm::normalize(rotated_offset) * g_VictoryCameraZoomDistance;
        glm::vec3 up = glm::vec3(
            rotation * glm::vec4(g_VictoryOrbitStartUp, 0.0f));
        glm::vec3 position = g_VictoryBallCenter + offset;

        camera_position = glm::vec4(position, 1.0f);
        camera_view_vector = glm::vec4(g_VictoryBallCenter - position, 0.0f);
        camera_up_vector = glm::vec4(glm::normalize(up), 0.0f);
        camera_zoom_distance = g_VictoryCameraZoomDistance;

        if (t >= 1.0f)
        {
            g_VictoryOrbitStartOffset = offset;
            g_VictoryOrbitStartUp = glm::normalize(up);
            ++g_VictoryCameraOrbitIndex;
            g_VictoryCameraPhaseElapsed = 0.0f;
            if (g_VictoryCameraOrbitIndex == 6)
            {
                g_VictoryCameraOrbitIndex = 0;
                glm::vec3 orbit_overhead_position =
                    g_VictoryBallCenter + g_VictoryCameraZoomDistance * g_VictoryUp;
                g_VictoryOrbitStartOffset =
                    g_VictoryCameraZoomDistance * g_VictoryUp;
                g_VictoryOrbitStartUp = g_VictoryForward;
                camera_position = glm::vec4(orbit_overhead_position, 1.0f);
                camera_view_vector = glm::vec4(
                    g_VictoryBallCenter - orbit_overhead_position, 0.0f);
                camera_up_vector = glm::vec4(g_VictoryForward, 0.0f);
            }
        }
        return;
    }
}

// Variáveis que controlam rotação do antebraço
float g_ForearmAngleZ = 0.0f;
float g_ForearmAngleX = 0.0f;

// Variáveis que controlam translação do torso
float g_TorsoPositionX = 0.0f;
float g_TorsoPositionY = 0.0f;

// Variável que controla o tipo de projeção utilizada: perspectiva ou ortográfica.
bool g_UsePerspectiveProjection = true;

// Variáveis de controle da HUD de jogador (F2), ajuda de controles (H) e overlay técnico de debug (F3).
bool g_ShowHud = true;
bool g_ShowControlsHelp = false;
bool g_ShowDebugOverlay = false;
bool g_ShowInfoText = false; // Espelha g_ShowDebugOverlay para compatibilidade com helpers do template

// Variáveis que definem um programa de GPU (shaders). Veja função LoadShadersFromFiles().
GLuint g_GpuProgramID = 0;
GLint g_model_uniform;
GLint g_view_uniform;
GLint g_projection_uniform;
GLint g_object_id_uniform;
GLint g_bbox_min_uniform;
GLint g_bbox_max_uniform;
GLint g_num_flash_lights_uniform = -1;
GLint g_flash_light_pos_uniform = -1;
GLint g_flash_light_color_uniform = -1;
GLint g_flash_light_intensity_uniform = -1;
GLint g_ball_glow_color_uniform = -1;
GLint g_ball_glow_intensity_uniform = -1;
GLint g_block_dither_enabled_uniform = -1;
GLint g_ball_dither_amount_uniform = -1;

// Fontes de luz pontuais temporárias disparadas na coleta de itens (SPEC.md / Aula 17-18)
const int MAX_FLASH_LIGHTS = 4;
struct CollectionFlashLight
{
    glm::vec4 position;
    glm::vec3 color;
    float timer;
    float duration;
    float peak_intensity;
};
std::vector<CollectionFlashLight> g_FlashLights;
glm::vec3 g_BallGlowColor(1.0f, 0.90f, 0.35f);
float g_BallGlowTimer = 0.0f;
float g_BallGlowDuration = 0.65f;

// Número de texturas carregadas pela função LoadTextureImage()
GLuint g_NumLoadedTextures = 0;

// Recursos do Skybox (Cube Map, unidade de textura 13)
const GLuint SKYBOX_TEXTURE_UNIT = 13;
GLuint g_SkyboxProgramID = 0;
GLint  g_skybox_view_uniform = -1;
GLint  g_skybox_projection_uniform = -1;
GLuint g_SkyboxVAO = 0;
GLuint g_SkyboxCubeMapID = 0;

// Recursos do Shadow Mapping (FBO + depth texture na unidade 14)
const GLuint  SHADOW_TEXTURE_UNIT = 14;
const GLsizei SHADOW_MAP_SIZE = 2048;
GLuint g_ShadowFBO = 0;
GLuint g_ShadowDepthMap = 0;
GLuint g_ShadowProgramID = 0;
GLint  g_shadow_light_space_uniform = -1;
GLint  g_shadow_model_uniform = -1;
GLint  g_shadow_ball_dither_amount_uniform = -1;
GLint  g_light_space_uniform = -1;

// Estado global da bola, do nível, da HUD e controles de movimentação/câmera
BallState  g_Ball;
GameState  g_Game;
HudState   g_Hud;
CameraMode g_CameraMode   = CAMERA_THIRD_PERSON;
bool       g_KeyWPressed  = false;
bool       g_KeySPressed  = false;
// Variáveis para debug
bool displaySamples = false;


int main(int argc, char* argv[])
{
    // Inicializamos a biblioteca GLFW, utilizada para criar uma janela do
    // sistema operacional, onde poderemos renderizar com OpenGL.
    int success = glfwInit();
    if (!success)
    {
        fprintf(stderr, "ERROR: glfwInit() failed.\n");
        std::exit(EXIT_FAILURE);
    }

    // Definimos o callback para impressão de erros da GLFW no terminal
    glfwSetErrorCallback(ErrorCallback);

    // Pedimos para utilizar OpenGL versão 3.3 (ou superior)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);

    #ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    #endif

    // Pedimos para utilizar o perfil "core", isto é, utilizaremos somente as
    // funções modernas de OpenGL.
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    // Criamos uma janela do sistema operacional, com 800 colunas e 600 linhas
    // de pixels, e com título "INF01047 ...".
    GLFWwindow* window;
    window = glfwCreateWindow(800, 600, "INF01047 - Kula World - Gabriel Taffarel (00297549) & Pedro Fantin (00228481)", NULL, NULL);
    if (!window)
    {
        glfwTerminate();
        fprintf(stderr, "ERROR: glfwCreateWindow() failed.\n");
        std::exit(EXIT_FAILURE);
    }

    // Definimos a função de callback que será chamada sempre que o usuário
    // pressionar alguma tecla do teclado ...
    glfwSetKeyCallback(window, KeyCallback);
    // ... ou clicar os botões do mouse ...
    glfwSetMouseButtonCallback(window, MouseButtonCallback);
    // ... ou movimentar o cursor do mouse em cima da janela ...
    glfwSetCursorPosCallback(window, CursorPosCallback);
    // ... ou rolar a "rodinha" do mouse.
    glfwSetScrollCallback(window, ScrollCallback);

    // Indicamos que as chamadas OpenGL deverão renderizar nesta janela
    glfwMakeContextCurrent(window);

    // Carregamento de todas funções definidas por OpenGL 3.3, utilizando a
    // biblioteca GLAD.
    gladLoadGLLoader((GLADloadproc) glfwGetProcAddress);

    // Definimos a função de callback que será chamada sempre que a janela for
    // redimensionada, por consequência alterando o tamanho do "framebuffer"
    // (região de memória onde são armazenados os pixels da imagem).
    glfwSetFramebufferSizeCallback(window, FramebufferSizeCallback);
    FramebufferSizeCallback(window, 800, 600); // Forçamos a chamada do callback acima, para definir g_ScreenRatio.

    // Imprimimos no terminal informações sobre a GPU do sistema
    const GLubyte *vendor      = glGetString(GL_VENDOR);
    const GLubyte *renderer    = glGetString(GL_RENDERER);
    const GLubyte *glversion   = glGetString(GL_VERSION);
    const GLubyte *glslversion = glGetString(GL_SHADING_LANGUAGE_VERSION);

    printf("GPU: %s, %s, OpenGL %s, GLSL %s\n", vendor, renderer, glversion, glslversion);

    // Carregamos os shaders de vértices e de fragmentos que serão utilizados
    // para renderização. Veja slides 180-200 do documento Aula_03_Rendering_Pipeline_Grafico.pdf.
    //
    LoadShadersFromFiles();

    // Carregamos as texturas (sRGB para albedo/difusa; linear para normal/roughness)
    LoadTextureImage("../../data/texture/red_brick_diff_1k.jpg", true);             // TextureImage0
    LoadTextureImage("../../data/texture/rocky_terrain_02_diff_1k.jpg", true);      // TextureImage1
    LoadTextureImage("../../data/texture/coin_diff_1k.png", true);                  // TextureImage2
    LoadTextureImage("../../data/texture/key_diff_1k.png", true);                   // TextureImage3
    LoadTextureImage("../../data/texture/RoadLines021A_1K-PNG_NormalGL.png", false);  // TextureImage4
    LoadTextureImage("../../data/texture/ball_tex.png", true, true);                  // TextureImage5
    LoadTextureImage("../../data/texture/RoadLines021A.png", true);                 // TextureImage6
    LoadTextureImage("../../data/texture/banana_diff_1k.png", true);                // TextureImage7
    LoadTextureImage("../../data/texture/Metal055A_1K-JPG_Roughness.jpg", false);   // TextureImage8
    LoadTextureImage("../../data/texture/spikes_diff_1k.jpeg", true);               // TextureImage9
    LoadTextureImage("../../data/texture/Ground097_1K-PNG_Color.png", true);        // TextureImage10
    LoadTextureImage("../../data/texture/Ground097_1K-PNG_NormalGL.png", false);    // TextureImage11
    LoadTextureImage("../../data/texture/Ground097_1K-PNG_Roughness.png", false);   // TextureImage12

    // Construímos a representação de objetos geométricos através de malhas de triângulos
    ObjModel spheremodel("../../data/obj/sphere.obj");
    ComputeNormals(&spheremodel);
    BuildTrianglesAndAddToVirtualScene(&spheremodel);

    ObjModel bunnymodel("../../data/obj/bunny.obj");
    ComputeNormals(&bunnymodel);
    BuildTrianglesAndAddToVirtualScene(&bunnymodel);

    ObjModel planemodel("../../data/obj/plane.obj");
    ComputeNormals(&planemodel);
    BuildTrianglesAndAddToVirtualScene(&planemodel);

    // Construímos a malha cúbica chanfrada "the_cube"
    BuildCubeAndAddToVirtualScene();

    // Inicializamos os blocos do nível, itens interativos e estado inicial da bola
    InitLevelBlocks();
    InitLevelItems(g_Game, false);
    ResetBallState(g_Ball);

    ObjModel exitmodel("../../data/obj/exit.obj");
    ComputeNormals(&exitmodel);
    BuildTrianglesAndAddToVirtualScene(&exitmodel);

    ObjModel coinmodel("../../data/obj/coin.obj");
    ComputeNormals(&coinmodel);
    BuildTrianglesAndAddToVirtualScene(&coinmodel);

    ObjModel keymodel("../../data/obj/key.obj");
    ComputeNormals(&keymodel);
    BuildTrianglesAndAddToVirtualScene(&keymodel);

    ObjModel bananamodel("../../data/obj/banana.obj");
    ComputeNormals(&bananamodel);
    BuildTrianglesAndAddToVirtualScene(&bananamodel);

    ObjModel blockmodel("../../data/obj/block.obj");
    ComputeNormals(&blockmodel);
    BuildTrianglesAndAddToVirtualScene(&blockmodel);

    ObjModel spikesmodel("../../data/obj/spikes.obj");
    ComputeNormals(&spikesmodel);
    BuildTrianglesAndAddToVirtualScene(&spikesmodel);

    if ( argc > 1 )
    {
        ObjModel model(argv[1]);
        BuildTrianglesAndAddToVirtualScene(&model);
    }

    // Inicializamos o Skybox (Cube Map, Aula 21), Shadow Map FBO, texto e HUD 2D ortográfica.
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    InitSkybox();
    InitShadowMap();
    TextRendering_Init();
    Hud_Init();
    Hud_ResetAnimations(g_Hud);

    // Habilitamos o Z-buffer. Veja slides 104-116 do documento Aula_09_Projecoes.pdf.
    glEnable(GL_DEPTH_TEST);

    // Habilitamos o Backface Culling. Veja slides 8-13 do documento Aula_02_Fundamentos_Matematicos.pdf, slides 23-34 do documento Aula_13_Clipping_and_Culling.pdf e slides 112-123 do documento Aula_14_Laboratorio_3_Revisao.pdf.
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    float prev_time = (float)glfwGetTime();

    // Ficamos em um loop infinito, renderizando, até que o usuário feche a janela
    while (!glfwWindowShouldClose(window))
    {
        // Calculamos o passo de tempo (Delta t) para animações e física independentes de FPS
        float current_time = (float)glfwGetTime();
        float dt = current_time - prev_time;
        prev_time = current_time;

        if (g_IntroCameraActive && g_IntroCameraReturnRequested)
        {
            g_Game.status_message.clear();
            g_Game.status_timer = 0.0f;
            g_IntroCameraActive = false;
            g_IntroCameraTransitioning = true;
            g_IntroCameraTransitionElapsed = 0.0f;
            g_IntroCameraStartPosition = g_LastCameraPosition;
            g_IntroCameraStartTarget = g_LastCameraTarget;
            g_IntroCameraStartUp = g_LastCameraUp;
            g_CameraMode = CAMERA_THIRD_PERSON;
            g_Ball.cam_orbit_quadrant = 0;
        }
        g_IntroCameraReturnRequested = false;

        const bool gameplay_movement_enabled =
            !IsIntroCameraAnimating() && !IsLossSequenceActive();

        if (g_IntroCameraActive)
        {
            g_IntroCameraOrbitAngle = std::fmod(
                g_IntroCameraOrbitAngle + dt * INTRO_CAMERA_ORBIT_SPEED,
                2.0f * 3.14159265f);
        }
        if (g_IntroCameraTransitioning)
        {
            g_IntroCameraTransitionElapsed = std::min(
                INTRO_CAMERA_TRANSITION_DURATION,
                g_IntroCameraTransitionElapsed + dt);
        }

        // Avanço e recuo discretos por pressionamento de tecla.
        bool key_w_down = gameplay_movement_enabled &&
                          ((glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
                       || (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS));
        bool key_w_pressed = key_w_down && !g_KeyWPressed;
        g_KeyWPressed = key_w_down;
        bool key_s_down = gameplay_movement_enabled &&
                          ((glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
                       || (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS));
        bool key_s_pressed = key_s_down && !g_KeySPressed;
        g_KeySPressed = key_s_down;

        // Atualizamos a física de rolamento, salto Bézier, deformação (squish) e gravidade dinâmica
        glm::vec4 prev_ball_pos = g_Ball.position_world;
        if (gameplay_movement_enabled)
        {
            if (!g_Game.is_dead && !g_Game.level_completed)
            {
                UpdateBallPhysics(g_Ball, dt, key_w_pressed, key_s_pressed, key_w_down, key_s_down);
            }

            // Atualizamos temporizador e testes de intersecção com moedas, chaves, bananas, espinhos e saída
            UpdateLevelGameplay(g_Game, g_Ball, prev_ball_pos, dt);
        }

        if (g_LossSequencePhase == LOSS_SEQUENCE_INACTIVE && g_Game.is_dead)
        {
            g_LossSequencePhase = LOSS_SEQUENCE_DITHERING;
            g_LossSequenceElapsed = 0.0f;
            g_BallDitherAmount = 0.0f;
            g_Game.status_message.clear();
            g_Game.status_timer = 0.0f;
            g_LeftMouseButtonPressed = false;
            g_RightMouseButtonPressed = false;
            g_MiddleMouseButtonPressed = false;
        }

        if (g_LossSequencePhase == LOSS_SEQUENCE_DITHERING)
        {
            g_LossSequenceElapsed += dt;
            g_BallDitherAmount = std::min(
                1.0f, g_LossSequenceElapsed / LOSS_DITHER_DURATION);
            if (g_LossSequenceElapsed >= LOSS_DITHER_DURATION)
            {
                ResetBallState(g_Ball);
                InitLevelItems(g_Game, true);
                g_Ball.current_block = {0, 2, 0};
                g_Ball.position_world =
                    BlockCenterWorld(g_Ball.current_block) +
                    (BLOCK_HALF + BALL_RADIUS) * g_Ball.up;
                g_Ball.is_falling = true;
                // Offset the fall-step threshold so landing matches the platform height.
                g_Ball.fall_distance = -BLOCK_HALF;
                g_LossSequencePhase = LOSS_SEQUENCE_RESPAWN_FALL;
                g_LossSequenceElapsed = 0.0f;
                g_BallDitherAmount = 0.0f;
            }
        }
        else if (g_LossSequencePhase == LOSS_SEQUENCE_RESPAWN_FALL)
        {
            UpdateBallPhysics(g_Ball, dt, false, false, false, false);
            if (!g_Ball.is_falling)
            {
                g_LossSequencePhase = LOSS_SEQUENCE_INACTIVE;
                g_LossSequenceElapsed = 0.0f;
            }
        }

        if (g_Game.level_completed &&
            g_VictoryCameraPhase == VICTORY_CAMERA_INACTIVE)
        {
            StartVictoryCamera();
        }

        // Consome eventos de coleta para disparar luzes pontuais coloridas, brilho na bola e pulsos na HUD
        for (const CollectEvent& ev : g_Game.recent_events)
        {
            CollectionFlashLight fl;
            fl.position = ev.position_world;
            fl.color = ev.color;
            fl.duration = (ev.type == OBJ_KEY || ev.type == OBJ_EXIT) ? 0.95f : 0.70f;
            fl.timer = fl.duration;
            fl.peak_intensity = (ev.type == OBJ_KEY || ev.type == OBJ_EXIT) ? 3.4f : 2.6f;
            if ((int)g_FlashLights.size() >= MAX_FLASH_LIGHTS)
                g_FlashLights.erase(g_FlashLights.begin());
            g_FlashLights.push_back(fl);

            g_BallGlowColor = ev.color;
            g_BallGlowDuration = fl.duration;
            g_BallGlowTimer = fl.duration;

            Hud_TriggerScorePop(g_Hud);
            if (ev.type == OBJ_KEY)
                Hud_TriggerKeyPop(g_Hud);
            else if (ev.type == OBJ_BANANA)
                Hud_TriggerBonusPop(g_Hud);
        }
        g_Game.recent_events.clear();

        // Sincroniza estado desacoplado e temporizadores de animação da HUD de jogador
        Hud_Update(g_Hud, dt);
        g_Hud.score           = g_Game.score;
        g_Hud.target_score    = std::max(g_Game.target_score, g_Game.best_score);
        g_Hud.time_remaining  = g_Game.time_remaining;
        g_Hud.max_time        = g_Game.max_time;
        g_Hud.keys_collected  = g_Game.keys_collected;
        g_Hud.total_keys      = g_Game.total_keys;
        g_Hud.coins_collected = g_Game.coins_collected;
        g_Hud.total_coins     = g_Game.total_coins;
        g_Hud.bonus_collected = g_Game.bonus_collected;
        g_Hud.exit_unlocked   = AreAllKeysCollected(g_Game);
        g_Hud.level_completed = g_Game.level_completed;
        g_Hud.is_dead         = g_Game.is_dead;
        g_Hud.time_out        = g_Game.time_out;
        g_Hud.status_message  = g_Game.status_message;
        g_Hud.status_timer    = g_Game.status_timer;

        // Atualiza decaimento temporal dos brilhos de coleta baseado em Delta t (Aula 24)
        for (size_t i = 0; i < g_FlashLights.size(); )
        {
            g_FlashLights[i].timer -= dt;
            if (g_FlashLights[i].timer <= 0.0f)
                g_FlashLights.erase(g_FlashLights.begin() + i);
            else
                ++i;
        }
        if (g_BallGlowTimer > 0.0f)
            g_BallGlowTimer = std::max(0.0f, g_BallGlowTimer - dt);

        // Aqui executamos as operações de renderização

        // Passe 1 (Shadow Mapping): renderizamos bola e itens (exceto plataformas) no depth map da luz principal
        glm::vec4 main_light_dir = glm::vec4(0.65f, 1.0f, 0.55f, 0.0f);
        main_light_dir = main_light_dir / norm(main_light_dir);
        glm::vec4 level_center(2.0f, 2.0f, -9.0f, 1.0f);
        glm::vec4 light_pos = level_center + 24.0f * main_light_dir;
        glm::mat4 light_view = Matrix_Camera_View(light_pos, level_center - light_pos, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
        glm::mat4 light_proj = Matrix_Orthographic(-18.0f, 18.0f, -18.0f, 18.0f, -1.0f, -55.0f);
        glm::mat4 light_space_matrix = light_proj * light_view;
        RenderShadowPass(window, current_time, light_space_matrix);

        // Definimos a cor do "fundo" do framebuffer (fallback antes do Skybox)
        //           R     G     B     A
        glClearColor(0.32f, 0.56f, 0.85f, 1.0f);

        // "Pintamos" todos os pixels do framebuffer com a cor definida acima,
        // e também resetamos todos os pixels do Z-buffer (depth buffer).
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // Pedimos para a GPU utilizar o programa de GPU criado acima (contendo
        // os shaders de vértice e fragmentos).
        glUseProgram(g_GpuProgramID);
        glUniformMatrix4fv(g_light_space_uniform, 1, GL_FALSE, glm::value_ptr(light_space_matrix));
        glActiveTexture(GL_TEXTURE0 + SHADOW_TEXTURE_UNIT);
        glBindTexture(GL_TEXTURE_2D, g_ShadowDepthMap);

        // Definição dos parâmetros da câmera conforme o modo selecionado (tecla C)
        glm::vec4 camera_position_c;
        glm::vec4 camera_view_vector;
        glm::vec4 camera_up_vector;

        if (g_CameraMode == CAMERA_THIRD_PERSON)
        {
            // Câmera em 3ª pessoa seguindo a bola e alinhada ao vetor de gravidade dinâmico (-cam_up)
            glm::vec4 camera_lookat_l = g_Ball.position_world
                                      + 0.35f * g_Ball.cam_up
                                      + 0.40f * g_Ball.cam_forward;
            camera_position_c  = g_Ball.position_world
                               - 3.10f * g_Ball.cam_forward
                               + 1.55f * g_Ball.cam_up;
            camera_view_vector = camera_lookat_l - camera_position_c;
            camera_up_vector   = g_Ball.cam_up;
        }
        else if (g_CameraMode == CAMERA_FIRST_PERSON)
        {
            // Câmera em 1ª pessoa posicionada na frente/topo da bola
            camera_position_c  = g_Ball.position_world
                               + (BALL_RADIUS * 0.85f) * g_Ball.cam_up
                               + (BALL_RADIUS * 0.55f) * g_Ball.cam_forward;
            camera_view_vector = g_Ball.cam_forward - 0.18f * g_Ball.cam_up;
            camera_up_vector   = g_Ball.cam_up;
        }
        else
        {
            // Câmera orbital livre controlada pelo mouse ao redor da bola
            float r = g_CameraDistance;
            float y = r*sin(g_CameraPhi);
            float z = r*cos(g_CameraPhi)*cos(g_CameraTheta);
            float x = r*cos(g_CameraPhi)*sin(g_CameraTheta);

            glm::vec4 camera_lookat_l = g_Ball.position_world;
            camera_position_c  = camera_lookat_l + glm::vec4(x, y, z, 0.0f);
            camera_view_vector = camera_lookat_l - camera_position_c;
            camera_up_vector   = glm::vec4(0.0f, 1.0f, 0.0f, 0.0f);
        }

        glm::vec4 default_camera_position = camera_position_c;
        glm::vec4 default_camera_target = camera_position_c + camera_view_vector;
        glm::vec4 default_camera_up = camera_up_vector;
        float camera_zoom_distance = g_CameraDistance;

        if (g_IntroCameraActive)
        {
            glm::vec4 intro_target = default_camera_target;
            camera_position_c = intro_target + glm::vec4(
                INTRO_CAMERA_DISTANCE * std::cos(g_IntroCameraOrbitAngle),
                INTRO_CAMERA_HEIGHT,
                INTRO_CAMERA_DISTANCE * std::sin(g_IntroCameraOrbitAngle),
                0.0f);
            camera_view_vector = intro_target - camera_position_c;
            camera_up_vector = glm::vec4(0.0f, 1.0f, 0.0f, 0.0f);
            camera_zoom_distance = INTRO_CAMERA_DISTANCE;
        }
        else if (g_IntroCameraTransitioning)
        {
            float t = std::min(
                1.0f,
                g_IntroCameraTransitionElapsed / INTRO_CAMERA_TRANSITION_DURATION);
            float eased_t = t * t * (3.0f - 2.0f * t);
            camera_position_c = glm::mix(
                g_IntroCameraStartPosition, default_camera_position, eased_t);
            glm::vec4 camera_target = glm::mix(
                g_IntroCameraStartTarget, default_camera_target, eased_t);
            glm::vec3 camera_up = glm::mix(
                glm::vec3(g_IntroCameraStartUp),
                glm::vec3(default_camera_up),
                eased_t);
            if (glm::length(camera_up) > 1e-6f)
                camera_up = glm::normalize(camera_up);
            else
                camera_up = glm::vec3(default_camera_up);
            camera_up_vector = glm::vec4(camera_up, 0.0f);
            camera_view_vector = camera_target - camera_position_c;
            camera_zoom_distance = glm::mix(
                INTRO_CAMERA_DISTANCE, g_CameraDistance, eased_t);

            if (t >= 1.0f)
                g_IntroCameraTransitioning = false;
        }

        ApplyVictoryCamera(
            dt,
            camera_position_c,
            camera_view_vector,
            camera_up_vector,
            camera_zoom_distance);

        g_LastCameraPosition = camera_position_c;
        g_LastCameraTarget = camera_position_c + camera_view_vector;
        g_LastCameraUp = camera_up_vector;

        // Computamos a matriz "View" utilizando os parâmetros da câmera para
        // definir o sistema de coordenadas da câmera.  Veja slides 2-14, 184-190 e 236-242 do documento Aula_08_Sistemas_de_Coordenadas.pdf.
        glm::mat4 view = Matrix_Camera_View(camera_position_c, camera_view_vector, camera_up_vector);

        // Agora computamos a matriz de Projeção.
        glm::mat4 projection;

        // Note que, no sistema de coordenadas da câmera, os planos near e far
        // estão no sentido negativo! Veja slides 176-204 do documento Aula_09_Projecoes.pdf.
        float nearplane = -0.1f;  // Posição do "near plane"
        float farplane  = -60.0f; // Posição do "far plane" suficiente para enxergar todo o nível

        if (g_UsePerspectiveProjection)
        {
            // Projeção Perspectiva.
            // Para definição do field of view (FOV), veja slides 205-215 do documento Aula_09_Projecoes.pdf.
            float field_of_view = 3.141592 / 3.0f;
            projection = Matrix_Perspective(field_of_view, g_ScreenRatio, nearplane, farplane);
        }
        else
        {
            // Projeção Ortográfica.
            // Para definição dos valores l, r, b, t ("left", "right", "bottom", "top"),
            // PARA PROJEÇÃO ORTOGRÁFICA veja slides 219-224 do documento Aula_09_Projecoes.pdf.
            // Para simular um "zoom" ortográfico, computamos o valor de "t"
            // utilizando a variável g_CameraDistance.
            float t = 1.5f*camera_zoom_distance/2.5f;
            float b = -t;
            float r = t*g_ScreenRatio;
            float l = -r;
            projection = Matrix_Orthographic(l, r, b, t, nearplane, farplane);
        }

        glm::mat4 model = Matrix_Identity(); // Transformação identidade de modelagem

        // Enviamos as matrizes "view" e "projection" para a placa de vídeo
        // (GPU). Veja o arquivo "shader_vertex.glsl", onde estas são
        // efetivamente aplicadas em todos os pontos.
        glUniformMatrix4fv(g_view_uniform       , 1 , GL_FALSE , glm::value_ptr(view));
        glUniformMatrix4fv(g_projection_uniform , 1 , GL_FALSE , glm::value_ptr(projection));

        // Enviamos as luzes pontuais temporárias de coleta e o brilho da bola
        glm::vec4 flash_pos[MAX_FLASH_LIGHTS];
        glm::vec3 flash_col[MAX_FLASH_LIGHTS];
        float     flash_int[MAX_FLASH_LIGHTS];
        int active_flashes = (int)std::min(g_FlashLights.size(), (size_t)MAX_FLASH_LIGHTS);
        for (int i = 0; i < active_flashes; ++i)
        {
            float t_norm = g_FlashLights[i].timer / std::max(g_FlashLights[i].duration, 1e-4f);
            flash_pos[i] = g_FlashLights[i].position;
            flash_col[i] = g_FlashLights[i].color;
            flash_int[i] = g_FlashLights[i].peak_intensity * (t_norm * t_norm);
        }
        glUniform1i(g_num_flash_lights_uniform, active_flashes);
        if (active_flashes > 0)
        {
            glUniform4fv(g_flash_light_pos_uniform, active_flashes, glm::value_ptr(flash_pos[0]));
            glUniform3fv(g_flash_light_color_uniform, active_flashes, glm::value_ptr(flash_col[0]));
            glUniform1fv(g_flash_light_intensity_uniform, active_flashes, flash_int);
        }
        float glow_t = (g_BallGlowDuration > 1e-4f) ? (g_BallGlowTimer / g_BallGlowDuration) : 0.0f;
        glUniform3fv(g_ball_glow_color_uniform, 1, glm::value_ptr(g_BallGlowColor));
        glUniform1f(g_ball_glow_intensity_uniform, glow_t * glow_t);

        glm::mat4 ball_model = GetBallModelMatrix(g_Ball);
        glm::vec4 ball_center = ball_model * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        float ball_bound_radius = BALL_RADIUS *
            std::max(g_Ball.squish_normal_scale, g_Ball.squish_tangent_scale);
        bool ball_is_rendered =
            g_CameraMode != CAMERA_FIRST_PERSON ||
            g_VictoryCameraPhase != VICTORY_CAMERA_INACTIVE;
        glm::vec3 camera_position_world(camera_position_c);
        glm::vec3 ball_center_world(ball_center);
        glm::vec3 camera_to_ball = ball_center_world - camera_position_world;
        float camera_to_ball_distance = glm::length(camera_to_ball);
        glm::vec3 ball_ray_origin = camera_position_world;
        glm::vec3 ball_front_center = camera_position_world;
        bool ball_is_in_front_of_camera = false;
        if (g_UsePerspectiveProjection && camera_to_ball_distance > ball_bound_radius)
        {
            glm::vec3 ray_direction = camera_to_ball / camera_to_ball_distance;
            ball_front_center = ball_center_world - ray_direction * ball_bound_radius;
            ball_is_in_front_of_camera = true;
        }
        else if (!g_UsePerspectiveProjection)
        {
            glm::vec3 ray_direction = glm::normalize(glm::vec3(camera_view_vector));
            float ball_depth = glm::dot(camera_to_ball, ray_direction);
            if (ball_depth > ball_bound_radius)
            {
                ball_ray_origin = ball_center_world - ball_depth * ray_direction;
                ball_front_center = ball_center_world - ball_bound_radius * ray_direction;
                ball_is_in_front_of_camera = true;
            }
        }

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

        // Desenhamos todos os blocos 3D chanfrados das plataformas do nível
        for (const GridCoord& blk : GetLevelBlocks())
        {
            glm::vec4 center = BlockCenterWorld(blk);
            model = Matrix_Translate(center.x, center.y, center.z);
            glUniformMatrix4fv(g_model_uniform, 1, GL_FALSE, glm::value_ptr(model));
            glUniform1i(g_object_id_uniform, BLOCK);
            bool block_occludes_ball =
                g_VictoryCameraPhase == VICTORY_CAMERA_INACTIVE &&
                ball_is_rendered && ball_is_in_front_of_camera &&
                SegmentIntersectsBlock(
                    ball_ray_origin, ball_front_center, glm::vec3(center));
            glUniform1i(g_block_dither_enabled_uniform, block_occludes_ball ? 1 : 0);
            DrawVirtualObject("the_cube");
        }
        glUniform1i(g_block_dither_enabled_uniform, 0);

        // Desenhamos a bola com sua matriz composta (Translação * Squish * Escala * Rolamento)
        if (g_CameraMode != CAMERA_FIRST_PERSON ||
            g_VictoryCameraPhase != VICTORY_CAMERA_INACTIVE)
        {
            model = ball_model;
            glUniformMatrix4fv(g_model_uniform, 1 , GL_FALSE , glm::value_ptr(model));
            glUniform1i(g_object_id_uniform, SPHERE);
            glUniform1f(g_ball_dither_amount_uniform, g_BallDitherAmount);
            DrawVirtualObject("the_sphere");
        }

        // Desenhamos todas as instâncias de moedas, chaves, frutas bônus (banana), espinhos e saída
        bool exit_unlocked = AreAllKeysCollected(g_Game);
        for (const LevelItem& item : g_Game.items)
        {
            if (item.collected)
                continue;

            model = GetLevelItemModelMatrix(item, current_time, exit_unlocked);
            glUniformMatrix4fv(g_model_uniform, 1, GL_FALSE, glm::value_ptr(model));

            if (item.type == OBJ_COIN)
            {
                glUniform1i(g_object_id_uniform, COIN);
                DrawVirtualObject("the_coin");
            }
            else if (item.type == OBJ_KEY)
            {
                glUniform1i(g_object_id_uniform, KEY);
                DrawVirtualObject("the_key");
            }
            else if (item.type == OBJ_BANANA)
            {
                glUniform1i(g_object_id_uniform, BANANA);
                DrawVirtualObject("the_banana");
            }
            else if (item.type == OBJ_SPIKE)
            {
                glUniform1i(g_object_id_uniform, SPIKES);
                DrawVirtualObject("the_spikes");
            }
            else if (item.type == OBJ_EXIT)
            {
                glUniform1i(g_object_id_uniform, exit_unlocked ? EXIT_UNLOCKED : EXIT_LOCKED);
                for (size_t i = 0; i < g_ExitModelPartCount; ++i)
                    DrawVirtualObject(g_ExitModelParts[i]);
            }
        }

        if(displaySamples) DisplaySampleObjects(model);

        // Desenhamos o Skybox (Environment Cube no infinito) com GL_LEQUAL antes da HUD
        DrawSkybox(view);

        // Renderizamos a HUD 2D ortográfica de jogador (estilo Kula World, tecla F2 / ajuda H)
        if (g_ShowHud)
        {
            Hud_Render(window, g_Hud, g_ScreenRatio, g_ShowControlsHelp, (int)g_CameraMode);
        }

        // Overlay técnico de depuração separado da HUD do jogador (tecla F3)
        if (g_ShowDebugOverlay)
        {
            TextRendering_ShowBallHUD(window);
            TextRendering_ShowEulerAngles(window);
            TextRendering_ShowProjection(window);
            TextRendering_ShowFramesPerSecond(window);
        }

        // O framebuffer onde OpenGL executa as operações de renderização não
        // é o mesmo que está sendo mostrado para o usuário, caso contrário
        // seria possível ver artefatos conhecidos como "screen tearing". A
        // chamada abaixo faz a troca dos buffers, mostrando para o usuário
        // tudo que foi renderizado pelas funções acima.
        // Veja o link: https://en.wikipedia.org/w/index.php?title=Multiple_buffering&oldid=793452829#Double_buffering_in_computer_graphics
        glfwSwapBuffers(window);

        // Verificamos com o sistema operacional se houve alguma interação do
        // usuário (teclado, mouse, ...). Caso positivo, as funções de callback
        // definidas anteriormente usando glfwSet*Callback() serão chamadas
        // pela biblioteca GLFW.
        glfwPollEvents();
    }

    // Finalizamos o uso dos recursos do sistema operacional
    glfwTerminate();

    // Fim do programa
    return 0;
}

void DisplaySampleObjects(glm::mat4 &model){
        // Desenhamos o modelo da moeda
        model = Matrix_Translate(0.0f,-1.0f,0.0f)
        * Matrix_Rotate_Y(g_AngleZ + (float)glfwGetTime() * 0.3f);
        glUniformMatrix4fv(g_model_uniform, 1 , GL_FALSE , glm::value_ptr(model));
        glUniform1i(g_object_id_uniform, COIN);
        DrawVirtualObject("the_coin");

        // Desenhamos o bloco
        model = Matrix_Translate(0.0f,-1.0f,0.0f);
        glUniformMatrix4fv(g_model_uniform, 1 , GL_FALSE , glm::value_ptr(model));
        glUniform1i(g_object_id_uniform, BLOCK);
        DrawVirtualObject("the_block");

        // Desenhamos o modelo da chave
        model = Matrix_Translate(1.0f,-1.0f,0.0f)
        * Matrix_Rotate_Y(g_AngleZ + (float)glfwGetTime() * 0.3f);
        glUniformMatrix4fv(g_model_uniform, 1 , GL_FALSE , glm::value_ptr(model));
        glUniform1i(g_object_id_uniform, KEY);
        DrawVirtualObject("the_key");

        // Desenhamos o bloco
        model = Matrix_Translate(1.0f,-1.0f,0.0f);
        glUniformMatrix4fv(g_model_uniform, 1 , GL_FALSE , glm::value_ptr(model));
        glUniform1i(g_object_id_uniform, BLOCK);
        DrawVirtualObject("the_block");

        // Desenhamos o modelo da esfera
        model =   Matrix_Translate(2.0f, 0.0f, 0.0f) * Matrix_Scale(0.5f, 0.5f, 0.5f)
        * Matrix_Rotate_Y(g_AngleZ + (float)glfwGetTime() * 0.3f);
        glUniformMatrix4fv(g_model_uniform, 1 , GL_FALSE , glm::value_ptr(model));
        glUniform1i(g_object_id_uniform, SPHERE);
        DrawVirtualObject("the_sphere");

        // Desenhamos o bloco
        model = Matrix_Translate(2.0f,-1.0f,0.0f);
        glUniformMatrix4fv(g_model_uniform, 1 , GL_FALSE , glm::value_ptr(model));
        glUniform1i(g_object_id_uniform, BLOCK);
        DrawVirtualObject("the_block");

        // Desenhamos o modelo da banana
        model = Matrix_Translate(0.0f,-1.0f,1.0f)
        * Matrix_Rotate_Y(g_AngleZ + (float)glfwGetTime() * 0.3f);
        glUniformMatrix4fv(g_model_uniform, 1 , GL_FALSE , glm::value_ptr(model));
        glUniform1i(g_object_id_uniform, BANANA);
        DrawVirtualObject("the_banana");

        // Desenhamos o bloco
        model = Matrix_Translate(0.0f,-1.0f,1.0f);
        glUniformMatrix4fv(g_model_uniform, 1 , GL_FALSE , glm::value_ptr(model));
        glUniform1i(g_object_id_uniform, BLOCK);
        DrawVirtualObject("the_block");

        // Desenhamos os espinhos
        model = Matrix_Translate(1.0f,-1.0f,1.0f);
        glUniformMatrix4fv(g_model_uniform, 1 , GL_FALSE , glm::value_ptr(model));
        glUniform1i(g_object_id_uniform, SPIKES);
        DrawVirtualObject("the_spikes");

        // Desenhamos o bloco
        model = Matrix_Translate(1.0f,-1.0f,1.0f);
        glUniformMatrix4fv(g_model_uniform, 1 , GL_FALSE , glm::value_ptr(model));
        glUniform1i(g_object_id_uniform, BLOCK);
        DrawVirtualObject("the_block");
}




// Função que carrega uma imagem para ser utilizada como textura
void LoadTextureImage(const char* filename, bool is_srgb, bool repeat_s)
{
    printf("Carregando imagem \"%s\"... ", filename);

    // Primeiro fazemos a leitura da imagem do disco
    stbi_set_flip_vertically_on_load(true);
    int width;
    int height;
    int channels;
    unsigned char *data = stbi_load(filename, &width, &height, &channels, 3);

    if ( data == NULL )
    {
        fprintf(stderr, "ERROR: Cannot open image file \"%s\".\n", filename);
        std::exit(EXIT_FAILURE);
    }

    printf("OK (%dx%d).\n", width, height);

    // Agora criamos objetos na GPU com OpenGL para armazenar a textura
    GLuint texture_id;
    GLuint sampler_id;
    glGenTextures(1, &texture_id);
    glGenSamplers(1, &sampler_id);

    // Veja slides 95-96 do documento Aula_20_Mapeamento_de_Texturas.pdf
    glSamplerParameteri(sampler_id, GL_TEXTURE_WRAP_S, repeat_s ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glSamplerParameteri(sampler_id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Parâmetros de amostragem da textura.
    glSamplerParameteri(sampler_id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glSamplerParameteri(sampler_id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Agora enviamos a imagem lida do disco para a GPU
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);

    GLuint textureunit = g_NumLoadedTextures;
    glActiveTexture(GL_TEXTURE0 + textureunit);
    glBindTexture(GL_TEXTURE_2D, texture_id);
    GLint internal_format = is_srgb ? GL_SRGB8 : GL_RGB8;
    glTexImage2D(GL_TEXTURE_2D, 0, internal_format, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindSampler(textureunit, sampler_id);

    stbi_image_free(data);

    g_NumLoadedTextures += 1;
}

// Função que desenha um objeto armazenado em g_VirtualScene. Veja definição
// dos objetos na função BuildTrianglesAndAddToVirtualScene().
void DrawVirtualObject(const char* object_name)
{
    // "Ligamos" o VAO. Informamos que queremos utilizar os atributos de
    // vértices apontados pelo VAO criado pela função BuildTrianglesAndAddToVirtualScene(). Veja
    // comentários detalhados dentro da definição de BuildTrianglesAndAddToVirtualScene().
    glBindVertexArray(g_VirtualScene[object_name].vertex_array_object_id);

    // Setamos as variáveis "bbox_min" e "bbox_max" do fragment shader
    // com os parâmetros da axis-aligned bounding box (AABB) do modelo.
    glm::vec3 bbox_min = g_VirtualScene[object_name].bbox_min;
    glm::vec3 bbox_max = g_VirtualScene[object_name].bbox_max;
    glUniform4f(g_bbox_min_uniform, bbox_min.x, bbox_min.y, bbox_min.z, 1.0f);
    glUniform4f(g_bbox_max_uniform, bbox_max.x, bbox_max.y, bbox_max.z, 1.0f);

    // Pedimos para a GPU rasterizar os vértices dos eixos XYZ
    // apontados pelo VAO como linhas. Veja a definição de
    // g_VirtualScene[""] dentro da função BuildTrianglesAndAddToVirtualScene(), e veja
    // a documentação da função glDrawElements() em
    // http://docs.gl/gl3/glDrawElements.
    glDrawElements(
        g_VirtualScene[object_name].rendering_mode,
        g_VirtualScene[object_name].num_indices,
        GL_UNSIGNED_INT,
        (void*)(g_VirtualScene[object_name].first_index * sizeof(GLuint))
    );

    // "Desligamos" o VAO, evitando assim que operações posteriores venham a
    // alterar o mesmo. Isso evita bugs.
    glBindVertexArray(0);
}

// Função que carrega os shaders de vértices e de fragmentos que serão
// utilizados para renderização. Veja slides 180-200 do documento Aula_03_Rendering_Pipeline_Grafico.pdf.
//
void LoadShadersFromFiles()
{
    // Note que o caminho para os arquivos "shader_vertex.glsl" e
    // "shader_fragment.glsl" estão fixados, sendo que assumimos a existência
    // da seguinte estrutura no sistema de arquivos:
    //
    //    + FCG_Lab_01/
    //    |
    //    +--+ bin/
    //    |  |
    //    |  +--+ Release/  (ou Debug/ ou Linux/)
    //    |     |
    //    |     o-- main.exe
    //    |
    //    +--+ src/
    //       |
    //       o-- shader_vertex.glsl
    //       |
    //       o-- shader_fragment.glsl
    //
    GLuint vertex_shader_id = LoadShader_Vertex("../../src/shader_vertex.glsl");
    GLuint fragment_shader_id = LoadShader_Fragment("../../src/shader_fragment.glsl");

    // Deletamos o programa de GPU anterior, caso ele exista.
    if ( g_GpuProgramID != 0 )
        glDeleteProgram(g_GpuProgramID);

    // Criamos um programa de GPU utilizando os shaders carregados acima.
    g_GpuProgramID = CreateGpuProgram(vertex_shader_id, fragment_shader_id);

    // Buscamos o endereço das variáveis definidas dentro do Vertex Shader.
    // Utilizaremos estas variáveis para enviar dados para a placa de vídeo
    // (GPU)! Veja arquivo "shader_vertex.glsl" e "shader_fragment.glsl".
    g_model_uniform      = glGetUniformLocation(g_GpuProgramID, "model"); // Variável da matriz "model"
    g_view_uniform       = glGetUniformLocation(g_GpuProgramID, "view"); // Variável da matriz "view" em shader_vertex.glsl
    g_projection_uniform            = glGetUniformLocation(g_GpuProgramID, "projection"); // Variável da matriz "projection" em shader_vertex.glsl
    g_light_space_uniform           = glGetUniformLocation(g_GpuProgramID, "light_space_matrix");
    g_object_id_uniform             = glGetUniformLocation(g_GpuProgramID, "object_id"); // Variável "object_id" em shader_fragment.glsl
    g_bbox_min_uniform              = glGetUniformLocation(g_GpuProgramID, "bbox_min");
    g_bbox_max_uniform              = glGetUniformLocation(g_GpuProgramID, "bbox_max");
    g_num_flash_lights_uniform      = glGetUniformLocation(g_GpuProgramID, "num_flash_lights");
    g_flash_light_pos_uniform       = glGetUniformLocation(g_GpuProgramID, "flash_light_pos");
    g_flash_light_color_uniform     = glGetUniformLocation(g_GpuProgramID, "flash_light_color");
    g_flash_light_intensity_uniform = glGetUniformLocation(g_GpuProgramID, "flash_light_intensity");
    g_ball_glow_color_uniform       = glGetUniformLocation(g_GpuProgramID, "ball_glow_color");
    g_ball_glow_intensity_uniform   = glGetUniformLocation(g_GpuProgramID, "ball_glow_intensity");
    g_block_dither_enabled_uniform  = glGetUniformLocation(g_GpuProgramID, "block_dither_enabled");
    g_ball_dither_amount_uniform    = glGetUniformLocation(g_GpuProgramID, "ball_dither_amount");

    // Variáveis em "shader_fragment.glsl" para acesso das imagens de textura
    glUseProgram(g_GpuProgramID);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage0"), 0);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage1"), 1);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage2"), 2);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage3"), 3);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage5"), 5);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage6"), 6);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage7"), 7);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage8"), 8);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage9"), 9);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage10"), 10);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage11"), 11);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TextureImage12"), 12);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "ShadowMap"), SHADOW_TEXTURE_UNIT);
    glUseProgram(0);

    LoadSkyboxShaders();
    LoadShadowShaders();
}

void LoadSkyboxShaders()
{
    GLuint vs = LoadShader_Vertex("../../src/shader_skybox_vertex.glsl");
    GLuint fs = LoadShader_Fragment("../../src/shader_skybox_fragment.glsl");
    if (g_SkyboxProgramID != 0)
        glDeleteProgram(g_SkyboxProgramID);

    g_SkyboxProgramID = CreateGpuProgram(vs, fs);
    g_skybox_view_uniform = glGetUniformLocation(g_SkyboxProgramID, "view");
    g_skybox_projection_uniform = glGetUniformLocation(g_SkyboxProgramID, "projection");

    glUseProgram(g_SkyboxProgramID);
    glUniform1i(glGetUniformLocation(g_SkyboxProgramID, "SkyboxCubeMap"), SKYBOX_TEXTURE_UNIT);
    glUseProgram(0);
}

void InitSkybox()
{
    const char* faces[6] = {
        "../../data/texture/skybox/px.png",
        "../../data/texture/skybox/nx.png",
        "../../data/texture/skybox/py.png",
        "../../data/texture/skybox/ny.png",
        "../../data/texture/skybox/pz.png",
        "../../data/texture/skybox/nz.png"
    };

    glGenTextures(1, &g_SkyboxCubeMapID);
    glActiveTexture(GL_TEXTURE0 + SKYBOX_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_CUBE_MAP, g_SkyboxCubeMapID);

    // Em Cube Maps OpenGL, as faces NÃO devem ser invertidas verticalmente
    stbi_set_flip_vertically_on_load(false);
    for (int i = 0; i < 6; ++i)
    {
        int w = 0, h = 0, ch = 0;
        unsigned char* data = stbi_load(faces[i], &w, &h, &ch, 3);
        if (!data)
        {
            fprintf(stderr, "ERROR: Cannot open skybox image \"%s\".\n", faces[i]);
            std::exit(EXIT_FAILURE);
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_SRGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
        stbi_image_free(data);
    }

    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    static const float skybox_vertices[] = {
        -1.0f,  1.0f, -1.0f,  -1.0f, -1.0f, -1.0f,   1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f,   1.0f,  1.0f, -1.0f,  -1.0f,  1.0f, -1.0f,

        -1.0f, -1.0f,  1.0f,  -1.0f, -1.0f, -1.0f,  -1.0f,  1.0f, -1.0f,
        -1.0f,  1.0f, -1.0f,  -1.0f,  1.0f,  1.0f,  -1.0f, -1.0f,  1.0f,

         1.0f, -1.0f, -1.0f,   1.0f, -1.0f,  1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,   1.0f,  1.0f, -1.0f,   1.0f, -1.0f, -1.0f,

        -1.0f, -1.0f,  1.0f,  -1.0f,  1.0f,  1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,   1.0f, -1.0f,  1.0f,  -1.0f, -1.0f,  1.0f,

        -1.0f,  1.0f, -1.0f,   1.0f,  1.0f, -1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,  -1.0f,  1.0f,  1.0f,  -1.0f,  1.0f, -1.0f,

        -1.0f, -1.0f, -1.0f,  -1.0f, -1.0f,  1.0f,   1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f,  -1.0f, -1.0f,  1.0f,   1.0f, -1.0f,  1.0f
    };

    GLuint vbo = 0;
    glGenVertexArrays(1, &g_SkyboxVAO);
    glGenBuffers(1, &vbo);
    glBindVertexArray(g_SkyboxVAO);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(skybox_vertices), skybox_vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
}

void DrawSkybox(const glm::mat4& view)
{
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    glm::mat4 skybox_proj = Matrix_Perspective(3.141592f / 3.0f, g_ScreenRatio, -0.1f, -10.0f);

    glUseProgram(g_SkyboxProgramID);
    glUniformMatrix4fv(g_skybox_view_uniform, 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(g_skybox_projection_uniform, 1, GL_FALSE, glm::value_ptr(skybox_proj));

    glActiveTexture(GL_TEXTURE0 + SKYBOX_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_CUBE_MAP, g_SkyboxCubeMapID);

    glBindVertexArray(g_SkyboxVAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glBindVertexArray(0);

    glUseProgram(0);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
}

void LoadShadowShaders()
{
    GLuint vs = LoadShader_Vertex("../../src/shader_shadow_vertex.glsl");
    GLuint fs = LoadShader_Fragment("../../src/shader_shadow_fragment.glsl");
    if (g_ShadowProgramID != 0)
        glDeleteProgram(g_ShadowProgramID);

    g_ShadowProgramID = CreateGpuProgram(vs, fs);
    g_shadow_light_space_uniform = glGetUniformLocation(g_ShadowProgramID, "light_space_matrix");
    g_shadow_model_uniform = glGetUniformLocation(g_ShadowProgramID, "model");
    g_shadow_ball_dither_amount_uniform =
        glGetUniformLocation(g_ShadowProgramID, "ball_dither_amount");
}

void InitShadowMap()
{
    glGenFramebuffers(1, &g_ShadowFBO);
    glGenTextures(1, &g_ShadowDepthMap);

    glActiveTexture(GL_TEXTURE0 + SHADOW_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, g_ShadowDepthMap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE,
                 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float border_color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border_color);

    glBindFramebuffer(GL_FRAMEBUFFER, g_ShadowFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_ShadowDepthMap, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        fprintf(stderr, "ERROR: Shadow FBO incomplete!\n");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void RenderShadowPass(GLFWwindow* window, float current_time, const glm::mat4& light_space_matrix)
{
    glViewport(0, 0, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE);
    glBindFramebuffer(GL_FRAMEBUFFER, g_ShadowFBO);
    glClear(GL_DEPTH_BUFFER_BIT);

    glUseProgram(g_ShadowProgramID);
    glUniformMatrix4fv(g_shadow_light_space_uniform, 1, GL_FALSE, glm::value_ptr(light_space_matrix));

    auto draw_geometry_only = [](const char* object_name)
    {
        const SceneObject& obj = g_VirtualScene[object_name];
        glBindVertexArray(obj.vertex_array_object_id);
        glDrawElements(obj.rendering_mode, (GLsizei)obj.num_indices, GL_UNSIGNED_INT,
                       (void*)(obj.first_index * sizeof(GLuint)));
        glBindVertexArray(0);
    };

    // Somente objetos exceto plataformas projetam sombra (SPEC.md):
    // 1) A bola (projeta sombra inclusive em 1ª pessoa)
    glm::mat4 model = GetBallModelMatrix(g_Ball);
    glUniformMatrix4fv(g_shadow_model_uniform, 1, GL_FALSE, glm::value_ptr(model));
    glUniform1f(g_shadow_ball_dither_amount_uniform, g_BallDitherAmount);
    draw_geometry_only("the_sphere");

    // 2) Moedas, chaves, bananas, espinhos e saída
    bool exit_unlocked = AreAllKeysCollected(g_Game);
    for (const LevelItem& item : g_Game.items)
    {
        if (item.collected)
            continue;

        model = GetLevelItemModelMatrix(item, current_time, exit_unlocked);
        glUniformMatrix4fv(g_shadow_model_uniform, 1, GL_FALSE, glm::value_ptr(model));

        if (item.type == OBJ_COIN)
            draw_geometry_only("the_coin");
        else if (item.type == OBJ_KEY)
            draw_geometry_only("the_key");
        else if (item.type == OBJ_BANANA)
            draw_geometry_only("the_banana");
        else if (item.type == OBJ_SPIKE)
            draw_geometry_only("the_spikes");
        else if (item.type == OBJ_EXIT)
        {
            for (size_t i = 0; i < g_ExitModelPartCount; ++i)
                draw_geometry_only(g_ExitModelParts[i]);
        }
    }

    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    int fb_w = 800, fb_h = 600;
    glfwGetFramebufferSize(window, &fb_w, &fb_h);
    glViewport(0, 0, fb_w, fb_h);
}

// Função que pega a matriz M e guarda a mesma no topo da pilha
void PushMatrix(glm::mat4 M)
{
    g_MatrixStack.push(M);
}

// Função que remove a matriz atualmente no topo da pilha e armazena a mesma na variável M
void PopMatrix(glm::mat4& M)
{
    if ( g_MatrixStack.empty() )
    {
        M = Matrix_Identity();
    }
    else
    {
        M = g_MatrixStack.top();
        g_MatrixStack.pop();
    }
}

// Função que computa as normais de um ObjModel, caso elas não tenham sido
// especificadas dentro do arquivo ".obj"
void ComputeNormals(ObjModel* model)
{
    if ( !model->attrib.normals.empty() )
        return;

    // Primeiro computamos as normais para todos os TRIÂNGULOS.
    // Segundo, computamos as normais dos VÉRTICES através do método proposto
    // por Gouraud, onde a normal de cada vértice vai ser a média das normais de
    // todas as faces que compartilham este vértice e que pertencem ao mesmo "smoothing group".

    // Obtemos a lista dos smoothing groups que existem no objeto
    std::set<unsigned int> sgroup_ids;
    for (size_t shape = 0; shape < model->shapes.size(); ++shape)
    {
        size_t num_triangles = model->shapes[shape].mesh.num_face_vertices.size();

        assert(model->shapes[shape].mesh.smoothing_group_ids.size() == num_triangles);

        for (size_t triangle = 0; triangle < num_triangles; ++triangle)
        {
            assert(model->shapes[shape].mesh.num_face_vertices[triangle] == 3);
            unsigned int sgroup = model->shapes[shape].mesh.smoothing_group_ids[triangle];
            assert(sgroup >= 0);
            sgroup_ids.insert(sgroup);
        }
    }

    size_t num_vertices = model->attrib.vertices.size() / 3;
    model->attrib.normals.reserve( 3*num_vertices );

    // Processamos um smoothing group por vez
    for (const unsigned int & sgroup : sgroup_ids)
    {
        std::vector<int> num_triangles_per_vertex(num_vertices, 0);
        std::vector<glm::vec4> vertex_normals(num_vertices, glm::vec4(0.0f,0.0f,0.0f,0.0f));

        // Acumulamos as normais dos vértices de todos triângulos deste smoothing group
        for (size_t shape = 0; shape < model->shapes.size(); ++shape)
        {
            size_t num_triangles = model->shapes[shape].mesh.num_face_vertices.size();

            for (size_t triangle = 0; triangle < num_triangles; ++triangle)
            {
                unsigned int sgroup_tri = model->shapes[shape].mesh.smoothing_group_ids[triangle];

                if (sgroup_tri != sgroup)
                    continue;

                glm::vec4  vertices[3];
                for (size_t vertex = 0; vertex < 3; ++vertex)
                {
                    tinyobj::index_t idx = model->shapes[shape].mesh.indices[3*triangle + vertex];
                    const float vx = model->attrib.vertices[3*idx.vertex_index + 0];
                    const float vy = model->attrib.vertices[3*idx.vertex_index + 1];
                    const float vz = model->attrib.vertices[3*idx.vertex_index + 2];
                    vertices[vertex] = glm::vec4(vx,vy,vz,1.0);
                }

                const glm::vec4  a = vertices[0];
                const glm::vec4  b = vertices[1];
                const glm::vec4  c = vertices[2];

                const glm::vec4  n = crossproduct(b-a,c-a);

                for (size_t vertex = 0; vertex < 3; ++vertex)
                {
                    tinyobj::index_t idx = model->shapes[shape].mesh.indices[3*triangle + vertex];
                    num_triangles_per_vertex[idx.vertex_index] += 1;
                    vertex_normals[idx.vertex_index] += n;
                }
            }
        }

        // Computamos a média das normais acumuladas
        std::vector<size_t> normal_indices(num_vertices, 0);

        for (size_t vertex_index = 0; vertex_index < vertex_normals.size(); ++vertex_index)
        {
            if (num_triangles_per_vertex[vertex_index] == 0)
                continue;

            glm::vec4 n = vertex_normals[vertex_index] / (float)num_triangles_per_vertex[vertex_index];
            n /= norm(n);

            model->attrib.normals.push_back( n.x );
            model->attrib.normals.push_back( n.y );
            model->attrib.normals.push_back( n.z );

            size_t normal_index = (model->attrib.normals.size() / 3) - 1;
            normal_indices[vertex_index] = normal_index;
        }

        // Escrevemos os índices das normais para os vértices dos triângulos deste smoothing group
        for (size_t shape = 0; shape < model->shapes.size(); ++shape)
        {
            size_t num_triangles = model->shapes[shape].mesh.num_face_vertices.size();

            for (size_t triangle = 0; triangle < num_triangles; ++triangle)
            {
                unsigned int sgroup_tri = model->shapes[shape].mesh.smoothing_group_ids[triangle];

                if (sgroup_tri != sgroup)
                    continue;

                for (size_t vertex = 0; vertex < 3; ++vertex)
                {
                    tinyobj::index_t idx = model->shapes[shape].mesh.indices[3*triangle + vertex];
                    model->shapes[shape].mesh.indices[3*triangle + vertex].normal_index =
                        normal_indices[ idx.vertex_index ];
                }
            }
        }

    }
}

// Constrói triângulos para futura renderização a partir de um ObjModel.
void BuildTrianglesAndAddToVirtualScene(ObjModel* model)
{
    GLuint vertex_array_object_id;
    glGenVertexArrays(1, &vertex_array_object_id);
    glBindVertexArray(vertex_array_object_id);

    std::vector<GLuint> indices;
    std::vector<float>  model_coefficients;
    std::vector<float>  normal_coefficients;
    std::vector<float>  texture_coefficients;

    for (size_t shape = 0; shape < model->shapes.size(); ++shape)
    {
        size_t first_index = indices.size();
        size_t num_triangles = model->shapes[shape].mesh.num_face_vertices.size();

        // Em 2026-05-18, corrigido bug encontrado pelo aluno Arthur Prediger:
        // std::numeric_limits<float>::min() retorna o menor valor positivo
        // normalizado representável, não o menor valor possível (negativo). Para
        // inicializar o limite máximo da bounding box com um valor "muito
        // pequeno", deve ser usado std::numeric_limits<float>::lowest()
        const float minval = std::numeric_limits<float>::lowest();
        const float maxval = std::numeric_limits<float>::max();

        glm::vec3 bbox_min = glm::vec3(maxval,maxval,maxval);
        glm::vec3 bbox_max = glm::vec3(minval,minval,minval);

        for (size_t triangle = 0; triangle < num_triangles; ++triangle)
        {
            assert(model->shapes[shape].mesh.num_face_vertices[triangle] == 3);

            for (size_t vertex = 0; vertex < 3; ++vertex)
            {
                tinyobj::index_t idx = model->shapes[shape].mesh.indices[3*triangle + vertex];

                indices.push_back(first_index + 3*triangle + vertex);

                const float vx = model->attrib.vertices[3*idx.vertex_index + 0];
                const float vy = model->attrib.vertices[3*idx.vertex_index + 1];
                const float vz = model->attrib.vertices[3*idx.vertex_index + 2];
                //printf("tri %d vert %d = (%.2f, %.2f, %.2f)\n", (int)triangle, (int)vertex, vx, vy, vz);
                model_coefficients.push_back( vx ); // X
                model_coefficients.push_back( vy ); // Y
                model_coefficients.push_back( vz ); // Z
                model_coefficients.push_back( 1.0f ); // W

                bbox_min.x = std::min(bbox_min.x, vx);
                bbox_min.y = std::min(bbox_min.y, vy);
                bbox_min.z = std::min(bbox_min.z, vz);
                bbox_max.x = std::max(bbox_max.x, vx);
                bbox_max.y = std::max(bbox_max.y, vy);
                bbox_max.z = std::max(bbox_max.z, vz);

                // Inspecionando o código da tinyobjloader, o aluno Bernardo
                // Sulzbach (2017/1) apontou que a maneira correta de testar se
                // existem normais e coordenadas de textura no ObjModel é
                // comparando se o índice retornado é -1. Fazemos isso abaixo.

                if ( idx.normal_index != -1 )
                {
                    const float nx = model->attrib.normals[3*idx.normal_index + 0];
                    const float ny = model->attrib.normals[3*idx.normal_index + 1];
                    const float nz = model->attrib.normals[3*idx.normal_index + 2];
                    normal_coefficients.push_back( nx ); // X
                    normal_coefficients.push_back( ny ); // Y
                    normal_coefficients.push_back( nz ); // Z
                    normal_coefficients.push_back( 0.0f ); // W
                }

                if ( idx.texcoord_index != -1 )
                {
                    const float u = model->attrib.texcoords[2*idx.texcoord_index + 0];
                    const float v = model->attrib.texcoords[2*idx.texcoord_index + 1];
                    texture_coefficients.push_back( u );
                    texture_coefficients.push_back( v );
                }
            }
        }

        size_t last_index = indices.size() - 1;

        SceneObject theobject;
        theobject.name           = model->shapes[shape].name;
        theobject.first_index    = first_index; // Primeiro índice
        theobject.num_indices    = last_index - first_index + 1; // Número de indices
        theobject.rendering_mode = GL_TRIANGLES;       // Índices correspondem ao tipo de rasterização GL_TRIANGLES.
        theobject.vertex_array_object_id = vertex_array_object_id;

        theobject.bbox_min = bbox_min;
        theobject.bbox_max = bbox_max;

        g_VirtualScene[model->shapes[shape].name] = theobject;
    }

    GLuint VBO_model_coefficients_id;
    glGenBuffers(1, &VBO_model_coefficients_id);
    glBindBuffer(GL_ARRAY_BUFFER, VBO_model_coefficients_id);
    glBufferData(GL_ARRAY_BUFFER, model_coefficients.size() * sizeof(float), NULL, GL_STATIC_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, model_coefficients.size() * sizeof(float), model_coefficients.data());
    GLuint location = 0; // "(location = 0)" em "shader_vertex.glsl"
    GLint  number_of_dimensions = 4; // vec4 em "shader_vertex.glsl"
    glVertexAttribPointer(location, number_of_dimensions, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(location);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    if ( !normal_coefficients.empty() )
    {
        GLuint VBO_normal_coefficients_id;
        glGenBuffers(1, &VBO_normal_coefficients_id);
        glBindBuffer(GL_ARRAY_BUFFER, VBO_normal_coefficients_id);
        glBufferData(GL_ARRAY_BUFFER, normal_coefficients.size() * sizeof(float), NULL, GL_STATIC_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, normal_coefficients.size() * sizeof(float), normal_coefficients.data());
        location = 1; // "(location = 1)" em "shader_vertex.glsl"
        number_of_dimensions = 4; // vec4 em "shader_vertex.glsl"
        glVertexAttribPointer(location, number_of_dimensions, GL_FLOAT, GL_FALSE, 0, 0);
        glEnableVertexAttribArray(location);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    if ( !texture_coefficients.empty() )
    {
        GLuint VBO_texture_coefficients_id;
        glGenBuffers(1, &VBO_texture_coefficients_id);
        glBindBuffer(GL_ARRAY_BUFFER, VBO_texture_coefficients_id);
        glBufferData(GL_ARRAY_BUFFER, texture_coefficients.size() * sizeof(float), NULL, GL_STATIC_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, texture_coefficients.size() * sizeof(float), texture_coefficients.data());
        location = 2; // "(location = 1)" em "shader_vertex.glsl"
        number_of_dimensions = 2; // vec2 em "shader_vertex.glsl"
        glVertexAttribPointer(location, number_of_dimensions, GL_FLOAT, GL_FALSE, 0, 0);
        glEnableVertexAttribArray(location);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    GLuint indices_id;
    glGenBuffers(1, &indices_id);

    // "Ligamos" o buffer. Note que o tipo agora é GL_ELEMENT_ARRAY_BUFFER.
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices_id);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint), NULL, GL_STATIC_DRAW);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, indices.size() * sizeof(GLuint), indices.data());
    // glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0); // XXX Errado!
    //

    // "Desligamos" o VAO, evitando assim que operações posteriores venham a
    // alterar o mesmo. Isso evita bugs.
    glBindVertexArray(0);
}

// Constrói uma malha cúbica chanfrada em [-1, 1]^3 com 6 faces planas,
// 12 chanfros de aresta e 8 chanfros de canto, mantendo vértices e normais
// independentes por faceta (sem suavizar arestas vivas, Aula 17-18 págs. 188-190)
// e orientação CCW garantida, registrando "the_cube" em g_VirtualScene.
void BuildCubeAndAddToVirtualScene()
{
    GLuint vertex_array_object_id;
    glGenVertexArrays(1, &vertex_array_object_id);
    glBindVertexArray(vertex_array_object_id);

    std::vector<GLuint> indices;
    std::vector<float>  model_coefficients;
    std::vector<float>  normal_coefficients;
    std::vector<float>  texture_coefficients;

    auto push_vertex = [&](glm::vec3 p, glm::vec3 n, glm::vec2 uv)
    {
        indices.push_back((GLuint)indices.size());
        model_coefficients.push_back(p.x);
        model_coefficients.push_back(p.y);
        model_coefficients.push_back(p.z);
        model_coefficients.push_back(1.0f);

        normal_coefficients.push_back(n.x);
        normal_coefficients.push_back(n.y);
        normal_coefficients.push_back(n.z);
        normal_coefficients.push_back(0.0f);

        texture_coefficients.push_back(uv.x);
        texture_coefficients.push_back(uv.y);
    };

    auto push_oriented_tri = [&](glm::vec3 p0, glm::vec3 p1, glm::vec3 p2,
                                 glm::vec3 outward_hint,
                                 glm::vec2 uv0, glm::vec2 uv1, glm::vec2 uv2)
    {
        glm::vec3 n = glm::cross(p1 - p0, p2 - p0);
        if (glm::dot(n, outward_hint) < 0.0f)
        {
            std::swap(p1, p2);
            std::swap(uv1, uv2);
            n = -n;
        }
        float len = glm::length(n);
        n = (len > 1e-6f) ? (n / len) : glm::normalize(outward_hint);
        push_vertex(p0, n, uv0);
        push_vertex(p1, n, uv1);
        push_vertex(p2, n, uv2);
    };

    auto push_oriented_quad = [&](glm::vec3 p0, glm::vec3 p1, glm::vec3 p2, glm::vec3 p3,
                                  glm::vec3 outward_hint,
                                  glm::vec2 uv0, glm::vec2 uv1, glm::vec2 uv2, glm::vec2 uv3)
    {
        push_oriented_tri(p0, p1, p2, outward_hint, uv0, uv1, uv2);
        push_oriented_tri(p0, p2, p3, outward_hint, uv0, uv2, uv3);
    };

    const float H = 1.0f;
    const float b = 0.08f;
    const float a = H - b; // 0.92f
    const float u0 = 0.5f - 0.5f * a;
    const float u1 = 0.5f + 0.5f * a;

    // 1) 6 faces principais planas ([-a, a]^2 na distância H)
    struct FaceSpec { glm::vec3 n, right, up; };
    const FaceSpec main_faces[6] = {
        { { 0,  1,  0}, { 1, 0,  0}, { 0, 0, -1} }, // +Y
        { { 0, -1,  0}, { 1, 0,  0}, { 0, 0,  1} }, // -Y
        { { 0,  0,  1}, { 1, 0,  0}, { 0, 1,  0} }, // +Z
        { { 0,  0, -1}, {-1, 0,  0}, { 0, 1,  0} }, // -Z
        { { 1,  0,  0}, { 0, 0, -1}, { 0, 1,  0} }, // +X
        { {-1,  0,  0}, { 0, 0,  1}, { 0, 1,  0} }  // -X
    };
    for (int f = 0; f < 6; ++f)
    {
        glm::vec3 c = main_faces[f].n * H;
        glm::vec3 r = main_faces[f].right * a;
        glm::vec3 u = main_faces[f].up * a;
        push_oriented_quad(
            c - r - u, c + r - u, c + r + u, c - r + u,
            main_faces[f].n,
            {u0, u0}, {u1, u0}, {u1, u1}, {u0, u1}
        );
    }

    // 2) 12 chanfros de aresta (conectando faces adjacentes sem frestas)
    for (int s1 = -1; s1 <= 1; s1 += 2)
    {
        for (int s2 = -1; s2 <= 1; s2 += 2)
        {
            float f1 = (float)s1;
            float f2 = (float)s2;

            // Arestas paralelas a X
            push_oriented_quad(
                {-a, f1 * H, f2 * a}, { a, f1 * H, f2 * a},
                { a, f1 * a, f2 * H}, {-a, f1 * a, f2 * H},
                {0.0f, f1, f2},
                {u0, 0.0f}, {u1, 0.0f}, {u1, u0}, {u0, u0}
            );

            // Arestas paralelas a Y
            push_oriented_quad(
                {f1 * H, -a, f2 * a}, {f1 * H,  a, f2 * a},
                {f1 * a,  a, f2 * H}, {f1 * a, -a, f2 * H},
                {f1, 0.0f, f2},
                {0.0f, u0}, {0.0f, u1}, {u0, u1}, {u0, u0}
            );

            // Arestas paralelas a Z
            push_oriented_quad(
                {f1 * H, f2 * a, -a}, {f1 * H, f2 * a,  a},
                {f1 * a, f2 * H,  a}, {f1 * a, f2 * H, -a},
                {f1, f2, 0.0f},
                {u0, 0.0f}, {u1, 0.0f}, {u1, u0}, {u0, u0}
            );
        }
    }

    // 3) 8 chanfros de canto triangulares
    for (int sx = -1; sx <= 1; sx += 2)
    {
        for (int sy = -1; sy <= 1; sy += 2)
        {
            for (int sz = -1; sz <= 1; sz += 2)
            {
                float fx = (float)sx, fy = (float)sy, fz = (float)sz;
                push_oriented_tri(
                    {fx * H, fy * a, fz * a},
                    {fx * a, fy * H, fz * a},
                    {fx * a, fy * a, fz * H},
                    {fx, fy, fz},
                    {0.0f, 0.0f}, {u0, 0.0f}, {0.0f, u0}
                );
            }
        }
    }

    SceneObject cube_obj;
    cube_obj.name                   = "the_cube";
    cube_obj.first_index            = 0;
    cube_obj.num_indices            = indices.size();
    cube_obj.rendering_mode         = GL_TRIANGLES;
    cube_obj.vertex_array_object_id = vertex_array_object_id;
    cube_obj.bbox_min               = glm::vec3(-1.0f, -1.0f, -1.0f);
    cube_obj.bbox_max               = glm::vec3( 1.0f,  1.0f,  1.0f);
    g_VirtualScene["the_cube"]      = cube_obj;

    GLuint VBO_model_coefficients_id;
    glGenBuffers(1, &VBO_model_coefficients_id);
    glBindBuffer(GL_ARRAY_BUFFER, VBO_model_coefficients_id);
    glBufferData(GL_ARRAY_BUFFER, model_coefficients.size() * sizeof(float), model_coefficients.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    GLuint VBO_normal_coefficients_id;
    glGenBuffers(1, &VBO_normal_coefficients_id);
    glBindBuffer(GL_ARRAY_BUFFER, VBO_normal_coefficients_id);
    glBufferData(GL_ARRAY_BUFFER, normal_coefficients.size() * sizeof(float), normal_coefficients.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(1);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    GLuint VBO_texture_coefficients_id;
    glGenBuffers(1, &VBO_texture_coefficients_id);
    glBindBuffer(GL_ARRAY_BUFFER, VBO_texture_coefficients_id);
    glBufferData(GL_ARRAY_BUFFER, texture_coefficients.size() * sizeof(float), texture_coefficients.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(2);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    GLuint indices_id;
    glGenBuffers(1, &indices_id);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices_id);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint), indices.data(), GL_STATIC_DRAW);

    glBindVertexArray(0);
}

// Constrói o portal/placa rotativa "the_exit" (moldura + cristal duplo central)
// com normais externas planas e orientação CCW garantida.
void BuildExitMeshAndAddToVirtualScene()
{
    GLuint vertex_array_object_id;
    glGenVertexArrays(1, &vertex_array_object_id);
    glBindVertexArray(vertex_array_object_id);

    std::vector<GLuint> indices;
    std::vector<float>  model_coefficients;
    std::vector<float>  normal_coefficients;
    std::vector<float>  texture_coefficients;

    auto push_v = [&](glm::vec3 p, glm::vec3 n, glm::vec2 uv)
    {
        indices.push_back((GLuint)indices.size());
        model_coefficients.push_back(p.x);
        model_coefficients.push_back(p.y);
        model_coefficients.push_back(p.z);
        model_coefficients.push_back(1.0f);
        normal_coefficients.push_back(n.x);
        normal_coefficients.push_back(n.y);
        normal_coefficients.push_back(n.z);
        normal_coefficients.push_back(0.0f);
        texture_coefficients.push_back(uv.x);
        texture_coefficients.push_back(uv.y);
    };

    auto push_tri = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 hint)
    {
        glm::vec3 n = glm::cross(b - a, c - a);
        if (glm::dot(n, hint) < 0.0f)
        {
            std::swap(b, c);
            n = -n;
        }
        float len = glm::length(n);
        n = (len > 1e-6f) ? (n / len) : glm::normalize(hint);
        push_v(a, n, {0.0f, 0.0f});
        push_v(b, n, {1.0f, 0.0f});
        push_v(c, n, {0.5f, 1.0f});
    };

    auto push_box = [&](glm::vec3 bmin, glm::vec3 bmax)
    {
        struct BoxFace { glm::vec3 v[4]; glm::vec3 n; };
        BoxFace faces[6] = {
            {{{bmin.x, bmax.y, bmax.z}, {bmax.x, bmax.y, bmax.z}, {bmax.x, bmax.y, bmin.z}, {bmin.x, bmax.y, bmin.z}}, { 0,  1,  0}},
            {{{bmin.x, bmin.y, bmin.z}, {bmax.x, bmin.y, bmin.z}, {bmax.x, bmin.y, bmax.z}, {bmin.x, bmin.y, bmax.z}}, { 0, -1,  0}},
            {{{bmin.x, bmin.y, bmax.z}, {bmax.x, bmin.y, bmax.z}, {bmax.x, bmax.y, bmax.z}, {bmin.x, bmax.y, bmax.z}}, { 0,  0,  1}},
            {{{bmax.x, bmin.y, bmin.z}, {bmin.x, bmin.y, bmin.z}, {bmin.x, bmax.y, bmin.z}, {bmax.x, bmax.y, bmin.z}}, { 0,  0, -1}},
            {{{bmax.x, bmin.y, bmax.z}, {bmax.x, bmin.y, bmin.z}, {bmax.x, bmax.y, bmin.z}, {bmax.x, bmax.y, bmax.z}}, { 1,  0,  0}},
            {{{bmin.x, bmin.y, bmin.z}, {bmin.x, bmin.y, bmax.z}, {bmin.x, bmax.y, bmax.z}, {bmin.x, bmax.y, bmin.z}}, {-1,  0,  0}}
        };
        for (int f = 0; f < 6; ++f)
        {
            push_tri(faces[f].v[0], faces[f].v[1], faces[f].v[2], faces[f].n);
            push_tri(faces[f].v[0], faces[f].v[2], faces[f].v[3], faces[f].n);
        }
    };

    // Moldura externa da placa Exit
    push_box({-0.46f,  0.36f, -0.06f}, { 0.46f,  0.46f,  0.06f});
    push_box({-0.46f, -0.46f, -0.06f}, { 0.46f, -0.36f,  0.06f});
    push_box({-0.46f, -0.36f, -0.06f}, {-0.36f,  0.36f,  0.06f});
    push_box({ 0.36f, -0.36f, -0.06f}, { 0.46f,  0.36f,  0.06f});

    // Cristal octaedro central (2 pirâmides opostas)
    const glm::vec3 ring[4] = {
        {-0.22f, 0.0f,  0.22f},
        { 0.22f, 0.0f,  0.22f},
        { 0.22f, 0.0f, -0.22f},
        {-0.22f, 0.0f, -0.22f}
    };
    const glm::vec3 top_apex(0.0f,  0.30f, 0.0f);
    const glm::vec3 bot_apex(0.0f, -0.30f, 0.0f);
    for (int i = 0; i < 4; ++i)
    {
        glm::vec3 a = ring[i];
        glm::vec3 b = ring[(i + 1) % 4];
        glm::vec3 side_mid = (a + b) * 0.5f;
        push_tri(a, b, top_apex, side_mid + glm::vec3(0.0f,  0.2f, 0.0f));
        push_tri(b, a, bot_apex, side_mid + glm::vec3(0.0f, -0.2f, 0.0f));
    }

    SceneObject exit_obj;
    exit_obj.name                   = "the_exit";
    exit_obj.first_index            = 0;
    exit_obj.num_indices            = indices.size();
    exit_obj.rendering_mode         = GL_TRIANGLES;
    exit_obj.vertex_array_object_id = vertex_array_object_id;
    exit_obj.bbox_min               = glm::vec3(-0.46f, -0.46f, -0.22f);
    exit_obj.bbox_max               = glm::vec3( 0.46f,  0.46f,  0.22f);
    g_VirtualScene["the_exit"]      = exit_obj;

    GLuint VBO_pos, VBO_nrm, VBO_uv, EBO_idx;
    glGenBuffers(1, &VBO_pos);
    glBindBuffer(GL_ARRAY_BUFFER, VBO_pos);
    glBufferData(GL_ARRAY_BUFFER, model_coefficients.size() * sizeof(float), model_coefficients.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(0);

    glGenBuffers(1, &VBO_nrm);
    glBindBuffer(GL_ARRAY_BUFFER, VBO_nrm);
    glBufferData(GL_ARRAY_BUFFER, normal_coefficients.size() * sizeof(float), normal_coefficients.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(1);

    glGenBuffers(1, &VBO_uv);
    glBindBuffer(GL_ARRAY_BUFFER, VBO_uv);
    glBufferData(GL_ARRAY_BUFFER, texture_coefficients.size() * sizeof(float), texture_coefficients.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(2);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glGenBuffers(1, &EBO_idx);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO_idx);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint), indices.data(), GL_STATIC_DRAW);

    glBindVertexArray(0);
}

// Carrega um Vertex Shader de um arquivo GLSL. Veja definição de LoadShader() abaixo.
GLuint LoadShader_Vertex(const char* filename)
{
    // Criamos um identificador (ID) para este shader, informando que o mesmo
    // será aplicado nos vértices.
    GLuint vertex_shader_id = glCreateShader(GL_VERTEX_SHADER);

    // Carregamos e compilamos o shader
    LoadShader(filename, vertex_shader_id);

    // Retorna o ID gerado acima
    return vertex_shader_id;
}

// Carrega um Fragment Shader de um arquivo GLSL . Veja definição de LoadShader() abaixo.
GLuint LoadShader_Fragment(const char* filename)
{
    // Criamos um identificador (ID) para este shader, informando que o mesmo
    // será aplicado nos fragmentos.
    GLuint fragment_shader_id = glCreateShader(GL_FRAGMENT_SHADER);

    // Carregamos e compilamos o shader
    LoadShader(filename, fragment_shader_id);

    // Retorna o ID gerado acima
    return fragment_shader_id;
}

// Função auxilar, utilizada pelas duas funções acima. Carrega código de GPU de
// um arquivo GLSL e faz sua compilação.
void LoadShader(const char* filename, GLuint shader_id)
{
    // Lemos o arquivo de texto indicado pela variável "filename"
    // e colocamos seu conteúdo em memória, apontado pela variável
    // "shader_string".
    std::ifstream file;
    try {
        file.exceptions(std::ifstream::failbit);
        file.open(filename);
    } catch ( std::exception& e ) {
        fprintf(stderr, "ERROR: Cannot open file \"%s\".\n", filename);
        std::exit(EXIT_FAILURE);
    }
    std::stringstream shader;
    shader << file.rdbuf();
    std::string str = shader.str();
    const GLchar* shader_string = str.c_str();
    const GLint   shader_string_length = static_cast<GLint>( str.length() );

    // Define o código do shader GLSL, contido na string "shader_string"
    glShaderSource(shader_id, 1, &shader_string, &shader_string_length);

    // Compila o código do shader GLSL (em tempo de execução)
    glCompileShader(shader_id);

    // Verificamos se ocorreu algum erro ou "warning" durante a compilação
    GLint compiled_ok;
    glGetShaderiv(shader_id, GL_COMPILE_STATUS, &compiled_ok);

    GLint log_length = 0;
    glGetShaderiv(shader_id, GL_INFO_LOG_LENGTH, &log_length);

    // Alocamos memória para guardar o log de compilação.
    // A chamada "new" em C++ é equivalente ao "malloc()" do C.
    GLchar* log = new GLchar[log_length];
    glGetShaderInfoLog(shader_id, log_length, &log_length, log);

    // Imprime no terminal qualquer erro ou "warning" de compilação
    if ( log_length != 0 )
    {
        std::string  output;

        if ( !compiled_ok )
        {
            output += "ERROR: OpenGL compilation of \"";
            output += filename;
            output += "\" failed.\n";
            output += "== Start of compilation log\n";
            output += log;
            output += "== End of compilation log\n";
        }
        else
        {
            output += "WARNING: OpenGL compilation of \"";
            output += filename;
            output += "\".\n";
            output += "== Start of compilation log\n";
            output += log;
            output += "== End of compilation log\n";
        }

        fprintf(stderr, "%s", output.c_str());
    }

    // A chamada "delete" em C++ é equivalente ao "free()" do C
    delete [] log;
}

// Esta função cria um programa de GPU, o qual contém obrigatoriamente um
// Vertex Shader e um Fragment Shader.
GLuint CreateGpuProgram(GLuint vertex_shader_id, GLuint fragment_shader_id)
{
    // Criamos um identificador (ID) para este programa de GPU
    GLuint program_id = glCreateProgram();

    // Definição dos dois shaders GLSL que devem ser executados pelo programa
    glAttachShader(program_id, vertex_shader_id);
    glAttachShader(program_id, fragment_shader_id);

    // Linkagem dos shaders acima ao programa
    glLinkProgram(program_id);

    // Verificamos se ocorreu algum erro durante a linkagem
    GLint linked_ok = GL_FALSE;
    glGetProgramiv(program_id, GL_LINK_STATUS, &linked_ok);

    // Imprime no terminal qualquer erro de linkagem
    if ( linked_ok == GL_FALSE )
    {
        GLint log_length = 0;
        glGetProgramiv(program_id, GL_INFO_LOG_LENGTH, &log_length);

        // Alocamos memória para guardar o log de compilação.
        // A chamada "new" em C++ é equivalente ao "malloc()" do C.
        GLchar* log = new GLchar[log_length];

        glGetProgramInfoLog(program_id, log_length, &log_length, log);

        std::string output;

        output += "ERROR: OpenGL linking of program failed.\n";
        output += "== Start of link log\n";
        output += log;
        output += "\n== End of link log\n";

        // A chamada "delete" em C++ é equivalente ao "free()" do C
        delete [] log;

        fprintf(stderr, "%s", output.c_str());
    }

    // Os "Shader Objects" podem ser marcados para deleção após serem linkados 
    glDeleteShader(vertex_shader_id);
    glDeleteShader(fragment_shader_id);

    // Retornamos o ID gerado acima
    return program_id;
}

// Definição da função que será chamada sempre que a janela do sistema
// operacional for redimensionada, por consequência alterando o tamanho do
// "framebuffer" (região de memória onde são armazenados os pixels da imagem).
void FramebufferSizeCallback(GLFWwindow* window, int width, int height)
{
    // Indicamos que queremos renderizar em toda região do framebuffer. A
    // função "glViewport" define o mapeamento das "normalized device
    // coordinates" (NDC) para "pixel coordinates".  Essa é a operação de
    // "Screen Mapping" ou "Viewport Mapping" vista em aula ({+ViewportMapping2+}).
    glViewport(0, 0, width, height);

    // Atualizamos também a razão que define a proporção da janela (largura /
    // altura), a qual será utilizada na definição das matrizes de projeção,
    // tal que não ocorra distorções durante o processo de "Screen Mapping"
    // acima, quando NDC é mapeado para coordenadas de pixels. Veja slides 205-215 do documento Aula_09_Projecoes.pdf.
    //
    // O cast para float é necessário pois números inteiros são arredondados ao
    // serem divididos!
    g_ScreenRatio = (float)width / height;
}

// Variáveis globais que armazenam a última posição do cursor do mouse, para
// que possamos calcular quanto que o mouse se movimentou entre dois instantes
// de tempo. Utilizadas no callback CursorPosCallback() abaixo.
double g_LastCursorPosX, g_LastCursorPosY;

// Função callback chamada sempre que o usuário aperta algum dos botões do mouse
void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods)
{
    if (IsLossSequenceActive())
    {
        if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_RELEASE)
            g_LeftMouseButtonPressed = false;
        if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_RELEASE)
            g_RightMouseButtonPressed = false;
        if (button == GLFW_MOUSE_BUTTON_MIDDLE && action == GLFW_RELEASE)
            g_MiddleMouseButtonPressed = false;
        return;
    }

    if (action == GLFW_PRESS && g_IntroCameraActive)
        g_IntroCameraReturnRequested = true;

    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS)
    {
        // Se o usuário pressionou o botão esquerdo do mouse, guardamos a
        // posição atual do cursor nas variáveis g_LastCursorPosX e
        // g_LastCursorPosY.  Também, setamos a variável
        // g_LeftMouseButtonPressed como true, para saber que o usuário está
        // com o botão esquerdo pressionado.
        glfwGetCursorPos(window, &g_LastCursorPosX, &g_LastCursorPosY);
        g_LeftMouseButtonPressed = true;
    }
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_RELEASE)
    {
        // Quando o usuário soltar o botão esquerdo do mouse, atualizamos a
        // variável abaixo para false.
        g_LeftMouseButtonPressed = false;
    }
    if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_PRESS)
    {
        // Se o usuário pressionou o botão esquerdo do mouse, guardamos a
        // posição atual do cursor nas variáveis g_LastCursorPosX e
        // g_LastCursorPosY.  Também, setamos a variável
        // g_RightMouseButtonPressed como true, para saber que o usuário está
        // com o botão esquerdo pressionado.
        glfwGetCursorPos(window, &g_LastCursorPosX, &g_LastCursorPosY);
        g_RightMouseButtonPressed = true;
    }
    if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_RELEASE)
    {
        // Quando o usuário soltar o botão esquerdo do mouse, atualizamos a
        // variável abaixo para false.
        g_RightMouseButtonPressed = false;
    }
    if (button == GLFW_MOUSE_BUTTON_MIDDLE && action == GLFW_PRESS)
    {
        // Se o usuário pressionou o botão esquerdo do mouse, guardamos a
        // posição atual do cursor nas variáveis g_LastCursorPosX e
        // g_LastCursorPosY.  Também, setamos a variável
        // g_MiddleMouseButtonPressed como true, para saber que o usuário está
        // com o botão esquerdo pressionado.
        glfwGetCursorPos(window, &g_LastCursorPosX, &g_LastCursorPosY);
        g_MiddleMouseButtonPressed = true;
    }
    if (button == GLFW_MOUSE_BUTTON_MIDDLE && action == GLFW_RELEASE)
    {
        // Quando o usuário soltar o botão esquerdo do mouse, atualizamos a
        // variável abaixo para false.
        g_MiddleMouseButtonPressed = false;
    }
}

// Função callback chamada sempre que o usuário movimentar o cursor do mouse em
// cima da janela OpenGL.
void CursorPosCallback(GLFWwindow* window, double xpos, double ypos)
{
    if (IsLossSequenceActive())
        return;

    // Abaixo executamos o seguinte: caso o botão esquerdo do mouse esteja
    // pressionado, computamos quanto que o mouse se movimento desde o último
    // instante de tempo, e usamos esta movimentação para atualizar os
    // parâmetros que definem a posição da câmera dentro da cena virtual.
    // Assim, temos que o usuário consegue controlar a câmera.

    if (g_LeftMouseButtonPressed)
    {
        // Deslocamento do cursor do mouse em x e y de coordenadas de tela!
        float dx = xpos - g_LastCursorPosX;
        float dy = ypos - g_LastCursorPosY;
    
        // Atualizamos parâmetros da câmera com os deslocamentos
        g_CameraTheta -= 0.01f*dx;
        g_CameraPhi   += 0.01f*dy;
    
        // Em coordenadas esféricas, o ângulo phi deve ficar entre -pi/2 e +pi/2.
        float phimax = 3.141592f/2;
        float phimin = -phimax;
    
        if (g_CameraPhi > phimax)
            g_CameraPhi = phimax;
    
        if (g_CameraPhi < phimin)
            g_CameraPhi = phimin;
    
        // Atualizamos as variáveis globais para armazenar a posição atual do
        // cursor como sendo a última posição conhecida do cursor.
        g_LastCursorPosX = xpos;
        g_LastCursorPosY = ypos;
    }

    if (g_RightMouseButtonPressed)
    {
        // Deslocamento do cursor do mouse em x e y de coordenadas de tela!
        float dx = xpos - g_LastCursorPosX;
        float dy = ypos - g_LastCursorPosY;
    
        // Atualizamos parâmetros da antebraço com os deslocamentos
        g_ForearmAngleZ -= 0.01f*dx;
        g_ForearmAngleX += 0.01f*dy;
    
        // Atualizamos as variáveis globais para armazenar a posição atual do
        // cursor como sendo a última posição conhecida do cursor.
        g_LastCursorPosX = xpos;
        g_LastCursorPosY = ypos;
    }

    if (g_MiddleMouseButtonPressed)
    {
        // Deslocamento do cursor do mouse em x e y de coordenadas de tela!
        float dx = xpos - g_LastCursorPosX;
        float dy = ypos - g_LastCursorPosY;
    
        // Atualizamos parâmetros da antebraço com os deslocamentos
        g_TorsoPositionX += 0.01f*dx;
        g_TorsoPositionY -= 0.01f*dy;
    
        // Atualizamos as variáveis globais para armazenar a posição atual do
        // cursor como sendo a última posição conhecida do cursor.
        g_LastCursorPosX = xpos;
        g_LastCursorPosY = ypos;
    }
}

// Função callback chamada sempre que o usuário movimenta a "rodinha" do mouse.
void ScrollCallback(GLFWwindow* window, double xoffset, double yoffset)
{
    if (IsLossSequenceActive())
        return;

    if (g_IntroCameraActive)
        g_IntroCameraReturnRequested = true;

    // Atualizamos a distância da câmera para a origem utilizando a
    // movimentação da "rodinha", simulando um ZOOM.
    g_CameraDistance -= 0.1f*yoffset;

    // Uma câmera look-at nunca pode estar exatamente "em cima" do ponto para
    // onde ela está olhando, pois isto gera problemas de divisão por zero na
    // definição do sistema de coordenadas da câmera. Isto é, a variável abaixo
    // nunca pode ser zero. Versões anteriores deste código possuíam este bug,
    // o qual foi detectado pelo aluno Vinicius Fraga (2017/2).
    const float verysmallnumber = std::numeric_limits<float>::epsilon();
    if (g_CameraDistance < verysmallnumber)
        g_CameraDistance = verysmallnumber;
}

void Correcao_KeyCallback(int key, int action, int mod);

// Definição da função que será chamada sempre que o usuário pressionar alguma
// tecla do teclado. Veja http://www.glfw.org/docs/latest/input_guide.html#input_key
void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mod)
{
    // =======================
    // Não modifique esta chamada! Ela é utilizada para correção automatizada dos
    // laboratórios. Deve ser sempre o primeiro comando desta função KeyCallback().
    Correcao_KeyCallback(key, action, mod);
    // =======================

    if (action == GLFW_PRESS && key != GLFW_KEY_ESCAPE && g_IntroCameraActive)
        g_IntroCameraReturnRequested = true;

    // Se o usuário pressionar a tecla ESC, fechamos a janela.
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(window, GL_TRUE);

    if (IsLossSequenceActive())
        return;

    // O código abaixo implementa a seguinte lógica:
    //   Se apertar tecla X       então g_AngleX += delta;
    //   Se apertar tecla shift+X então g_AngleX -= delta;
    //   Se apertar tecla Y       então g_AngleY += delta;
    //   Se apertar tecla shift+Y então g_AngleY -= delta;
    //   Se apertar tecla Z       então g_AngleZ += delta;
    //   Se apertar tecla shift+Z então g_AngleZ -= delta;

    float delta = 3.141592 / 16; // 22.5 graus, em radianos.

    if (key == GLFW_KEY_X && action == GLFW_PRESS)
    {
        g_AngleX += (mod & GLFW_MOD_SHIFT) ? -delta : delta;
    }

    if (key == GLFW_KEY_Y && action == GLFW_PRESS)
    {
        g_AngleY += (mod & GLFW_MOD_SHIFT) ? -delta : delta;
    }
    if (key == GLFW_KEY_Z && action == GLFW_PRESS)
    {
        g_AngleZ += (mod & GLFW_MOD_SHIFT) ? -delta : delta;
    }

    // Giro discreto de 90 graus para a esquerda (A ou Seta Esquerda)
    if ((key == GLFW_KEY_A || key == GLFW_KEY_LEFT) && action == GLFW_PRESS &&
        !IsIntroCameraAnimating())
    {
        QueueBallAction(g_Ball, BALL_ACTION_TURN_LEFT);
    }

    // Giro discreto de 90 graus para a direita (D ou Seta Direita)
    if ((key == GLFW_KEY_D || key == GLFW_KEY_RIGHT) && action == GLFW_PRESS &&
        !IsIntroCameraAnimating())
    {
        QueueBallAction(g_Ball, BALL_ACTION_TURN_RIGHT);
    }

    // Salto com curva de Bézier cúbica e animação de deformação (squish)
    if (key == GLFW_KEY_SPACE && action == GLFW_PRESS &&
        !IsIntroCameraAnimating())
    {
        QueueBallAction(g_Ball, BALL_ACTION_JUMP);
    }

    // Rotação orbital da câmera em 3ª pessoa pelas 4 direções fixas (Q e E)
    if (key == GLFW_KEY_Q && action == GLFW_PRESS &&
        !IsIntroCameraAnimating())
    {
        g_Ball.cam_orbit_quadrant = (g_Ball.cam_orbit_quadrant + 1) % 4;
    }
    if (key == GLFW_KEY_E && action == GLFW_PRESS &&
        !IsIntroCameraAnimating())
    {
        g_Ball.cam_orbit_quadrant = (g_Ball.cam_orbit_quadrant + 3) % 4;
    }

    // Alterna entre os modos de câmera: 3ª Pessoa -> 1ª Pessoa -> Orbital Livre (Mouse)
    if (key == GLFW_KEY_C && action == GLFW_PRESS &&
        !IsIntroCameraAnimating())
    {
        g_CameraMode = (CameraMode)(((int)g_CameraMode + 1) % 3);
    }

    // Reinicia a posição da bola, o estado da partida e as animações da HUD
    if (key == GLFW_KEY_BACKSPACE && action == GLFW_PRESS &&
        !IsIntroCameraAnimating())
    {
        ResetBallState(g_Ball);
        InitLevelItems(g_Game, true);
        Hud_ResetAnimations(g_Hud);
        g_FlashLights.clear();
        g_BallGlowTimer = 0.0f;
        g_VictoryCameraPhase = VICTORY_CAMERA_INACTIVE;
        g_VictoryCameraPhaseElapsed = 0.0f;
        g_VictoryCameraOrbitIndex = 0;
    }

    // Se o usuário apertar a tecla P, utilizamos projeção perspectiva.
    if (key == GLFW_KEY_P && action == GLFW_PRESS)
    {
        g_UsePerspectiveProjection = true;
    }

    // Se o usuário apertar a tecla O, utilizamos projeção ortográfica.
    if (key == GLFW_KEY_O && action == GLFW_PRESS)
    {
        g_UsePerspectiveProjection = false;
    }

    // Tecla H: alterna o painel compacto de ajuda de controles na HUD de jogador.
    if (key == GLFW_KEY_H && action == GLFW_PRESS)
    {
        g_ShowControlsHelp = !g_ShowControlsHelp;
    }

    // Tecla F2: alterna a exibição da HUD de jogador (estilo Kula World).
    if (key == GLFW_KEY_F2 && action == GLFW_PRESS)
    {
        g_ShowHud = !g_ShowHud;
    }

    // Tecla F3: alterna o overlay técnico de depuração (FPS, Projeção, Euler, telemetria da bola).
    if (key == GLFW_KEY_F3 && action == GLFW_PRESS)
    {
        g_ShowDebugOverlay = !g_ShowDebugOverlay;
        g_ShowInfoText = g_ShowDebugOverlay;
    }

    // Se o usuário apertar a tecla R, recarregamos os shaders da cena, Skybox, Shadow Map e HUD.
    if (key == GLFW_KEY_R && action == GLFW_PRESS)
    {
        LoadShadersFromFiles();
        Hud_ReloadShaders();
        fprintf(stdout,"Shaders recarregados!\n");
        fflush(stdout);
    }
}

// Definimos o callback para impressão de erros da GLFW no terminal
void ErrorCallback(int error, const char* description)
{
    fprintf(stderr, "ERROR: GLFW: %s\n", description);
}

// Esta função recebe um vértice com coordenadas de modelo p_model e passa o
// mesmo por todos os sistemas de coordenadas armazenados nas matrizes model,
// view, e projection; e escreve na tela as matrizes e pontos resultantes
// dessas transformações.
void TextRendering_ShowModelViewProjection(
    GLFWwindow* window,
    glm::mat4 projection,
    glm::mat4 view,
    glm::mat4 model,
    glm::vec4 p_model
)
{
    if ( !g_ShowInfoText )
        return;

    glm::vec4 p_world = model*p_model;
    glm::vec4 p_camera = view*p_world;
    glm::vec4 p_clip = projection*p_camera;
    glm::vec4 p_ndc = p_clip / p_clip.w;

    float pad = TextRendering_LineHeight(window);

    TextRendering_PrintString(window, " Model matrix             Model     In World Coords.", -1.0f, 1.0f-pad, 1.0f);
    TextRendering_PrintMatrixVectorProduct(window, model, p_model, -1.0f, 1.0f-2*pad, 1.0f);

    TextRendering_PrintString(window, "                                        |  ", -1.0f, 1.0f-6*pad, 1.0f);
    TextRendering_PrintString(window, "                            .-----------'  ", -1.0f, 1.0f-7*pad, 1.0f);
    TextRendering_PrintString(window, "                            V              ", -1.0f, 1.0f-8*pad, 1.0f);

    TextRendering_PrintString(window, " View matrix              World     In Camera Coords.", -1.0f, 1.0f-9*pad, 1.0f);
    TextRendering_PrintMatrixVectorProduct(window, view, p_world, -1.0f, 1.0f-10*pad, 1.0f);

    TextRendering_PrintString(window, "                                        |  ", -1.0f, 1.0f-14*pad, 1.0f);
    TextRendering_PrintString(window, "                            .-----------'  ", -1.0f, 1.0f-15*pad, 1.0f);
    TextRendering_PrintString(window, "                            V              ", -1.0f, 1.0f-16*pad, 1.0f);

    TextRendering_PrintString(window, " Projection matrix        Camera                    In NDC", -1.0f, 1.0f-17*pad, 1.0f);
    TextRendering_PrintMatrixVectorProductDivW(window, projection, p_camera, -1.0f, 1.0f-18*pad, 1.0f);

    int width, height;
    glfwGetFramebufferSize(window, &width, &height);

    glm::vec2 a = glm::vec2(-1, -1);
    glm::vec2 b = glm::vec2(+1, +1);
    glm::vec2 p = glm::vec2( 0,  0);
    glm::vec2 q = glm::vec2(width, height);

    glm::mat4 viewport_mapping = Matrix(
        (q.x - p.x)/(b.x-a.x), 0.0f, 0.0f, (b.x*p.x - a.x*q.x)/(b.x-a.x),
        0.0f, (q.y - p.y)/(b.y-a.y), 0.0f, (b.y*p.y - a.y*q.y)/(b.y-a.y),
        0.0f , 0.0f , 1.0f , 0.0f ,
        0.0f , 0.0f , 0.0f , 1.0f
    );

    TextRendering_PrintString(window, "                                                       |  ", -1.0f, 1.0f-22*pad, 1.0f);
    TextRendering_PrintString(window, "                            .--------------------------'  ", -1.0f, 1.0f-23*pad, 1.0f);
    TextRendering_PrintString(window, "                            V                           ", -1.0f, 1.0f-24*pad, 1.0f);

    TextRendering_PrintString(window, " Viewport matrix           NDC      In Pixel Coords.", -1.0f, 1.0f-25*pad, 1.0f);
    TextRendering_PrintMatrixVectorProductMoreDigits(window, viewport_mapping, p_ndc, -1.0f, 1.0f-26*pad, 1.0f);
}

// Escrevemos na tela os ângulos de Euler definidos nas variáveis globais
// g_AngleX, g_AngleY, e g_AngleZ (overlay de depuração F3, canto superior direito).
void TextRendering_ShowEulerAngles(GLFWwindow* /*window*/)
{
    if ( !g_ShowDebugOverlay )
        return;

    const float virt_h = 720.0f;
    const float virt_w = virt_h * std::max(0.25f, g_ScreenRatio);

    char buffer[80];
    snprintf(buffer, sizeof(buffer), "Euler Z(%.2f) Y(%.2f) X(%.2f)", g_AngleZ, g_AngleY, g_AngleX);
    TextRendering_PrintStringOrtho(buffer, virt_w - 16.0f, virt_h - 74.0f, virt_w, virt_h,
                                   0.74f, glm::vec4(0.92f, 0.96f, 1.0f, 1.0f), TEXT_ALIGN_RIGHT, true);
}

// Exibe telemetria técnica da bola e da partida no overlay de depuração (F3),
// alinhada no espaço virtual 720p no canto superior esquerdo para nunca sobrepor a HUD.
void TextRendering_ShowBallHUD(GLFWwindow* /*window*/)
{
    if ( !g_ShowDebugOverlay )
        return;

    const float virt_h = 720.0f;
    const float virt_w = virt_h * std::max(0.25f, g_ScreenRatio);
    const glm::vec4 debug_col(0.94f, 0.98f, 1.0f, 1.0f);

    const char* cam_names[3] = {
        "3a Pessoa",
        "1a Pessoa",
        "Orbital"
    };

    glm::vec4 grav = -g_Ball.up;
    char line1[128];
    snprintf(
        line1, sizeof(line1),
        "[DEBUG] Bloco:(%d,%d,%d) Grav:(%.0f,%.0f,%.0f)",
        g_Ball.current_block.x, g_Ball.current_block.y, g_Ball.current_block.z,
        grav.x, grav.y, grav.z
    );

    char line2[128];
    snprintf(
        line2, sizeof(line2),
        "Vel:%.2f Bezier:%.2f Sq:(%.2f,%.2f)",
        g_Ball.speed,
        g_Ball.jump_elevation,
        g_Ball.squish_normal_scale, g_Ball.squish_tangent_scale
    );

    char line3[128];
    snprintf(
        line3, sizeof(line3),
        "Cam:%s | Saida:%s",
        cam_names[(int)g_CameraMode],
        AreAllKeysCollected(g_Game) ? "ABERTA" : "TRANCADA"
    );

    TextRendering_PrintStringOrtho(line1, 18.0f, virt_h - 56.0f, virt_w, virt_h, 0.74f, debug_col, TEXT_ALIGN_LEFT, true);
    TextRendering_PrintStringOrtho(line2, 18.0f, virt_h - 76.0f, virt_w, virt_h, 0.74f, debug_col, TEXT_ALIGN_LEFT, true);
    TextRendering_PrintStringOrtho(line3, 18.0f, virt_h - 96.0f, virt_w, virt_h, 0.74f, debug_col, TEXT_ALIGN_LEFT, true);
}

// Escrevemos na tela qual matriz de projeção está sendo utilizada (overlay F3).
void TextRendering_ShowProjection(GLFWwindow* /*window*/)
{
    if ( !g_ShowDebugOverlay )
        return;

    const float virt_h = 720.0f;
    const float virt_w = virt_h * std::max(0.25f, g_ScreenRatio);
    const char* proj_str = g_UsePerspectiveProjection ? "Perspective" : "Orthographic";

    TextRendering_PrintStringOrtho(proj_str, virt_w - 16.0f, virt_h - 52.0f, virt_w, virt_h,
                                   0.78f, glm::vec4(0.92f, 0.96f, 1.0f, 1.0f), TEXT_ALIGN_RIGHT, true);
}

// Escrevemos na tela o número de quadros renderizados por segundo (overlay F3).
void TextRendering_ShowFramesPerSecond(GLFWwindow* /*window*/)
{
    if ( !g_ShowDebugOverlay )
        return;

    // Variáveis estáticas (static) mantém seus valores entre chamadas
    // subsequentes da função!
    static float old_seconds = (float)glfwGetTime();
    static int   ellapsed_frames = 0;
    static char  buffer[20] = "?? fps";

    ellapsed_frames += 1;

    // Recuperamos o número de segundos que passou desde a execução do programa
    float seconds = (float)glfwGetTime();

    // Número de segundos desde o último cálculo do fps
    float ellapsed_seconds = seconds - old_seconds;

    if ( ellapsed_seconds > 1.0f )
    {
        snprintf(buffer, sizeof(buffer), "%.2f fps", ellapsed_frames / ellapsed_seconds);

        old_seconds = seconds;
        ellapsed_frames = 0;
    }

    const float virt_h = 720.0f;
    const float virt_w = virt_h * std::max(0.25f, g_ScreenRatio);

    TextRendering_PrintStringOrtho(buffer, virt_w - 16.0f, virt_h - 30.0f, virt_w, virt_h,
                                   0.84f, glm::vec4(0.82f, 1.0f, 0.86f, 1.0f), TEXT_ALIGN_RIGHT, true);
}

// Função para debugging: imprime no terminal todas informações de um modelo
// geométrico carregado de um arquivo ".obj".
// Veja: https://github.com/syoyo/tinyobjloader/blob/22883def8db9ef1f3ffb9b404318e7dd25fdbb51/loader_example.cc#L98
void PrintObjModelInfo(ObjModel* model)
{
  const tinyobj::attrib_t                & attrib    = model->attrib;
  const std::vector<tinyobj::shape_t>    & shapes    = model->shapes;
  const std::vector<tinyobj::material_t> & materials = model->materials;

  printf("# of vertices  : %d\n", (int)(attrib.vertices.size() / 3));
  printf("# of normals   : %d\n", (int)(attrib.normals.size() / 3));
  printf("# of texcoords : %d\n", (int)(attrib.texcoords.size() / 2));
  printf("# of shapes    : %d\n", (int)shapes.size());
  printf("# of materials : %d\n", (int)materials.size());

  for (size_t v = 0; v < attrib.vertices.size() / 3; v++) {
    printf("  v[%ld] = (%f, %f, %f)\n", static_cast<long>(v),
           static_cast<const double>(attrib.vertices[3 * v + 0]),
           static_cast<const double>(attrib.vertices[3 * v + 1]),
           static_cast<const double>(attrib.vertices[3 * v + 2]));
  }

  for (size_t v = 0; v < attrib.normals.size() / 3; v++) {
    printf("  n[%ld] = (%f, %f, %f)\n", static_cast<long>(v),
           static_cast<const double>(attrib.normals[3 * v + 0]),
           static_cast<const double>(attrib.normals[3 * v + 1]),
           static_cast<const double>(attrib.normals[3 * v + 2]));
  }

  for (size_t v = 0; v < attrib.texcoords.size() / 2; v++) {
    printf("  uv[%ld] = (%f, %f)\n", static_cast<long>(v),
           static_cast<const double>(attrib.texcoords[2 * v + 0]),
           static_cast<const double>(attrib.texcoords[2 * v + 1]));
  }

  // For each shape
  for (size_t i = 0; i < shapes.size(); i++) {
    printf("shape[%ld].name = %s\n", static_cast<long>(i),
           shapes[i].name.c_str());
    printf("Size of shape[%ld].indices: %lu\n", static_cast<long>(i),
           static_cast<unsigned long>(shapes[i].mesh.indices.size()));

    size_t index_offset = 0;

    assert(shapes[i].mesh.num_face_vertices.size() ==
           shapes[i].mesh.material_ids.size());

    printf("shape[%ld].num_faces: %lu\n", static_cast<long>(i),
           static_cast<unsigned long>(shapes[i].mesh.num_face_vertices.size()));

    // For each face
    for (size_t f = 0; f < shapes[i].mesh.num_face_vertices.size(); f++) {
      size_t fnum = shapes[i].mesh.num_face_vertices[f];

      printf("  face[%ld].fnum = %ld\n", static_cast<long>(f),
             static_cast<unsigned long>(fnum));

      // For each vertex in the face
      for (size_t v = 0; v < fnum; v++) {
        tinyobj::index_t idx = shapes[i].mesh.indices[index_offset + v];
        printf("    face[%ld].v[%ld].idx = %d/%d/%d\n", static_cast<long>(f),
               static_cast<long>(v), idx.vertex_index, idx.normal_index,
               idx.texcoord_index);
      }

      printf("  face[%ld].material_id = %d\n", static_cast<long>(f),
             shapes[i].mesh.material_ids[f]);

      index_offset += fnum;
    }

    printf("shape[%ld].num_tags: %lu\n", static_cast<long>(i),
           static_cast<unsigned long>(shapes[i].mesh.tags.size()));
    for (size_t t = 0; t < shapes[i].mesh.tags.size(); t++) {
      printf("  tag[%ld] = %s ", static_cast<long>(t),
             shapes[i].mesh.tags[t].name.c_str());
      printf(" ints: [");
      for (size_t j = 0; j < shapes[i].mesh.tags[t].intValues.size(); ++j) {
        printf("%ld", static_cast<long>(shapes[i].mesh.tags[t].intValues[j]));
        if (j < (shapes[i].mesh.tags[t].intValues.size() - 1)) {
          printf(", ");
        }
      }
      printf("]");

      printf(" floats: [");
      for (size_t j = 0; j < shapes[i].mesh.tags[t].floatValues.size(); ++j) {
        printf("%f", static_cast<const double>(
                         shapes[i].mesh.tags[t].floatValues[j]));
        if (j < (shapes[i].mesh.tags[t].floatValues.size() - 1)) {
          printf(", ");
        }
      }
      printf("]");

      printf(" strings: [");
      for (size_t j = 0; j < shapes[i].mesh.tags[t].stringValues.size(); ++j) {
        printf("%s", shapes[i].mesh.tags[t].stringValues[j].c_str());
        if (j < (shapes[i].mesh.tags[t].stringValues.size() - 1)) {
          printf(", ");
        }
      }
      printf("]");
      printf("\n");
    }
  }

  for (size_t i = 0; i < materials.size(); i++) {
    printf("material[%ld].name = %s\n", static_cast<long>(i),
           materials[i].name.c_str());
    printf("  material.Ka = (%f, %f ,%f)\n",
           static_cast<const double>(materials[i].ambient[0]),
           static_cast<const double>(materials[i].ambient[1]),
           static_cast<const double>(materials[i].ambient[2]));
    printf("  material.Kd = (%f, %f ,%f)\n",
           static_cast<const double>(materials[i].diffuse[0]),
           static_cast<const double>(materials[i].diffuse[1]),
           static_cast<const double>(materials[i].diffuse[2]));
    printf("  material.Ks = (%f, %f ,%f)\n",
           static_cast<const double>(materials[i].specular[0]),
           static_cast<const double>(materials[i].specular[1]),
           static_cast<const double>(materials[i].specular[2]));
    printf("  material.Tr = (%f, %f ,%f)\n",
           static_cast<const double>(materials[i].transmittance[0]),
           static_cast<const double>(materials[i].transmittance[1]),
           static_cast<const double>(materials[i].transmittance[2]));
    printf("  material.Ke = (%f, %f ,%f)\n",
           static_cast<const double>(materials[i].emission[0]),
           static_cast<const double>(materials[i].emission[1]),
           static_cast<const double>(materials[i].emission[2]));
    printf("  material.Ns = %f\n",
           static_cast<const double>(materials[i].shininess));
    printf("  material.Ni = %f\n", static_cast<const double>(materials[i].ior));
    printf("  material.dissolve = %f\n",
           static_cast<const double>(materials[i].dissolve));
    printf("  material.illum = %d\n", materials[i].illum);
    printf("  material.map_Ka = %s\n", materials[i].ambient_texname.c_str());
    printf("  material.map_Kd = %s\n", materials[i].diffuse_texname.c_str());
    printf("  material.map_Ks = %s\n", materials[i].specular_texname.c_str());
    printf("  material.map_Ns = %s\n",
           materials[i].specular_highlight_texname.c_str());
    printf("  material.map_bump = %s\n", materials[i].bump_texname.c_str());
    printf("  material.map_d = %s\n", materials[i].alpha_texname.c_str());
    printf("  material.disp = %s\n", materials[i].displacement_texname.c_str());
    printf("  <<PBR>>\n");
    printf("  material.Pr     = %f\n", materials[i].roughness);
    printf("  material.Pm     = %f\n", materials[i].metallic);
    printf("  material.Ps     = %f\n", materials[i].sheen);
    printf("  material.Pc     = %f\n", materials[i].clearcoat_thickness);
    printf("  material.Pcr    = %f\n", materials[i].clearcoat_thickness);
    printf("  material.aniso  = %f\n", materials[i].anisotropy);
    printf("  material.anisor = %f\n", materials[i].anisotropy_rotation);
    printf("  material.map_Ke = %s\n", materials[i].emissive_texname.c_str());
    printf("  material.map_Pr = %s\n", materials[i].roughness_texname.c_str());
    printf("  material.map_Pm = %s\n", materials[i].metallic_texname.c_str());
    printf("  material.map_Ps = %s\n", materials[i].sheen_texname.c_str());
    printf("  material.norm   = %s\n", materials[i].normal_texname.c_str());
    std::map<std::string, std::string>::const_iterator it(
        materials[i].unknown_parameter.begin());
    std::map<std::string, std::string>::const_iterator itEnd(
        materials[i].unknown_parameter.end());

    for (; it != itEnd; it++) {
      printf("  material.%s = %s\n", it->first.c_str(), it->second.c_str());
    }
    printf("\n");
  }
}

// set makeprg=cd\ ..\ &&\ make\ run\ >/dev/null
// vim: set spell spelllang=pt_br :

