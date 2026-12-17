#include "StandaloneScene.h"

#include "Hell/Backend/BackEnd.h"
#include "Hell/Geometry/PrimitiveMesh.h"
#include "Hell/Input.h"
#include "Hell/Physics/Physics.h"
#include "Hell/Render/API/OpenGL/GL_commands.h"
#include "Hell/Render/API/OpenGL/GL_resource_manager.h"
#include "Hell/ResourceManagement/ResourceManager.h"
#include "Hell/Serialization/Json.h"
#include "Hell/Time.h"

#include <glad/gl.h>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
    constexpr char SCENE_PATH[] = "res/scenes/standalone-room.json";
    constexpr char GEOMETRY_NAME[] = "StandaloneRoomGeometry";
    constexpr char SHADER_NAME[] = "StandaloneRoom";

    struct Box {
        glm::vec3 position;
        glm::vec3 size;
        glm::vec3 color;
    };

    struct Room {
        glm::vec3 cameraFootPosition;
        glm::vec3 lightPosition;
        glm::vec3 lightColor;
        float lightIntensity;
        std::vector<Box> boxes;
    };

    glm::vec3 ReadVector(const nlohmann::json& object, const char* name) {
        const auto& value = object.at(name);
        if (!value.is_array() || value.size() != 3) {
            throw std::runtime_error(std::string(name) + " must contain three numbers");
        }
        const auto values = value.get<std::array<float, 3>>();
        if (!std::ranges::all_of(values, [](float component) { return std::isfinite(component); })) {
            throw std::runtime_error(std::string(name) + " must contain finite values");
        }
        return {values[0], values[1], values[2]};
    }

    bool LoadRoom(Room& room) {
        nlohmann::json scene;
        if (!Hell::Json::LoadFromFile(scene, SCENE_PATH)) {
            std::cerr << "Could not load " << SCENE_PATH << '\n';
            return false;
        }

        try {
            const auto& light = scene.at("light");
            room.cameraFootPosition = ReadVector(scene, "cameraFootPosition");
            room.lightPosition = ReadVector(light, "position");
            room.lightColor = ReadVector(light, "color");
            room.lightIntensity = light.at("intensity").get<float>();
            if (!std::isfinite(room.lightIntensity) || room.lightIntensity < 0 ||
                glm::any(glm::lessThan(room.lightColor, glm::vec3(0)))) {
                throw std::runtime_error("Light intensity and color must be nonnegative and finite");
            }

            const auto& boxes = scene.at("boxes");
            if (!boxes.is_array() || boxes.empty()) {
                throw std::runtime_error("The room must contain at least one box");
            }
            for (const auto& source : boxes) {
                Box box{ReadVector(source, "position"), ReadVector(source, "size"), ReadVector(source, "color")};
                if (glm::any(glm::lessThanEqual(box.size, glm::vec3(0))) ||
                    glm::any(glm::lessThan(box.color, glm::vec3(0)))) {
                    throw std::runtime_error("Box extents must be positive and colors must be nonnegative");
                }
                room.boxes.push_back(box);
            }
            return true;
        }
        catch (const std::exception& error) {
            std::cerr << "Could not read " << SCENE_PATH << " (" << error.what() << ")\n";
            return false;
        }
    }

    void DrawRoom(const Room& room, const Mesh& cube, const glm::vec3& cameraPosition, const glm::vec3& direction) {
        const int width = Hell::BackEnd::GetDrawableWidth();
        const int height = Hell::BackEnd::GetDrawableHeight();
        if (width <= 0 || height <= 0) return;

        glViewport(0, 0, width, height);
        glClearColor(0.015f, 0.018f, 0.025f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glm::mat4 projection = glm::perspectiveRH_ZO(glm::radians(65.0f), float(width) / float(height), 0.03f, 50.0f);
        // Hell's OpenGL backend uses an upper-left clip origin.
        projection[1][1] = -projection[1][1];
        const glm::mat4 view = glm::lookAtRH(cameraPosition, cameraPosition + direction, {0.0f, 1.0f, 0.0f});
        OpenGL::SetUniformMat4("u_projectionView", projection * view);
        for (const Box& box : room.boxes) {
            const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), box.position), box.size);
            OpenGL::SetUniformMat4("u_model", model);
            OpenGL::SetUniformVec3("u_baseColor", box.color);
            const auto* indexOffset = reinterpret_cast<const void*>(sizeof(uint32_t) * cube.baseIndex);
            glDrawElementsBaseVertex(GL_TRIANGLES, cube.indexCount, GL_UNSIGNED_INT, indexOffset, cube.baseVertex);
        }
    }

    int RunRoom(const Room& room) {
        auto& shader = OpenGL::ResourceManager::LoadShader("Standalone", SHADER_NAME, {"GL_room.vert", "GL_room.frag"});
        if (!shader.GetHandle()) return 1;

        auto& geometry = Hell::ResourceManager::CreateMeshBuffer(GEOMETRY_NAME);
        const uint32_t cubeId = geometry.AddMesh(Hell::PrimitiveMesh::GenerateCubeVertices(), Hell::PrimitiveMesh::GenerateCubeIndices(), "Cube");
        const Mesh* cube = geometry.GetMeshById(cubeId);
        if (!cube) return 1;

        Hell::Physics::Init();
        const PhysicsFilterData roomFilter{RAYCAST_ENABLED, ENVIROMENT_OBSTACLE, CHARACTER_CONTROLLER};
        std::vector<uint64_t> roomActors;
        for (const Box& box : room.boxes) {
            Hell::Transform transform;
            transform.position = box.position;
            roomActors.push_back(Hell::Physics::CreateRigidStaticBoxFromExtents(transform, box.size, roomFilter));
        }
        const PhysicsFilterData cameraFilter{RAYCAST_DISABLED, CHARACTER_CONTROLLER, ENVIROMENT_OBSTACLE};
        const uint64_t controllerId = Hell::Physics::CreateCharacterController(0, room.cameraFootPosition, 1.1f, 0.25f, cameraFilter);
        auto& camera = *Hell::Physics::GetCharacterControllerById(controllerId);
        camera.SetPosition(room.cameraFootPosition);

        OpenGL::BindShader(SHADER_NAME);
        OpenGL::SetUniformVec3("u_lightPosition", room.lightPosition);
        OpenGL::SetUniformVec3("u_lightColor", room.lightColor);
        OpenGL::SetUniformFloat("u_lightIntensity", room.lightIntensity);
        glBindVertexArray(OpenGL::ResourceManager::GetMeshBuffer(geometry.GetOpenGLId()).GetVAO());
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);

        std::cout << "Standalone room loaded. WASD moves, arrows look, and Esc exits." << std::endl;
        float yaw = 0.0f;
        float pitch = -0.17f;
        while (Hell::BackEnd::WindowIsOpen()) {
            namespace Input = Hell::Input;
            Hell::BackEnd::BeginFrame();
            if (Input::KeyPressed(HELL_KEY_ESCAPE)) Hell::BackEnd::ForceCloseWindow();
            if (Hell::BackEnd::WindowHasFocus()) {
                const float dt = Hell::Time::DeltaTime();
                yaw += (Input::KeyDown(HELL_KEY_RIGHT) - Input::KeyDown(HELL_KEY_LEFT)) * 1.7f * dt;
                pitch = std::clamp(pitch + (Input::KeyDown(HELL_KEY_UP) - Input::KeyDown(HELL_KEY_DOWN)) * 1.7f * dt, -1.4f, 1.4f);
                const glm::vec3 forward(std::sin(yaw), 0.0f, -std::cos(yaw));
                const glm::vec3 right(std::cos(yaw), 0.0f, std::sin(yaw));
                glm::vec3 movement = forward * float(Input::KeyDown(HELL_KEY_W) - Input::KeyDown(HELL_KEY_S)) +
                    right * float(Input::KeyDown(HELL_KEY_D) - Input::KeyDown(HELL_KEY_A));
                if (glm::dot(movement, movement) > 1.0f) movement = glm::normalize(movement);
                camera.Move((movement * 2.8f + glm::vec3(0.0f, -4.0f, 0.0f)) * dt);
            }
            const glm::vec3 position = camera.GetFootPosition() + glm::vec3(0.0f, 1.45f, 0.0f);
            const glm::vec3 direction(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
            DrawRoom(room, *cube, position, direction);
            Hell::BackEnd::EndFrame();
        }

        Hell::Physics::MarkCharacterControllerForRemoval(controllerId);
        for (const uint64_t id : roomActors) Hell::Physics::RemoveRigidStatic(id);
        Hell::Physics::FlushPendingRemovals();
        return 0;
    }
}

int RunStandaloneScene() {
    Room room{};
    if (!LoadRoom(room)) return 1;

    const Hell::BackEnd::StartupSettings settings{
        .title = "Hell | Standalone Room",
        .windowedWidth = 960,
        .windowedHeight = 540,
        .loadAssets = false,
    };
    if (!Hell::BackEnd::Init(settings)) return 1;

    const int result = RunRoom(room);
    Hell::BackEnd::CleanUp();
    return result;
}
