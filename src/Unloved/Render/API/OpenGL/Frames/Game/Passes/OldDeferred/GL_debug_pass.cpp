#include "Unloved/Render/API/OpenGL/GL_renderer.h"
#include "Unloved/Render/RenderDataManager.h"
#include "Unloved/Render/Renderer.h"
#include "Hell/Physics/Physics.h"
#include "Hell/Render/API/OpenGL/GL_rasterizer_state_manager.h"

#include "Unloved/Debug/DebugDraw.h"
#include "Unloved/Render/RendererTypes.h"
#include "Unloved/Viewport/ViewportManager.h"

namespace OpenGL::Renderer {

    static void DrawDebugVertices(GLenum mode, size_t vertexCount) {
        if (vertexCount > INT32_MAX) return;
        glDrawArrays(mode, 0, static_cast<GLsizei>(vertexCount));
    }

    void DebugPass() {
        DebugDraw::UploadVertexData(); // Calling here as the last possible moment to capture all debug geometry submitted within previous render passes

        OpenGLGenericMesh& genericMeshLines2D = OpenGL::ResourceManager::GetGenericMesh("DebugLines2D");
        OpenGLGenericMesh& genericMeshLines3D = OpenGL::ResourceManager::GetGenericMesh("DebugLines3D");
        OpenGLGenericMesh& genericMeshPoints2D = OpenGL::ResourceManager::GetGenericMesh("DebugPoints2D");
        OpenGLGenericMesh& genericMeshPoints3D = OpenGL::ResourceManager::GetGenericMesh("DebugPoints3D");
        OpenGLGenericMesh& genericMeshExamineLines2D = OpenGL::ResourceManager::GetGenericMesh("DebugMeshItemExamineLines");

        const bool draw3D = (genericMeshLines3D.GetVertexCount() > 0 ||
                             genericMeshPoints3D.GetVertexCount() > 0 ||
                             genericMeshExamineLines2D.GetVertexCount() > 0) &&
                            OpenGL::ResourceManager::GetShaderPtr("DebugVertex3D");
        const bool draw2D = (genericMeshLines2D.GetVertexCount() > 0 || genericMeshPoints2D.GetVertexCount() > 0) &&
                            OpenGL::ResourceManager::GetShaderPtr("DebugVertex2D");
        if (!draw3D && !draw2D) return;

        OpenGLFrameBuffer* gBuffer = OpenGL::ResourceManager::GetFrameBufferPtr("GBuffer");
        if (!gBuffer) return;

        OpenGLRasterizerState state;
        state.depthTestEnabled = draw3D;
        state.depthFunc = GL_GEQUAL;
        state.depthMask = false;
        state.cullfaceEnable = false;
        state.pointSize = 8.0f;
        // Earlier passes can change rasterizer state directly.
        RasterizerStateManager::ForceRasterizerState(state);
        gBuffer->Bind();
        gBuffer->DrawBuffer("Lighting");

        if (draw3D) {
            const std::vector<ViewportData>& viewportData = Unloved::RenderDataManager::GetViewportData();
            OpenGL::BindShader("DebugVertex3D");

            for (int i = 0; i < 4; i++) {
                Unloved::Viewport* viewport = Unloved::ViewportManager::GetViewportByIndex(i);
                if (!viewport->IsVisible()) continue;

                OpenGL::Renderer::SetViewport(gBuffer, viewport);
                OpenGL::SetUniformInt("u_viewportIndex", i);
                OpenGL::SetUniformIVec2("u_viewportSize", glm::ivec2(viewportData[i].width, viewportData[i].height));
                OpenGL::SetUniformMat4("u_projectionView", viewportData[i].projectionViewReverseZ);

                if (genericMeshLines3D.GetVertexCount() > 0) {
                    glBindVertexArray(genericMeshLines3D.GetVAO());
                    DrawDebugVertices(GL_LINES, genericMeshLines3D.GetVertexCount());
                }

                if (genericMeshPoints3D.GetVertexCount() > 0) {
                    glBindVertexArray(genericMeshPoints3D.GetVAO());
                    DrawDebugVertices(GL_POINTS, genericMeshPoints3D.GetVertexCount());
                }

                // Item inspection geometry uses the first player's viewport.
                if (i == 0 && genericMeshExamineLines2D.GetVertexCount() > 0) {
                    Transform cameraTransform;
                    cameraTransform.position = glm::vec3(0, 0, 1.5f);
                    glm::mat4 viewMatrix = glm::inverse(cameraTransform.to_mat4());
                    OpenGL::SetUniformInt("u_viewportIndex", i);
                    OpenGL::SetUniformMat4("u_projectionView", viewportData[i].projectionReverseZ * viewMatrix);
                    glBindVertexArray(genericMeshExamineLines2D.GetVAO());
                    DrawDebugVertices(GL_LINES, genericMeshExamineLines2D.GetVertexCount());
                }
            }
        }

        if (draw2D) {
            state.depthTestEnabled = false;
            RasterizerStateManager::SetRasterizerState(state);

            gBuffer->SetViewport();
            OpenGL::BindShader("DebugVertex2D");
            OpenGL::SetUniformInt("u_viewportWidth", gBuffer->GetWidth());
            OpenGL::SetUniformInt("u_viewportHeight", gBuffer->GetHeight());

            if (genericMeshLines2D.GetVertexCount() > 0) {
                glBindVertexArray(genericMeshLines2D.GetVAO());
                DrawDebugVertices(GL_LINES, genericMeshLines2D.GetVertexCount());
            }

            if (genericMeshPoints2D.GetVertexCount() > 0) {
                glBindVertexArray(genericMeshPoints2D.GetVAO());
                DrawDebugVertices(GL_POINTS, genericMeshPoints2D.GetVertexCount());
            }
        }

#if defined(_DEBUG)
        RasterizerStateManager::VerifyStateCache();
#endif
    }

    void DebugViewPass() {
        RendererSettings& rendererSettings = Unloved::Renderer::GetCurrentRendererSettings();
        const bool spotLightTileView = rendererSettings.rendererOverrideState == RendererOverrideState::TILE_HEATMAP_SPOT_LIGHTS;
        if (!Unloved::Renderer::OverrideStateUsesDebugViewPass() &&
            !Unloved::Renderer::OverrideStateUsesDebugTileViewPass() &&
            !spotLightTileView) {
            return;
        }

        OpenGLFrameBuffer* gBuffer = OpenGL::ResourceManager::GetFrameBufferPtr("GBuffer");
        OpenGLFrameBuffer* indirectDiffuseFbo = OpenGL::ResourceManager::GetFrameBufferPtr("IndirectDiffuse");
        OpenGLFrameBuffer* miscFullSizeFBO = OpenGL::ResourceManager::GetFrameBufferPtr("MiscFullSize");
        OpenGLFrameBuffer* occlusionHiZFbo = OpenGL::ResourceManager::GetFrameBufferPtr("OcclusionHiZ");

        if (!gBuffer) return;
        if (!indirectDiffuseFbo) return;
        if (!miscFullSizeFBO) return;
        if (!occlusionHiZFbo) return;

        // Tile based deferred heat map
        if (rendererSettings.rendererOverrideState == RendererOverrideState::TILE_HEATMAP_LIGHTS ||
            rendererSettings.rendererOverrideState == RendererOverrideState::TILE_HEATMAP_BLOOD_DECALS ||
            rendererSettings.rendererOverrideState == RendererOverrideState::TILE_HEATMAP_CHRISTMAS_LIGHTS ||
            rendererSettings.rendererOverrideState == RendererOverrideState::TILE_HEATMAP_SPOT_LIGHTS) {

            OpenGLShader* shader = OpenGL::ResourceManager::GetShaderPtr("DebugTileView");
            if (!shader) return;

            OpenGL::BindShader("DebugTileView");
            OpenGL::BindSSBO(SSBO_IDX_RENDERER_DATA, "RendererData");
            OpenGL::BindSSBO(SSBO_IDX_LIGHTS, "Lights");
            OpenGL::SetUniformFloat("u_viewportWidth", static_cast<float>(gBuffer->GetWidth()));
            OpenGL::SetUniformFloat("u_viewportHeight", static_cast<float>(gBuffer->GetHeight()));
            OpenGL::SetUniformInt("u_tileXCount", gBuffer->GetWidth() / TILE_SIZE);
            OpenGL::SetUniformInt("u_tileYCount", gBuffer->GetHeight() / TILE_SIZE);

            OpenGL::BindSSBO(SSBO_IDX_DEBUG_TILES_TILE_LIGHTS, "TileLights");
            OpenGL::BindSSBO(SSBO_IDX_DEBUG_TILES_TILE_BLOOD_DECALS, "TileBloodDecals");
            OpenGL::BindSSBO(SSBO_IDX_DEBUG_TILES_TILE_CHRISTMAS_LIGHTS, "TileChristmasLights");
            OpenGL::BindSSBO(SSBO_IDX_DEBUG_TILES_TILE_SPOT_LIGHTS, "TileSpotLights");

			uint32_t attachmentHandle = 0;

			switch (Unloved::Renderer::GetRendererMode()) {
			    case RendererMode::OLD_DEFERRED: attachmentHandle = OpenGL::ResourceManager::GetFrameBuffer("GBuffer").GetColorAttachmentHandleByName("Lighting"); break;
			    case RendererMode::RE_STYLE:     attachmentHandle = OpenGL::ResourceManager::GetFrameBuffer("GBuffer").GetColorAttachmentHandleByName("Lighting");    break;
			}

            OpenGL::BindImageTexture(0, attachmentHandle, GL_READ_WRITE, GL_RGBA16F);

            OpenGL::DispatchCompute(GetTileCountX(), GetTileCountY(), 1);
            return;
        }

        // Other modes
        {

            if (Unloved::Renderer::GetRendererMode() == RendererMode::RE_STYLE) {

				OpenGL::BindShader("DebugViewRE");
                OpenGL::BindSSBO(SSBO_IDX_RENDERER_DATA, "RendererData");
                OpenGL::BindSSBO(SSBO_IDX_VIEWPORT_DATA, "ViewportData");

				OpenGL::BindImageTexture(0, gBuffer->GetColorAttachmentHandleByName("Lighting"), GL_READ_WRITE, GL_RGBA16F);
                OpenGL::BindTextureUnit(1, gBuffer->GetColorAttachmentHandleByName("BaseColorMetallic"));
                OpenGL::BindTextureUnit(2, gBuffer->GetColorAttachmentHandleByName("NormalXYRoughnessMisc"));
                OpenGL::BindTextureUnit(3, gBuffer->GetColorAttachmentHandleByName("VelocityXYOcclusionSubSurface"));
                OpenGL::BindTextureUnit(8, indirectDiffuseFbo->GetColorAttachmentHandleByName("Color"));
                OpenGL::BindTextureUnit(9, gBuffer->GetColorAttachmentHandleByName("Visibility"));
                // 10 is ocean flags
                OpenGL::BindTextureUnit(11, gBuffer->GetDepthAttachmentHandle());
                OpenGL::BindTextureUnit(12, gBuffer->GetColorAttachmentHandleByName("Emissive"));
                OpenGL::BindTextureUnit(13, occlusionHiZFbo->GetColorAttachmentHandleByName("MinDepth"));

                OpenGL::DispatchCompute(gBuffer->GetWidth() / TILE_SIZE, gBuffer->GetHeight() / TILE_SIZE, 1);
			}
			else {
                OpenGLShader* shader = OpenGL::ResourceManager::GetShaderPtr("DebugView");
				if (!shader) return;

				OpenGL::BindShader("DebugView");
                OpenGL::BindSSBO(SSBO_IDX_RENDERER_DATA, "RendererData");
                OpenGL::BindSSBO(SSBO_IDX_VIEWPORT_DATA, "ViewportData");

                OpenGL::BindImageTexture(0, gBuffer->GetColorAttachmentHandleByName("Lighting"), GL_READ_WRITE, GL_RGBA16F);
                OpenGL::BindTextureUnit(1, gBuffer->GetColorAttachmentHandleByName("BaseColorMetallic"));
                OpenGL::BindTextureUnit(2, gBuffer->GetColorAttachmentHandleByName("NormalXYRoughnessMisc"));
                OpenGL::BindTextureUnit(3, gBuffer->GetColorAttachmentHandleByName("VelocityXYOcclusionSubSurface"));
                // 7 may be free???
                OpenGL::BindTextureUnit(8, indirectDiffuseFbo->GetColorAttachmentHandleByName("Color"));
                // 9 is visibility
                // 10 is ocean flags
                OpenGL::BindTextureUnit(11, gBuffer->GetDepthAttachmentHandle());
                OpenGL::BindTextureUnit(12, gBuffer->GetColorAttachmentHandleByName("Emissive"));
                OpenGL::BindTextureUnit(13, occlusionHiZFbo->GetColorAttachmentHandleByName("MinDepth"));

				OpenGL::DispatchCompute(gBuffer->GetWidth() / TILE_SIZE, gBuffer->GetHeight() / TILE_SIZE, 1);
            }

        }
    }
}
