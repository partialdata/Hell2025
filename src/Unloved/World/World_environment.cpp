#include "World.h"

#include "Unloved/Maps/Map.h"
#include "Unloved/Systems/Ocean/Ocean.h"

#include <glm/glm.hpp>

namespace Unloved::World {
    glm::vec3 g_moonlightDirection = glm::normalize(glm::vec3(-0.5f, 0.2f, 0.0f));

    bool HasLoadedMap() {
        return !GetMaps().empty();
    }

    bool HasOcean() {
        return HasLoadedMap();
    }

    void RefreshOceanPhysics() {
        if (HasOcean()) Ocean::CreatePhysicsPlane();
        else            Ocean::DestroyPhysicsPlane();
    }

    void UpdateEnvironment() {
        g_moonlightDirection = glm::normalize(glm::vec3(-0.5f, 0.2f, 0.0f));
    }

    const glm::vec3& GetMoonlightDirection() {
        return g_moonlightDirection;
    }
}
