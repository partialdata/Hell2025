#pragma once

#include <glm/vec3.hpp>

namespace Unloved::SpiderBlood {
    enum class Burst { Hit, Sever, Death, Landing, Rupture };
    void SpawnHit(const glm::vec3& position, const glm::vec3& normal, Burst burst = Burst::Hit);
    void Update(float deltaTime);
    void Clear();
}
