#ifndef VOXEL_RAY_H
#define VOXEL_RAY_H

#include <glm/glm.hpp>
#include <cmath>
#include <limits>
#include <optional>

struct VoxelHit
{
    glm::ivec3 cell;
    std::optional<glm::ivec3> previous;
};

template<class IsHit>
std::optional<VoxelHit> traceVoxel(glm::vec3 origin, glm::vec3 direction, float maxDistance, IsHit isHit)
{
    const float length = glm::length(direction);
    if (length == 0 || maxDistance < 0) return std::nullopt;
    direction /= length;
    glm::ivec3 cell(glm::floor(origin));
    glm::ivec3 step(0);
    const float infinity = std::numeric_limits<float>::infinity();
    glm::vec3 next(infinity), stride(infinity);
    for (int axis = 0; axis < 3; ++axis)
    {
        if (direction[axis] == 0) continue;
        step[axis] = direction[axis] > 0 ? 1 : -1;
        const int boundary = cell[axis] + (step[axis] > 0 ? 1 : 0);
        next[axis] = (boundary - origin[axis]) / direction[axis];
        stride[axis] = std::abs(1 / direction[axis]);
    }

    std::optional<glm::ivec3> previous;
    for (;;)
    {
        if (isHit(cell)) return VoxelHit{cell, previous};
        int axis = next.x <= next.y ? 0 : 1;
        if (next.z < next[axis]) axis = 2;
        if (next[axis] > maxDistance) return std::nullopt;
        // Choose one axis on ties so placement always uses a face-neighbor.
        previous = cell;
        cell[axis] += step[axis];
        next[axis] += stride[axis];
    }
}

#endif
