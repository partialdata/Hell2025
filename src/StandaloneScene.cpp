#include "StandaloneScene.h"

#include "Hell/AssetCompiler/AssimpImporter.h"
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
#include <bit>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
    using Hell::AssetCompiler::GlbMaterial;
    using Hell::AssetCompiler::GlbModel;
    using Hell::AssetCompiler::GlbTexture;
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
        std::string modelPath;
        glm::vec3 modelPosition{0.0f};
    };

    struct RoomModel {
        std::vector<GLuint> textures;
        std::vector<uint32_t> meshIds;

        ~RoomModel() {
            if (!textures.empty()) glDeleteTextures(static_cast<GLsizei>(textures.size()), textures.data());
        }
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

    bool LoadRoom(const char* scenePath, Room& room) {
        nlohmann::json scene;
        if (!Hell::Json::LoadFromFile(scene, scenePath)) {
            std::cerr << "Could not load " << scenePath << '\n';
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
            if (scene.contains("model")) {
                const auto& model = scene.at("model");
                room.modelPath = model.at("path").get<std::string>();
                if (room.modelPath.empty()) throw std::runtime_error("Model path must not be empty");
                room.modelPosition = ReadVector(model, "position");
            }
            return true;
        }
        catch (const std::exception& error) {
            std::cerr << "Could not read " << scenePath << " (" << error.what() << ")\n";
            return false;
        }
    }

    GLint GetTextureWrap(TextureWrapMode wrap) {
        switch (wrap) {
            case TextureWrapMode::CLAMP_TO_EDGE: return GL_CLAMP_TO_EDGE;
            case TextureWrapMode::MIRRORED_REPEAT: return GL_MIRRORED_REPEAT;
            default: return GL_REPEAT;
        }
    }

    bool UploadRoomModel(const GlbModel& asset, Hell::MeshBuffer& geometry, RoomModel& model) {
        GLint maxSize = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
        for (const GlbTexture& source : asset.materialData.textures) {
            const TextureMip& pixels = source.pixels;
            if (pixels.width > static_cast<uint32_t>(maxSize) || pixels.height > static_cast<uint32_t>(maxSize)) {
                std::cerr << "A GLB texture exceeds the OpenGL size limit\n";
                return false;
            }
            const auto levels = static_cast<GLsizei>(std::bit_width(std::max(pixels.width, pixels.height)));
            GLuint texture = 0;
            glCreateTextures(GL_TEXTURE_2D, 1, &texture);
            model.textures.push_back(texture);
            glTextureStorage2D(texture, levels, source.srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, pixels.width, pixels.height);
            glTextureSubImage2D(texture, 0, 0, 0, pixels.width, pixels.height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data.data());
            glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GetTextureWrap(source.wrapS));
            glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GetTextureWrap(source.wrapT));
            glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glGenerateTextureMipmap(texture);
        }
        for (const MeshData& mesh : asset.model.meshes) {
            const uint32_t meshId = geometry.AddMesh(mesh.vertices, mesh.indices, mesh.name);
            if (!geometry.GetMeshById(meshId)) return false;
            model.meshIds.push_back(meshId);
        }
        return true;
    }

    void DrawMesh(const Mesh& mesh) {
        const auto* indexOffset = reinterpret_cast<const void*>(sizeof(uint32_t) * mesh.baseIndex);
        glDrawElementsBaseVertex(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, indexOffset, mesh.baseVertex);
    }

    void BindGlbMaterial(const GlbMaterial& material, const RoomModel& model) {
        OpenGL::SetUniformVec3("u_baseColor", glm::vec3(material.baseColor));
        OpenGL::SetUniformVec4("u_materialFactors", material.roughness, material.metallic,
                              material.normalScale, material.occlusionStrength);
        const std::array indices{material.baseColorTexture, material.normalTexture,
                                 material.metallicRoughnessTexture, material.occlusionTexture};
        int textureMask = 0;
        for (uint32_t slot = 0; slot < indices.size(); ++slot) {
            const int index = indices[slot];
            glBindTextureUnit(slot, index >= 0 ? model.textures[index] : 0);
            if (index >= 0) textureMask |= 1 << slot;
        }
        OpenGL::SetUniformInt("u_materialTextures", textureMask);
    }

    void DrawRoom(const Room& room, Hell::MeshBuffer& geometry, const Mesh& cube, const GlbModel& asset,
                  const RoomModel& model, const glm::vec3& cameraPosition, const glm::vec3& direction) {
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
        OpenGL::SetUniformBool("u_drawGlb", false);
        for (const Box& box : room.boxes) {
            const glm::mat4 transform = glm::scale(glm::translate(glm::mat4(1.0f), box.position), box.size);
            OpenGL::SetUniformMat4("u_model", transform);
            OpenGL::SetUniformVec3("u_baseColor", box.color);
            DrawMesh(cube);
        }

        if (!model.meshIds.empty()) {
            OpenGL::SetUniformBool("u_drawGlb", true);
            OpenGL::SetUniformMat4("u_model", glm::translate(glm::mat4(1.0f), room.modelPosition));
            OpenGL::SetUniformVec3("u_cameraPosition", cameraPosition);
            for (size_t i = 0; i < model.meshIds.size(); ++i) {
                BindGlbMaterial(asset.materialData.materials[asset.materialData.meshMaterials[i]], model);
                DrawMesh(*geometry.GetMeshById(model.meshIds[i]));
            }
        }
    }

    int RunRoom(const Room& room) {
        auto& shader = OpenGL::ResourceManager::LoadShader("Standalone", SHADER_NAME, {"GL_room.vert", "GL_room.frag"});
        if (!shader.GetHandle()) return 1;

        auto& geometry = Hell::ResourceManager::CreateMeshBuffer(GEOMETRY_NAME);
        const uint32_t cubeId = geometry.AddMesh(Hell::PrimitiveMesh::GenerateCubeVertices(), Hell::PrimitiveMesh::GenerateCubeIndices(), "Cube");
        GlbModel asset;
        RoomModel model;
        if (!room.modelPath.empty()) {
            if (!Hell::AssetCompiler::ImportGlb(room.modelPath, asset) || !UploadRoomModel(asset, geometry, model)) return 1;
            std::cout << "Loaded GLB '" << room.modelPath << "' with " << model.meshIds.size()
                      << " meshes and " << model.textures.size() << " textures\n";
            asset.model = {};
            asset.materialData.textures.clear();
        }
        const Mesh* cube = geometry.GetMeshById(cubeId);
        if (!cube) return 1;

        Hell::Physics::Init();
        const PhysicsFilterData roomFilter{RAYCAST_ENABLED, ENVIROMENT_OBSTACLE, CHARACTER_CONTROLLER};
        for (const Box& box : room.boxes) {
            Hell::Transform transform;
            transform.position = box.position;
            Hell::Physics::CreateRigidStaticBoxFromExtents(transform, box.size, roomFilter);
        }
        const PhysicsFilterData cameraFilter{RAYCAST_DISABLED, CHARACTER_CONTROLLER, ENVIROMENT_OBSTACLE};
        const uint64_t controllerId = Hell::Physics::CreateCharacterController(0, room.cameraFootPosition, 1.1f, 0.25f, cameraFilter);
        auto* controller = Hell::Physics::GetCharacterControllerById(controllerId);
        if (!controller) return 1;
        auto& camera = *controller;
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
            DrawRoom(room, geometry, *cube, asset, model, position, direction);
            Hell::BackEnd::EndFrame();
        }

        return 0;
    }
}

int RunStandaloneScene(const char* scenePath, const Hell::BackEnd::StartupSettings& settings) {
    Room room{};
    if (!LoadRoom(scenePath, room)) return 1;
    if (!Hell::BackEnd::Init(settings)) return 1;

    const int result = RunRoom(room);
    Hell::Physics::CleanUp();
    Hell::BackEnd::CleanUp();
    return result;
}
