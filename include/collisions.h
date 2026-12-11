#ifndef _COLLISIONS_H
#define _COLLISIONS_H

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

// Teste estático Esfera x Esfera em 3D (Aula 24 - Detecção de Colisão)
bool TestSphereSphereIntersection(glm::vec4 c1, float r1,
                                  glm::vec4 c2, float r2);

// Teste contínuo Segmento [a, b] x Esfera (s, r) para evitar tunneling
bool TestSegmentSphereIntersection(glm::vec4 a, glm::vec4 b,
                                   glm::vec4 s, float radius);

// Teste Esfera x AABB alinhada aos eixos; retorna vetor diferença e distância^2
bool TestSphereAABBIntersection(glm::vec4 sphere_center, float radius,
                                glm::vec4 box_center, glm::vec3 box_half_extents,
                                glm::vec4& out_diff, float& out_dist_sq);

// Teste Esfera x OBB em espaço canônico local via transformação inversa M^-1 = M^T
bool TestSphereOrientedBoxIntersection(glm::vec4 sphere_world, float radius,
                                       glm::vec4 box_center_world,
                                       const glm::mat4& box_align,
                                       glm::vec3 box_half_extents);

// Teste Segmento [start, end] x AABB pelo método dos slabs
bool TestSegmentAABBIntersection(const glm::vec3& start, const glm::vec3& end,
                                 const glm::vec3& center,
                                 const glm::vec3& half_extent);

#endif // _COLLISIONS_H
