#ifndef _LEVEL_OBJECTS_H
#define _LEVEL_OBJECTS_H

#include <cmath>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "ball_movement.h"
#include "matrices.h"

// Tipos de objetos interativos presentes no nível
enum GameObjectType {
  OBJ_COIN = 0,
  OBJ_KEY = 1,
  OBJ_SPIKE = 2,
  OBJ_EXIT = 3
};

// Instância de um item, obstáculo ou saída sobre a face de um bloco
struct LevelItem {
  GridCoord block;          // Bloco do grid ao qual o objeto está associado
  glm::vec4 surface_normal; // Normal da face do bloco onde o objeto repousa
  GameObjectType type;
  bool collected;
  float collision_radius; // Raio da esfera de colisão (colecionáveis/saída)
  glm::vec3 aabb_half;    // Meia-dimensão da AABB (usado para obstáculos/espinhos)
  float height_offset;    // Distância do centro do objeto até a face do bloco
  int points;
};

// Estado global da partida / progressão no nível
struct GameState {
  std::vector<LevelItem> items;
  int score;
  int coins_collected;
  int total_coins;
  bool has_key;
  bool level_completed;
  bool is_dead;
  float state_timer;
  std::string status_message;
  float status_timer;
};

// Constrói uma matriz de rotação que alinha o eixo +Y local à normal da superfície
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

// Posição base no mundo do centro de um item sobre a face do bloco
inline glm::vec4 GetLevelItemWorldPos(const LevelItem &item, float bob_offset = 0.0f) {
  glm::vec4 block_center = BlockCenterWorld(item.block);
  return block_center +
         (BLOCK_HALF + item.height_offset + bob_offset) * item.surface_normal;
}

// Inicializa todos os colecionáveis, chave, obstáculos e saída do nível
inline void InitLevelItems(GameState &game) {
  game.items.clear();
  game.score = 0;
  game.coins_collected = 0;
  game.total_coins = 0;
  game.has_key = false;
  game.level_completed = false;
  game.is_dead = false;
  game.state_timer = 0.0f;
  game.status_message = "Colete a chave no topo do arco e siga para a saida!";
  game.status_timer = 4.5f;

  auto add_coin = [&](int x, int y, int z, glm::vec4 normal) {
    LevelItem item;
    item.block = {x, y, z};
    item.surface_normal = normal;
    item.type = OBJ_COIN;
    item.collected = false;
    item.collision_radius = 0.34f;
    item.aabb_half = glm::vec3(0.30f, 0.30f, 0.30f);
    item.height_offset = 0.45f;
    item.points = 100;
    game.items.push_back(item);
    game.total_coins++;
  };

  // Moedas distribuídas ao longo do percurso (passarela, anel, arco e ilha final)
  add_coin(0, 0, -2, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(2, 0, -3, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(2, 0, -4, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(0, 2, -5, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(2, 2, -5, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(0, 0, -9, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_coin(2, 0, -9, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));

  // Chave no topo central do arco vertical (exige escalar a parede)
  {
    LevelItem key;
    key.block = {1, 2, -5};
    key.surface_normal = glm::vec4(0.0f, 1.0f, 0.0f, 0.0f);
    key.type = OBJ_KEY;
    key.collected = false;
    key.collision_radius = 0.40f;
    key.aabb_half = glm::vec3(0.35f, 0.35f, 0.35f);
    key.height_offset = 0.50f;
    key.points = 500;
    game.items.push_back(key);
  }

  // Obstáculos (espinhos) que exigem salto com SPACE ou desvio pelo anel
  auto add_spike = [&](int x, int y, int z, glm::vec4 normal) {
    LevelItem spike;
    spike.block = {x, y, z};
    spike.surface_normal = normal;
    spike.type = OBJ_SPIKE;
    spike.collected = false;
    spike.collision_radius = 0.42f;
    spike.aabb_half = glm::vec3(0.55f, 0.28f, 0.55f);
    spike.height_offset = 0.25f;
    spike.points = 0;
    game.items.push_back(spike);
  };

  add_spike(0, 0, -4, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
  add_spike(1, 0, -5, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));

  // Saída (Exit) na ilha final após o salto
  {
    LevelItem exit_gate;
    exit_gate.block = {1, 0, -9};
    exit_gate.surface_normal = glm::vec4(0.0f, 1.0f, 0.0f, 0.0f);
    exit_gate.type = OBJ_EXIT;
    exit_gate.collected = false;
    exit_gate.collision_radius = 0.55f;
    exit_gate.aabb_half = glm::vec3(0.50f, 0.50f, 0.50f);
    exit_gate.height_offset = 0.55f;
    exit_gate.points = 1000;
    game.items.push_back(exit_gate);
  }
}

// Matriz de modelagem para cada item, com animação baseada no tempo (current_time)
inline glm::mat4 GetLevelItemModelMatrix(const LevelItem &item, float current_time) {
  float bob = 0.0f;
  float spin = 0.0f;

  if (item.type == OBJ_COIN) {
    bob = 0.06f * std::sin(current_time * 3.0f + (float)item.block.x + (float)item.block.z);
    spin = current_time * 2.4f;
  } else if (item.type == OBJ_KEY) {
    bob = 0.08f * std::sin(current_time * 2.6f);
    spin = current_time * 1.8f;
  } else if (item.type == OBJ_EXIT) {
    bob = 0.04f * std::sin(current_time * 2.0f);
    spin = current_time * 1.5f;
  }

  glm::vec4 pos = GetLevelItemWorldPos(item, bob);
  glm::mat4 align = AlignUpToNormalMatrix(item.surface_normal);

  if (item.type == OBJ_SPIKE) {
    return Matrix_Translate(pos.x, pos.y, pos.z) * align;
  }

  return Matrix_Translate(pos.x, pos.y, pos.z) * align * Matrix_Rotate_Y(spin);
}

// Teste de intersecção Esfera x Esfera em 3D
inline bool TestSphereSphereIntersection(glm::vec4 c1, float r1, glm::vec4 c2, float r2) {
  float dx = c1.x - c2.x;
  float dy = c1.y - c2.y;
  float dz = c1.z - c2.z;
  float dist_sq = dx * dx + dy * dy + dz * dz;
  float rad_sum = r1 + r2;
  return dist_sq <= (rad_sum * rad_sum);
}

// Teste de intersecção Esfera x AABB em 3D (usado para os obstáculos/espinhos)
inline bool TestSphereAABBIntersection(glm::vec4 sphere_center, float radius,
                                       glm::vec4 box_center, glm::vec3 half_extents) {
  float min_x = box_center.x - half_extents.x;
  float max_x = box_center.x + half_extents.x;
  float min_y = box_center.y - half_extents.y;
  float max_y = box_center.y + half_extents.y;
  float min_z = box_center.z - half_extents.z;
  float max_z = box_center.z + half_extents.z;

  float closest_x = std::max(min_x, std::min(sphere_center.x, max_x));
  float closest_y = std::max(min_y, std::min(sphere_center.y, max_y));
  float closest_z = std::max(min_z, std::min(sphere_center.z, max_z));

  float dx = sphere_center.x - closest_x;
  float dy = sphere_center.y - closest_y;
  float dz = sphere_center.z - closest_z;

  return (dx * dx + dy * dy + dz * dz) <= (radius * radius);
}

// Atualiza colisões entre a bola e os itens do nível, além de queda/vitória/derrota
inline void UpdateLevelCollisions(GameState &game, BallState &ball, float dt) {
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
      InitLevelItems(game);
    }
    return;
  }

  if (game.level_completed) {
    return;
  }

  // Verifica queda livre fora das plataformas
  if (ball.is_falling && ball.fall_distance > 10.0f) {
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

    glm::vec4 item_pos = GetLevelItemWorldPos(item);

    if (item.type == OBJ_COIN) {
      if (TestSphereSphereIntersection(ball.position_world, BALL_RADIUS, item_pos,
                                       item.collision_radius)) {
        item.collected = true;
        game.coins_collected++;
        game.score += item.points;
        game.status_message = "Moeda coletada! +100 pts";
        game.status_timer = 1.5f;
      }
    } else if (item.type == OBJ_KEY) {
      if (TestSphereSphereIntersection(ball.position_world, BALL_RADIUS, item_pos,
                                       item.collision_radius)) {
        item.collected = true;
        game.has_key = true;
        game.score += item.points;
        game.status_message = "Chave coletada! Saida destravada (+500 pts)";
        game.status_timer = 3.0f;
      }
    } else if (item.type == OBJ_SPIKE) {
      // Usa raio levemente reduzido para evitar colisões injustas nas quinas
      if (TestSphereAABBIntersection(ball.position_world, BALL_RADIUS * 0.85f,
                                     item_pos, item.aabb_half)) {
        game.is_dead = true;
        game.state_timer = 1.5f;
        game.status_message = "Voce atingiu os espinhos! Reiniciando...";
        game.status_timer = 1.5f;
        return;
      }
    } else if (item.type == OBJ_EXIT) {
      if (TestSphereSphereIntersection(ball.position_world, BALL_RADIUS, item_pos,
                                       item.collision_radius)) {
        if (game.has_key) {
          game.level_completed = true;
          game.score += item.points;
          game.status_message =
              "NIVEL CONCLUIDO! (+1000 pts) Pressione BACKSPACE para reiniciar";
          game.status_timer = 999.0f;
        } else {
          game.status_message = "Saida trancada! Colete a chave no topo do arco.";
          game.status_timer = 2.0f;
        }
      }
    }
  }
}

#endif // _LEVEL_OBJECTS_H
