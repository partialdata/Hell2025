#include "Hell/Render/API/OpenGL/GL_resource_manager.h"
#include "Unloved/Render/API/OpenGL/GL_renderer.h"
#include "Unloved/Render/RenderDataManager.h"
#include "Unloved/Systems/HeightMap/HeightMap.h"
#include "Unloved/Viewport/ViewportManager.h"

#include "Hell/ResourceManagement/ResourceManager.h"

#include <array>
#include <limits>

namespace OpenGL::Renderer {
    using namespace Unloved;

    namespace {
        bool g_terrainDisplacementDirty = true;
        std::array<glm::vec2, TERRAIN_DISPLACEMENT_LAYER_COUNT> g_previousDisplacementTargets {
            glm::vec2(std::numeric_limits<float>::max()),
            glm::vec2(std::numeric_limits<float>::max()),
            glm::vec2(std::numeric_limits<float>::max()),
            glm::vec2(std::numeric_limits<float>::max())
        };
        float g_previousDisplacementTextureScaling = -1.0f;

        void SetTerrainMaterialUniforms() {
            int32_t fallbackMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("Ground_MudVeg");
            if (fallbackMaterialIndex == -1) fallbackMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("CheckerBoard");
            if (fallbackMaterialIndex == -1) fallbackMaterialIndex = 0;
            int32_t grassMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("Grass");
            int32_t dirtRoadMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("DirtRoad");
            int32_t rockFaceMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("RockFace");
            int32_t sandMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("Sand");
            OpenGL::SetUniformInt("u_terrainMaterial0", grassMaterialIndex == -1 ? fallbackMaterialIndex : grassMaterialIndex);
            OpenGL::SetUniformInt("u_terrainMaterial1", dirtRoadMaterialIndex == -1 ? fallbackMaterialIndex : dirtRoadMaterialIndex);
            OpenGL::SetUniformInt("u_terrainMaterial2", rockFaceMaterialIndex == -1 ? fallbackMaterialIndex : rockFaceMaterialIndex);
            OpenGL::SetUniformInt("u_terrainMaterial3", sandMaterialIndex == -1 ? fallbackMaterialIndex : sandMaterialIndex);
        }
    }

    void UploadWorldHeightData();
    void GenerateHeightMapVertexData();
    void DrawHeightMap();

    void RefreshHeightMapGeometry(bool uploadWorldHeightData) {
        if (uploadWorldHeightData) {
            UploadWorldHeightData();
        }
        GenerateHeightMapVertexData();
    }

    void HeightMapPass() {
        DrawHeightMap();
    }

    void UploadWorldHeightData() {
        OpenGLFrameBuffer* worldFramebuffer = OpenGL::ResourceManager::GetFrameBufferPtr("World");
        OpenGLFrameBuffer* roadFramebuffer = OpenGL::ResourceManager::GetFrameBufferPtr("Road");
        if (!worldFramebuffer) return;
        if (!roadFramebuffer) return;

        const std::vector<float>& worldHeightData = HeightMap::GetWorldHeightData();
        const std::vector<uint32_t>& worldTerrainControlData = HeightMap::GetWorldTerrainControlData();
        const uint32_t textureWidth = HeightMap::GetWorldTextureWidth();
        const uint32_t textureHeight = HeightMap::GetWorldTextureHeight();
        if (worldHeightData.empty() || textureWidth == 0 || textureHeight == 0) return;
        if (worldTerrainControlData.size() != worldHeightData.size()) return;

        static std::vector<float> gpuHeightData;
        gpuHeightData.resize(worldHeightData.size());
        for (size_t i = 0; i < worldHeightData.size(); i++) gpuHeightData[i] = worldHeightData[i] / HEIGHTMAP_SCALE_Y;

        // Resize the runtime textures to the assembled world
        if (worldFramebuffer->GetWidth() != textureWidth || worldFramebuffer->GetHeight() != textureHeight) {
            worldFramebuffer->Resize(textureWidth, textureHeight);

            const int roadScale = 4;
            roadFramebuffer->Resize(textureWidth * roadScale, textureHeight * roadScale);
        }

        GLuint heightMapHandle = worldFramebuffer->GetColorAttachmentHandleByName("HeightMap");
        GLuint terrainControlHandle = worldFramebuffer->GetColorAttachmentHandleByName("TerrainControl");
        glTextureSubImage2D(heightMapHandle, 0, 0, 0, textureWidth, textureHeight, GL_RED, GL_FLOAT, gpuHeightData.data());
        glTextureSubImage2D(terrainControlHandle, 0, 0, 0, textureWidth, textureHeight, GL_RED_INTEGER, GL_UNSIGNED_INT, worldTerrainControlData.data());
        glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        g_terrainDisplacementDirty = true;
    }

    void UploadTerrainControlRegion(int32_t x, int32_t z, int32_t width, int32_t height,
        int32_t rowLength, std::span<const uint32_t> data) {
        if (x < 0 || z < 0 || width <= 0 || height <= 0 || rowLength < width) return;
        if (data.size() < static_cast<size_t>(height - 1) * rowLength + width) return;
        OpenGLFrameBuffer* worldFramebuffer = OpenGL::ResourceManager::GetFrameBufferPtr("World");
        if (!worldFramebuffer) return;
        if (static_cast<uint64_t>(x) + width > worldFramebuffer->GetWidth() ||
            static_cast<uint64_t>(z) + height > worldFramebuffer->GetHeight()) return;

        const GLuint textureHandle = worldFramebuffer->GetColorAttachmentHandleByName("TerrainControl");
        if (!textureHandle) return;

        GLint previousRowLength = 0;
        GLint previousAlignment = 0;
        glGetIntegerv(GL_UNPACK_ROW_LENGTH, &previousRowLength);
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousAlignment);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, rowLength);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTextureSubImage2D(textureHandle, 0, x, z, width, height, GL_RED_INTEGER, GL_UNSIGNED_INT, data.data());

        glPixelStorei(GL_UNPACK_ROW_LENGTH, previousRowLength);
        glPixelStorei(GL_UNPACK_ALIGNMENT, previousAlignment);
        glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        g_terrainDisplacementDirty = true;
    }

    void UpdateTerrainDisplacementBuffer() {
#if TERRAIN_DISPLACEMENT_ENABLED
        OpenGLFrameBuffer* worldFramebuffer = OpenGL::ResourceManager::GetFrameBufferPtr("World");
        OpenGLShader* shader = OpenGL::ResourceManager::GetShaderPtr("TerrainDisplacementBuffer");
        Hell::TextureArray* displacementBuffer = Hell::ResourceManager::GetTextureArrayPtr("TerrainDisplacement");
        if (!worldFramebuffer || !shader || !displacementBuffer) return;
        if (worldFramebuffer->GetWidth() <= 1 || worldFramebuffer->GetHeight() <= 1) return;

        const std::vector<ViewportData>& viewportData = Unloved::RenderDataManager::GetViewportData();
        if (viewportData.size() < TERRAIN_DISPLACEMENT_LAYER_COUNT) return;

        const float maximumDensity = float(1 << (TERRAIN_DISPLACEMENT_TESSELLATION_LEVEL - 1));
        std::array<glm::vec2, TERRAIN_DISPLACEMENT_LAYER_COUNT> snappedTargets;
        for (int i = 0; i < TERRAIN_DISPLACEMENT_LAYER_COUNT; i++) {
            glm::vec2 controlPosition = glm::vec2(viewportData[i].viewPos.x, viewportData[i].viewPos.z) / HEIGHTMAP_SCALE_XZ;
            snappedTargets[i] = glm::round(controlPosition * maximumDensity) / maximumDensity;
            g_terrainDisplacementDirty |= snappedTargets[i] != g_previousDisplacementTargets[i];
        }

        float textureScaling = 1.0f;
        if (RenderDataManager::IsHeightMapEditing()) textureScaling = 0.1f;
        g_terrainDisplacementDirty |= textureScaling != g_previousDisplacementTextureScaling;
        if (!g_terrainDisplacementDirty) return;

        OpenGL::BindShader("TerrainDisplacementBuffer");
        OpenGL::BindSSBO(SSBO_IDX_SAMPLERS, "Samplers");
        OpenGL::BindSSBO(SSBO_IDX_MATERIALS, "Materials");
        OpenGL::BindSSBO(SSBO_IDX_VIEWPORT_DATA, "ViewportData");
        SetTerrainMaterialUniforms();
        OpenGL::SetUniformFloat("u_textureScaling", textureScaling);

        glBindImageTexture(0, displacementBuffer->GetHandle(), 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F);
        OpenGL::BindTextureUnit(0, worldFramebuffer->GetColorAttachmentHandleByName("HeightMap"));
        OpenGL::BindTextureUnit(1, worldFramebuffer->GetColorAttachmentHandleByName("TerrainControl"));

        const uint32_t groupCountX = (displacementBuffer->GetWidth() + 7) / 8;
        const uint32_t groupCountY = (displacementBuffer->GetHeight() + 7) / 8;
        OpenGL::DispatchCompute(groupCountX, groupCountY, TERRAIN_DISPLACEMENT_LAYER_COUNT);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        g_previousDisplacementTargets = snappedTargets;
        g_previousDisplacementTextureScaling = textureScaling;
        g_terrainDisplacementDirty = false;
#endif
    }

    void GenerateHeightMapVertexData() {
        const auto chunks = HeightMap::GetChunks();
        if (chunks.empty()) return;

        OpenGLFrameBuffer* worldFramebuffer = OpenGL::ResourceManager::GetFrameBufferPtr("World");
        OpenGLShader* shader = OpenGL::ResourceManager::GetShaderPtr("HeightMapVertexGeneration");
        if (!worldFramebuffer) return;
        if (!shader) return;

        Hell::MeshBuffer& heightMapMeshBuffer = Hell::ResourceManager::GetMeshBuffer("HeightMapGeometry");
        OpenGLMeshBuffer& glHeightMapMeshBuffer = OpenGL::ResourceManager::GetMeshBuffer("HeightMapGeometry");

        OpenGL::BindShader("HeightMapVertexGeneration");
        glBindImageTexture(0, worldFramebuffer->GetColorAttachmentHandleByName("HeightMap"), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);

        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SSBO_IDX_HEIGHTMAP_VERTEX_OUTPUT, glHeightMapMeshBuffer.GetVBO());

        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT | GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);

        for (const HeightMapChunk& chunk : chunks) {
            Mesh* mesh = heightMapMeshBuffer.GetMeshById(chunk.meshId);
            if (!mesh) continue;

            OpenGL::SetUniformInt("u_baseVertex", mesh->baseVertex);
            OpenGL::SetUniformInt("u_chunkX", chunk.coord.x);
            OpenGL::SetUniformInt("u_chunkZ", chunk.coord.z);
            int chunkSize = HEIGHT_MAP_SIZE / 8;
            int chunkWidth = chunkSize + 1;
            int chunkDepth = chunkSize + 1;
            int groupSizeX = (chunkWidth + 16 - 1) / 16;
            int groupSizeY = (chunkDepth + 16 - 1) / 16;
            OpenGL::DispatchCompute(groupSizeX, groupSizeY, 1);
        }

        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);
    }

    void DrawHeightMap() {
        ProfilerOpenGLZoneFunction();

        OpenGLFrameBuffer* gBuffer = OpenGL::ResourceManager::GetFrameBufferPtr("GBuffer");
        OpenGLFrameBuffer* roadFramebuffer = OpenGL::ResourceManager::GetFrameBufferPtr("Road");
        OpenGLShader* shader = OpenGL::ResourceManager::GetShaderPtr("HeightMapColor");

        if (!gBuffer) return;
        if (!roadFramebuffer) return;
        if (!shader) return;

        OpenGLMeshBuffer& glHeightMapMeshBuffer = OpenGL::ResourceManager::GetMeshBuffer("HeightMapGeometry");
        const DrawCommandsSet& drawInfoSet = Unloved::RenderDataManager::GetDrawInfoSet();

        gBuffer->Bind();
        gBuffer->DrawBuffers({ "BaseColorMetallic", "NormalXYRoughnessMisc", "Emissive", "VelocityXYOcclusionSubSurface" });

        OpenGL::BindShader("HeightMapColor");
        OpenGL::BindSSBO(SSBO_IDX_SAMPLERS, "Samplers");
        OpenGL::BindSSBO(SSBO_IDX_MATERIALS, "Materials");
        OpenGL::BindSSBO(SSBO_IDX_VIEWPORT_DATA, "ViewportData");
        OpenGL::BindSSBO(SSBO_IDX_SCENE_RENDER_ITEMS, "SceneRenderItems");
        OpenGL::BindSSBO(SSBO_IDX_DRAW_RENDER_ITEM_INDICES, "DrawRenderItemIndices");
        OpenGL::SetUniformFloat("u_textureScaling", 1);

        OpenGL::RasterizerStateManager::ForceRasterizerState("GeometryPass_Default");

        int32_t fallbackMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("Ground_MudVeg");
        if (fallbackMaterialIndex == -1) fallbackMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("CheckerBoard");
        if (fallbackMaterialIndex == -1) fallbackMaterialIndex = 0;
        int32_t grassMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("Grass");
        int32_t dirtRoadMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("DirtRoad");
        int32_t rockFaceMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("RockFace");
        int32_t sandMaterialIndex = Hell::ResourceManager::GetMaterialIndexByName("Sand");
        OpenGL::SetUniformInt("u_terrainMaterial0", grassMaterialIndex == -1 ? fallbackMaterialIndex : grassMaterialIndex);
        OpenGL::SetUniformInt("u_terrainMaterial1", dirtRoadMaterialIndex == -1 ? fallbackMaterialIndex : dirtRoadMaterialIndex);
        OpenGL::SetUniformInt("u_terrainMaterial2", rockFaceMaterialIndex == -1 ? fallbackMaterialIndex : rockFaceMaterialIndex);
        OpenGL::SetUniformInt("u_terrainMaterial3", sandMaterialIndex == -1 ? fallbackMaterialIndex : sandMaterialIndex);

        if (RenderDataManager::IsHeightMapEditing()) {
            OpenGL::SetUniformFloat("u_textureScaling", 0.1f);
        }

        glBindTextureUnit(6, roadFramebuffer->GetColorAttachmentHandleByName("RoadMask"));
        glBindTextureUnit(7, OpenGL::ResourceManager::GetFrameBuffer("World").GetColorAttachmentHandleByName("TerrainControl"));

        glBindVertexArray(glHeightMapMeshBuffer.GetVAO());

        for (int i = 0; i < 4; i++) {
            Unloved::Viewport* viewport = Unloved::ViewportManager::GetViewportByIndex(i);
            if (!viewport->IsVisible()) continue;

            OpenGL::Renderer::SetViewport(gBuffer, viewport);
            OpenGL::SetUniformInt("u_viewportIndex", i);
            MultiDrawIndirect(drawInfoSet.heightMap[i]);
        }
        glBindVertexArray(0);
    }

}
