#ifndef _HUD_H
#define _HUD_H

#include <string>
#include <vector>

struct GLFWwindow;

// Estado desacoplado consumido pelo renderizador 2D da HUD de jogador
struct HudState {
    int score;
    int target_score;

    float time_remaining;
    float max_time;

    int keys_collected;
    int total_keys;

    int coins_collected;
    int total_coins;

    std::vector<bool> bonus_collected;

    bool exit_unlocked;
    bool level_completed;
    bool is_dead;
    bool time_out;

    // Mensagem contextual em ASCII puro (dejavufont.h: códigos 32..126)
    std::string status_message;
    float status_timer;

    // Temporizadores de animação de feedback visual (baseados em Delta t)
    float score_pop_timer;
    float key_pop_timer;
    float bonus_pop_timer;
    float elapsed_time;
};

void Hud_Init();
void Hud_ReloadShaders();
void Hud_ResetAnimations(HudState& hud);
void Hud_TriggerScorePop(HudState& hud);
void Hud_TriggerKeyPop(HudState& hud);
void Hud_TriggerBonusPop(HudState& hud);
void Hud_Update(HudState& hud, float dt);

// Renderiza a HUD completa do jogador (ampulheta, chaves, placar, frutas/moedas, banner)
// e, opcionalmente, o painel de ajuda de controles [H].
void Hud_Render(GLFWwindow* window, const HudState& hud, float screen_ratio,
                bool show_controls_help, int camera_mode);

#endif // _HUD_H
