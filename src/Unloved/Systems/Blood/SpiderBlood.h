#pragma once

#include <glm/vec3.hpp>

namespace Unloved::SpiderBlood {
    void SpawnHit(const glm::vec3& position, const glm::vec3& normal);
    void Update(float deltaTime);
    void Clear();
}
