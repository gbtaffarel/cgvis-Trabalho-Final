#include "collisions.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <glm/matrix.hpp>

// Definida em matrices.h (compilada em main.cpp)
float dotproduct(glm::vec4 u, glm::vec4 v);

// Teste estático Esfera x Esfera em 3D (Aula 24 - Detecção de Colisão)
bool TestSphereSphereIntersection(glm::vec4 c1, float r1,
                                  glm::vec4 c2, float r2)
{
    glm::vec4 diff = c1 - c2; // Ponto - Ponto = Vetor (w = 0)
    float dist_sq = dotproduct(diff, diff);
    float rad_sum = r1 + r2;
    return dist_sq <= (rad_sum * rad_sum);
}

// Teste contínuo Segmento [a, b] x Esfera (s, r) para evitar tunneling
// Fórmula quadrática da Aula 24 - Detecção de Colisão (págs. 13-17) restrita a t in [0, 1]
bool TestSegmentSphereIntersection(glm::vec4 a, glm::vec4 b,
                                   glm::vec4 s, float radius)
{
    if (TestSphereSphereIntersection(a, 0.0f, s, radius) ||
        TestSphereSphereIntersection(b, 0.0f, s, radius))
    {
        return true;
    }

    glm::vec4 d = b - a; // Vetor direção do segmento (w = 0)
    float A = dotproduct(d, d);
    if (A < 1e-8f)
    {
        return false;
    }

    glm::vec4 m = a - s; // Vetor (a - s) (w = 0)
    float B = 2.0f * dotproduct(d, m);
    float C = dotproduct(m, m) - radius * radius;
    float delta = B * B - 4.0f * A * C;

    if (delta < 0.0f)
    {
        return false;
    }

    float sqrt_delta = std::sqrt(delta);
    float t1 = (-B - sqrt_delta) / (2.0f * A);
    float t2 = (-B + sqrt_delta) / (2.0f * A);

    return (t1 >= 0.0f && t1 <= 1.0f) || (t2 >= 0.0f && t2 <= 1.0f);
}

// Teste Esfera x AABB alinhada aos eixos
bool TestSphereAABBIntersection(glm::vec4 sphere_center, float radius,
                                glm::vec4 box_center, glm::vec3 box_half_extents,
                                glm::vec4& out_diff, float& out_dist_sq)
{
    float qx = std::max(box_center.x - box_half_extents.x,
                        std::min(sphere_center.x, box_center.x + box_half_extents.x));
    float qy = std::max(box_center.y - box_half_extents.y,
                        std::min(sphere_center.y, box_center.y + box_half_extents.y));
    float qz = std::max(box_center.z - box_half_extents.z,
                        std::min(sphere_center.z, box_center.z + box_half_extents.z));

    out_diff = glm::vec4(sphere_center.x - qx,
                         sphere_center.y - qy,
                         sphere_center.z - qz,
                         0.0f);
    out_dist_sq = dotproduct(out_diff, out_diff);
    return out_dist_sq < (radius * radius);
}

// Teste Esfera x AABB em espaço canônico local do obstáculo via transformação inversa M^-1
// (Aula 24 - Detecção de Colisão, p. 12: suporta espinhos em qualquer face do bloco!)
bool TestSphereOrientedBoxIntersection(glm::vec4 sphere_world, float radius,
                                       glm::vec4 box_center_world,
                                       const glm::mat4& box_align,
                                       glm::vec3 box_half_extents)
{
    // Como box_align é ortonormal, box_align^-1 = box_align^T (Aula 08)
    glm::vec4 diff_world = sphere_world - box_center_world;
    glm::vec4 local_p = glm::transpose(box_align) * diff_world;

    float cx = std::max(-box_half_extents.x, std::min(local_p.x, box_half_extents.x));
    float cy = std::max(-box_half_extents.y, std::min(local_p.y, box_half_extents.y));
    float cz = std::max(-box_half_extents.z, std::min(local_p.z, box_half_extents.z));

    float dx = local_p.x - cx;
    float dy = local_p.y - cy;
    float dz = local_p.z - cz;
    return (dx * dx + dy * dy + dz * dz) <= (radius * radius);
}

// Teste Segmento [start, end] x AABB centrada em center (método dos slabs)
bool TestSegmentAABBIntersection(const glm::vec3& start, const glm::vec3& end,
                                 const glm::vec3& center,
                                 const glm::vec3& half_extent)
{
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
