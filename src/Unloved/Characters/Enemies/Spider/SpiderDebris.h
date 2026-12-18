#pragma once

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <cstdint>
#include <string>

namespace Hell { struct Transform; }

namespace Unloved {
struct SkinnedGameObject;

class SpiderDebris {
public:
    bool Detach(SkinnedGameObject& spider, const std::string& meshName, const Hell::Transform& pose,
                glm::vec3 extents, float mass, glm::vec3 impulse, glm::vec3 spin);
    void Update(float deltaTime);
    void CleanUp();

private:
    uint64_t m_physicsId = 0;
    uint64_t m_objectId = 0;
    float m_age = 0.0f;
    glm::mat4 m_modelOffset{1.0f};
};
}
