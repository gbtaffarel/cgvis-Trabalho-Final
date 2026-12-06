#ifndef _LEVEL_OBJECTS_H
#define _LEVEL_OBJECTS_H

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "ball_movement.h"
#include "matrices.h"

// Tipos de objetos interativos presentes no nível (alinhados aos .obj em data/obj/)
enum GameObjectType {
  OBJ_COIN = 0,
  OBJ_KEY = 1,
  OBJ_BANANA = 2,
  OBJ_SPIKE = 3,
  OBJ_EXIT = 4
};

// Evento disparado na coleta de um item (alimenta efeitos de iluminação e pulso na HUD)
struct CollectEvent {
  glm::vec4 position_world;
  glm::vec3 color;
  GameObjectType type;
  int points;
};

// Instância de um item, obstáculo ou saída sobre uma das 6 faces de um bloco
struct LevelItem {
  GridCoord block;          // Bloco do grid ao qual o objeto está associado
  glm::vec4 surface_normal; // Normal unitária da face (w = 0.0f)
  GameObjectType type;
  bool collected;
  int slot_index;           // Índice do slot (chaves ou frutas bônus)
  float collision_radius;   // Raio da esfera de colisão (colecionáveis/saída)
  float collision_height;   // Altura do centro de colisão acima da face do bloco
  glm::vec3 aabb_half;      // Meia-dimensão da AABB no espaço canônico (espinhos)
  float scale;              // Fator de escala do modelo .obj
  int points;
};

// Estado global da partida / progressão no nível
struct GameState {
  std::vector<LevelItem> items;
  std::vector<CollectEvent> recent_events;

  int score;
  int target_score;
  int best_score;

  int coins_collected;
  int total_coins;

  int keys_collected;
  int total_keys;

  std::vector<bool> bonus_collected; // Estado por slot de fruta bônus

  float max_time;
  float time_remaining;

  bool level_completed;
  bool is_dead;
  bool time_out;
  float state_timer;

  // Mensagem contextual em ASCII puro (dejavufont.h suporta códigos 32..126)
  std::string status_message;
  float status_timer;
};

// Matriz ortonormal 4x4 que alinha o eixo +Y local à normal da superfície
// (sistema destro conforme Aula 02 e Aula 08).
inline glm::mat4 AlignUpToNormalMatrix(glm::vec4 surface_normal) {
  glm::vec4 up = surface_normal / norm(surface_normal);
  glm::vec4 ref(0.0f, 0.0f, 1.0f, 0.0f);
  if (std::fabs(dotproduct(up, ref)) > 0.9f) {
    ref = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
  }
  glm::vec4 right = crossproduct(up, ref);
  right = right / norm(right);
  glm::vec4 forward = crossproduct(right, up);
  forward = forward / norm(forward);

  return Matrix(
      right.x, up.x, forward.x, 0.0f,
      right.y, up.y, forward.y, 0.0f,
      right.z, up.z, forward.z, 0.0f,
      0.0f,    0.0f, 0.0f,      1.0f);
}

// Ponto no centro da face do bloco onde o item está apoiado (w = 1.0f)
inline glm::vec4 GetLevelItemFaceOrigin(const LevelItem &item, float bob_offset = 0.0f) {
  return BlockCenterWorld(item.block) +
         (BLOCK_HALF + bob_offset) * item.surface_normal;
}

// Centro geométrico da hitbox do item no sistema global (w = 1.0f)
inline glm::vec4 GetLevelItemCollisionCenter(const LevelItem &item) {
  glm::vec4 center = BlockCenterWorld(item.block) +
                     (BLOCK_HALF + item.collision_height) *
                         item.surface_normal;
  if (item.type == OBJ_EXIT) {
    center.y += 0.60f;
  }
  return center;
}

inline bool AreAllKeysCollected(const GameState &game) {
  return game.total_keys > 0 && game.keys_collected >= game.total_keys;
}

// Inicializa todos os colecionáveis, chaves, frutas bônus, espinhos e saída do nível
inline void InitLevelItems(GameState &game, bool preserve_best = true) {
  int prev_best = preserve_best ? game.best_score : 5000;
  if (prev_best < 5000) {
    prev_best = 5000;
  }

  game.items.clear();
  game.recent_events.clear();
  game.score = 0;
  game.target_score = 5000;
  game.best_score = prev_best;

  game.coins_collected = 0;
  game.total_coins = 0;
  game.keys_collected = 0;
  game.total_keys = 0;
  game.bonus_collected.clear();

  game.max_time = 90.0f;
  game.time_remaining = game.max_time;

  game.level_completed = false;
  game.is_dead = false;
  game.time_out = false;
  game.state_timer = 0.0f;
  game.status_message = "Colete as chaves e chegue a saida!";
  game.status_timer = 4.0f;

  auto add_coin = [&](int x, int y, int z, glm::vec4 normal) {
    LevelItem item;
    item.block = {x, y, z};
    item.surface_normal = normal;
    item.type = OBJ_COIN;
    item.collected = false;
    item.slot_index = -1;
    item.collision_radius = 0.36f;
    item.collision_height = 0.45f;
    item.aabb_half = glm::vec3(0.32f, 0.32f, 0.32f);
    item.scale = 1.15f;
    item.points = 100;
    game.items.push_back(item);
    game.total_coins++;
  };

  auto add_key = [&](int x, int y, int z, glm::vec4 normal) {
    LevelItem item;
    item.block = {x, y, z};
    item.surface_normal = normal;
    item.type = OBJ_KEY;
    item.collected = false;
    item.slot_index = game.total_keys;
    item.collision_radius = 0.42f;
    item.collision_height = 0.50f;
    item.aabb_half = glm::vec3(0.35f, 0.35f, 0.35f);
    item.scale = 1.20f;
    item.points = 500;
    game.items.push_back(item);
    game.total_keys++;
  };

  auto add_banana = [&](int x, int y, int z, glm::vec4 normal) {
    LevelItem item;
    item.block = {x, y, z};
    item.surface_normal = normal;
    item.type = OBJ_BANANA;
    item.collected = false;
    item.slot_index = (int)game.bonus_collected.size();
    item.collision_radius = 0.42f;
    item.collision_height = 0.52f;
    item.aabb_half = glm::vec3(0.36f, 0.36f, 0.36f);
    item.scale = 1.05f;
    item.points = 1000;
    game.items.push_back(item);
    game.bonus_collected.push_back(false);
  };

  auto add_spike = [&](int x, int y, int z, glm::vec4 normal) {
    LevelItem item;
    item.block = {x, y, z};
    item.surface_normal = normal;
    item.type = OBJ_SPIKE;
    item.collected = false;
    item.slot_index = -1;
    item.collision_radius = 0.45f;
    item.collision_height = 0.25f;
    item.aabb_half = glm::vec3(0.68f, 0.24f, 0.68f);
    item.scale = 1.75f;
    item.points = 0;
    game.items.push_back(item);
  };

  // Moedas distribuídas pela passarela, anel, arco vertical e ilha final
  add_coin(0, 0, -1, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(0, 0, -2, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(1, 0, -3, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(2, 0, -3, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(2, 0, -4, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(2, 2, -5, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(1, 0, -6, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(2, 0, -9, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));

  // 2 Chaves (como na referência visual):
  // - Chave 1 no topo do arco vertical (exige escalar parede côncava)
  // - Chave 2 na face lateral +X do anel (exige dobra convexa em borda externa)
  add_key(1, 2, -5, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_key(2, 0, -4, glm::vec4(1.0f, 0.0f, 0.0f, 0.0f));

  // 3 Frutas bônus (bananas) em posições de recompensa
  add_banana(0, 2, -5, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_banana(1, 0, -3, glm::vec4(0.0f, -1.0f, 0.0f, 0.0f)); // Face inferior do anel
  add_banana(0, 0, -9, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));

  // Obstáculos (espinhos) que exigem salto Bézier (SPACE) ou desvio
  add_spike(0, 0, -4, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_spike(1, 0, -5, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));

  // Saída na face esquerda do primeiro bloco à frente da posição inicial
  {
    LevelItem exit_gate;
    exit_gate.block = {0, 0, -1};
    exit_gate.surface_normal = glm::vec4(-1.0f, 0.0f, 0.0f, 0.0f);
    exit_gate.type = OBJ_EXIT;
    exit_gate.collected = false;
    exit_gate.slot_index = -1;
    exit_gate.collision_radius = 0.55f;
    exit_gate.collision_height = 0.04f;
    exit_gate.aabb_half = glm::vec3(0.50f, 0.50f, 0.50f);
    exit_gate.scale = 1.60f;
    exit_gate.points = 1000;
    game.items.push_back(exit_gate);
  }

  game.target_score = game.best_score;
}

// Matriz de modelagem para cada instância de item, animada por tempo (current_time)
inline glm::mat4 GetLevelItemModelMatrix(const LevelItem &item, float current_time,
                                         bool exit_unlocked = false) {
  float bob = 0.0f;
  float spin = 0.0f;
  float phase = 0.7f * (float)item.block.x + 1.1f * (float)item.block.z;

  if (item.type == OBJ_COIN) {
    bob = 0.06f * std::sin(current_time * 3.0f + phase);
    spin = current_time * 2.4f + phase;
  } else if (item.type == OBJ_KEY) {
    bob = 0.08f * std::sin(current_time * 2.6f + phase);
    spin = current_time * 1.9f;
  } else if (item.type == OBJ_BANANA) {
    bob = 0.07f * std::sin(current_time * 2.4f + phase);
    spin = current_time * 1.6f;
  } else if (item.type == OBJ_EXIT) {
    bob = 0.05f * std::sin(current_time * (exit_unlocked ? 3.2f : 1.6f));
    spin = current_time * (exit_unlocked ? 2.6f : 1.1f);
  }

  glm::vec4 origin = GetLevelItemFaceOrigin(item, bob);
  glm::mat4 align = AlignUpToNormalMatrix(item.surface_normal);

  if (item.type == OBJ_SPIKE) {
    // spikes.obj já tem base apoiada em y = 0.000
    return Matrix_Translate(origin.x, origin.y, origin.z) * align *
           Matrix_Scale(item.scale, 1.15f, item.scale);
  }

  if (item.type == OBJ_BANANA) {
    // banana.obj tem centro XZ levemente deslocado em (+0.046, -0.064)
    return Matrix_Translate(origin.x, origin.y, origin.z) * align *
           Matrix_Rotate_Y(spin) *
           Matrix_Scale(item.scale, item.scale, item.scale) *
           Matrix_Translate(-0.046f, 0.0f, 0.064f);
  }

  if (item.type == OBJ_EXIT) {
    glm::vec4 center = GetLevelItemCollisionCenter(item) + bob * item.surface_normal;
    return Matrix_Translate(center.x, center.y, center.z) *
           Matrix_Rotate_Y(1.57079633f + spin) *
           Matrix_Scale(item.scale, item.scale, item.scale) *
           Matrix_Translate(-0.521741f, -0.424333f, 0.025635f);
  }

  // coin.obj e key.obj já têm base levemente elevada acima de y = 0
  return Matrix_Translate(origin.x, origin.y, origin.z) * align *
         Matrix_Rotate_Y(spin) *
         Matrix_Scale(item.scale, item.scale, item.scale);
}

// Teste estático Esfera x Esfera em 3D (Aula 24 - Detecção de Colisão)
inline bool TestSphereSphereIntersection(glm::vec4 c1, float r1,
                                         glm::vec4 c2, float r2) {
  glm::vec4 diff = c1 - c2; // Ponto - Ponto = Vetor (w = 0)
  float dist_sq = dotproduct(diff, diff);
  float rad_sum = r1 + r2;
  return dist_sq <= (rad_sum * rad_sum);
}

// Teste contínuo Segmento [a, b] x Esfera (s, r) para evitar tunneling
// Fórmula quadrática da Aula 24 - Detecção de Colisão (págs. 13-17) restrita a t in [0, 1]
inline bool TestSegmentSphereIntersection(glm::vec4 a, glm::vec4 b,
                                          glm::vec4 s, float radius) {
  if (TestSphereSphereIntersection(a, 0.0f, s, radius) ||
      TestSphereSphereIntersection(b, 0.0f, s, radius)) {
    return true;
  }

  glm::vec4 d = b - a; // Vetor direção do segmento (w = 0)
  float A = dotproduct(d, d);
  if (A < 1e-8f) {
    return false;
  }

  glm::vec4 m = a - s; // Vetor (a - s) (w = 0)
  float B = 2.0f * dotproduct(d, m);
  float C = dotproduct(m, m) - radius * radius;
  float delta = B * B - 4.0f * A * C;

  if (delta < 0.0f) {
    return false;
  }

  float sqrt_delta = std::sqrt(delta);
  float t1 = (-B - sqrt_delta) / (2.0f * A);
  float t2 = (-B + sqrt_delta) / (2.0f * A);

  return (t1 >= 0.0f && t1 <= 1.0f) || (t2 >= 0.0f && t2 <= 1.0f);
}

// Teste Esfera x AABB em espaço canônico local do obstáculo via transformação inversa M^-1
// (Aula 24 - Detecção de Colisão, p. 12: suporta espinhos em qualquer face do bloco!)
inline bool TestSphereCanonicalSpikeIntersection(glm::vec4 sphere_world, float radius,
                                                 const LevelItem &spike) {
  glm::vec4 box_center_world = GetLevelItemCollisionCenter(spike);
  glm::mat4 align = AlignUpToNormalMatrix(spike.surface_normal);

  // Como align é ortonormal, align^-1 = align^T (Aula 08)
  glm::vec4 diff_world = sphere_world - box_center_world;
  glm::vec4 local_p = glm::transpose(align) * diff_world;

  float hx = spike.aabb_half.x;
  float hy = spike.aabb_half.y;
  float hz = spike.aabb_half.z;

  float cx = std::max(-hx, std::min(local_p.x, hx));
  float cy = std::max(-hy, std::min(local_p.y, hy));
  float cz = std::max(-hz, std::min(local_p.z, hz));

  float dx = local_p.x - cx;
  float dy = local_p.y - cy;
  float dz = local_p.z - cz;
  return (dx * dx + dy * dy + dz * dz) <= (radius * radius);
}

// Atualiza temporizador do nível, colisões contínuas e estados de vitória/derrota
inline void UpdateLevelGameplay(GameState &game, BallState &ball,
                                glm::vec4 prev_ball_pos, float dt) {
  if (dt > 0.05f) dt = 0.05f;
  if (dt <= 0.0f) return;

  if (game.status_timer > 0.0f) {
    game.status_timer = std::max(0.0f, game.status_timer - dt);
    if (game.status_timer == 0.0f && !game.is_dead && !game.level_completed) {
      game.status_message.clear();
    }
  }

  if (game.is_dead) {
    game.state_timer -= dt;
    if (game.state_timer <= 0.0f) {
      ResetBallState(ball);
      InitLevelItems(game, true);
    }
    return;
  }

  if (game.level_completed) {
    return;
  }

  // Temporizador regressivo da fase (baseado em Delta t, Aula 24 - Animação)
  game.time_remaining = std::max(0.0f, game.time_remaining - dt);
  if (game.time_remaining <= 0.0f) {
    game.time_out = true;
    game.is_dead = true;
    game.state_timer = 1.8f;
    game.status_message = "Tempo esgotado! Reiniciando nivel...";
    game.status_timer = 1.8f;
    return;
  }

  // Queda fora das plataformas detectada pela física da bola
  if (ball.fell_out_of_bounds) {
    game.is_dead = true;
    game.state_timer = 1.2f;
    game.status_message = "Voce caiu! Reiniciando nivel...";
    game.status_timer = 1.2f;
    return;
  }

  for (LevelItem &item : game.items) {
    if (item.collected) {
      continue;
    }

    glm::vec4 item_center = GetLevelItemCollisionCenter(item);

    if (item.type == OBJ_COIN) {
      if (TestSegmentSphereIntersection(prev_ball_pos, ball.position_world,
                                        item_center,
                                        BALL_RADIUS + item.collision_radius)) {
        item.collected = true;
        game.coins_collected++;
        game.score += item.points;
        if (game.score > game.best_score) game.best_score = game.score;
        game.status_message = "Moeda coletada! +100 pts";
        game.status_timer = 1.4f;
        game.recent_events.push_back(
            {item_center, glm::vec3(1.0f, 0.82f, 0.18f), OBJ_COIN, item.points});
      }
    } else if (item.type == OBJ_KEY) {
      if (TestSegmentSphereIntersection(prev_ball_pos, ball.position_world,
                                        item_center,
                                        BALL_RADIUS + item.collision_radius)) {
        item.collected = true;
        game.keys_collected++;
        game.score += item.points;
        if (game.score > game.best_score) game.best_score = game.score;

        if (AreAllKeysCollected(game)) {
          game.status_message = "Todas as chaves coletadas! Saida aberta (+500 pts)";
        } else {
          game.status_message = "Chave coletada! Falta 1 chave (+500 pts)";
        }
        game.status_timer = 2.8f;
        game.recent_events.push_back(
            {item_center, glm::vec3(1.0f, 0.92f, 0.25f), OBJ_KEY, item.points});
      }
    } else if (item.type == OBJ_BANANA) {
      if (TestSegmentSphereIntersection(prev_ball_pos, ball.position_world,
                                        item_center,
                                        BALL_RADIUS + item.collision_radius)) {
        item.collected = true;
        if (item.slot_index >= 0 &&
            item.slot_index < (int)game.bonus_collected.size()) {
          game.bonus_collected[item.slot_index] = true;
        }
        game.score += item.points;
        if (game.score > game.best_score) game.best_score = game.score;
        game.status_message = "Fruta bonus coletada! +1000 pts";
        game.status_timer = 2.0f;
        game.recent_events.push_back(
            {item_center, glm::vec3(0.45f, 1.0f, 0.25f), OBJ_BANANA, item.points});
      }
    } else if (item.type == OBJ_SPIKE) {
      // Testa no ponto atual e ponto médio do passo para evitar atravessar espinhos
      glm::vec4 mid_pos = prev_ball_pos + 0.5f * (ball.position_world - prev_ball_pos);
      if (TestSphereCanonicalSpikeIntersection(ball.position_world, BALL_RADIUS * 0.85f, item) ||
          TestSphereCanonicalSpikeIntersection(mid_pos, BALL_RADIUS * 0.85f, item)) {
        game.is_dead = true;
        game.state_timer = 1.5f;
        game.status_message = "Voce atingiu os espinhos! Reiniciando...";
        game.status_timer = 1.5f;
        return;
      }
    } else if (item.type == OBJ_EXIT) {
      if (TestSegmentSphereIntersection(prev_ball_pos, ball.position_world,
                                        item_center,
                                        BALL_RADIUS + item.collision_radius)) {
        if (AreAllKeysCollected(game)) {
          game.level_completed = true;
          int time_bonus = (int)(game.time_remaining) * 20;
          game.score += item.points + time_bonus;
          if (game.score > game.best_score) game.best_score = game.score;
          game.target_score = game.best_score;
          game.status_message =
              "NIVEL CONCLUIDO! Pressione BACKSPACE para jogar novamente";
          game.status_timer = 999.0f;
          game.recent_events.push_back(
              {item_center, glm::vec3(0.15f, 1.0f, 0.55f), OBJ_EXIT, item.points + time_bonus});
        } else {
          game.status_message = "Saida trancada! Colete todas as chaves.";
          game.status_timer = 2.0f;
        }
      }
    }
  }
}

#endif // _LEVEL_OBJECTS_H
