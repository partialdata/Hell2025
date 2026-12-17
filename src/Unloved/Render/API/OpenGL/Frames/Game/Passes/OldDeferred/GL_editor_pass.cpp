#include "Unloved/Render/API/OpenGL/GL_renderer.h"
#include "Hell/ResourceManagement/ResourceManager.h"
#include "Unloved/Render/RenderDataManager.h"
#include "Unloved/Render/RenderView.h"
#include "Unloved/Render/Renderer.h"
#include "Unloved/Render/RendererConstants.h"

namespace OpenGL::Renderer {
    using namespace Unloved;

    void HeightMapBrushPreviewPass() {
        const auto& preview = RenderDataManager::GetHeightMapBrushPreview();
        if (!preview) return;
        const auto* view = RenderDataManager::GetSubmittedView(preview->viewportIndex);
        if (!view) return;

        OpenGLFrameBuffer* gBuffer = OpenGL::ResourceManager::GetFrameBufferPtr("GBuffer");
        OpenGLFrameBuffer* worldFbo = OpenGL::ResourceManager::GetFrameBufferPtr("World");
        OpenGLShader* shader = OpenGL::ResourceManager::GetShaderPtr("HeightMapBrushPreview");
        if (!gBuffer || !worldFbo || !shader) return;

        gBuffer->Bind();
        gBuffer->DrawBuffer("Lighting");
        const BlitRect rect = BlitRectFromFrameBufferViewport(gBuffer, view->position, view->size);
        glViewport(rect.x0, rect.y0, rect.x1 - rect.x0, rect.y1 - rect.y0);

        OpenGL::BindShader("HeightMapBrushPreview");
        OpenGL::BindSSBO(SSBO_IDX_VIEWPORT_DATA, "ViewportData");
        OpenGL::BindTextureUnit(0, gBuffer->GetDepthAttachmentHandle());
        OpenGL::BindTextureUnit(1, worldFbo->GetColorAttachmentHandleByName("HeightMap"));
        OpenGL::SetUniformInt("u_viewportIndex", static_cast<int>(preview->viewportIndex));
        OpenGL::SetUniformVec3("u_brushPosition", preview->position);
        OpenGL::SetUniformFloat("u_brushRadius", preview->radius);
        OpenGL::SetUniformBool("u_validateTerrainHeight", Unloved::Renderer::GetRendererMode() == RendererMode::OLD_DEFERRED);

        OpenGLRasterizerState state;
        state.depthTestEnabled = false;
        state.depthMask = false;
        state.cullfaceEnable = false;
        state.blendEnable = true;
        state.blendFuncSrcfactor = GL_SRC_ALPHA;
        state.blendFuncDstfactor = GL_ONE_MINUS_SRC_ALPHA;
        state.stencilTestEnabled = Unloved::Renderer::GetRendererMode() == RendererMode::RE_STYLE;
        state.stencilFunc = GL_EQUAL;
        state.stencilRef = STENCIL_VERTEX_BUFFER_HEIGHT_MAP;
        state.stencilReadMask = STENCIL_VERTEX_BUFFER_MASK;
        state.stencilWriteMask = 0x00;
        OpenGL::RasterizerStateManager::SetRasterizerState(state);
        DrawFullscreenTriangle();

        state.blendEnable = false;
        state.stencilTestEnabled = false;
        OpenGL::RasterizerStateManager::SetRasterizerState(state);
    }

    void EditorPass() {
        if (!RenderDataManager::GetEditorRenderMode()) return;
        if (!OpenGL::ResourceManager::GetShaderPtr("SolidColor")) return;
        OpenGLFrameBuffer& gBuffer = OpenGL::ResourceManager::GetFrameBuffer("GBuffer");

        OpenGLRasterizerState state;
        state.depthMask = true;
        state.depthTestEnabled = true;
        state.blendEnable = true;
        state.depthFunc = GL_GREATER;
        OpenGL::RasterizerStateManager::ForceRasterizerState(state);

        gBuffer.Bind();
        gBuffer.DrawBuffers({ "Lighting" });
        gBuffer.SetViewport();
        gBuffer.ClearDepthAttachment(0.0f);

        auto& geometry = Hell::ResourceManager::GetMeshBuffer("GizmoGeometry");
        auto& glGeometry = OpenGL::ResourceManager::GetMeshBuffer("GizmoGeometry");
        for (uint32_t i = 0; i < MAX_VIEWPORT_COUNT; ++i) {
            const RenderView* view = RenderDataManager::GetSubmittedView(i);
            if (!view || view->gizmoItems.empty()) continue;

            const BlitRect rect = BlitRectFromFrameBufferViewport(&gBuffer, view->position, view->size);
            glViewport(rect.x0, rect.y0, rect.x1 - rect.x0, rect.y1 - rect.y0);
            OpenGL::BindShader("SolidColor");
            OpenGL::SetUniformMat4("projection", view->projectionReverseZ);
            OpenGL::SetUniformMat4("view", view->view);
            OpenGL::SetUniformBool("useUniformColor", true);
            glBindVertexArray(glGeometry.GetVAO());

            for (const GizmoDrawItem& item : view->gizmoItems) {
                const Mesh* mesh = geometry.GetMeshById(item.meshId);
                if (!mesh) continue;
                OpenGL::SetUniformMat4("model", item.modelMatrix);
                OpenGL::SetUniformVec4("uniformColor", item.color);
                const auto* indexOffset = reinterpret_cast<const void*>(sizeof(uint32_t) * mesh->baseIndex);
                glDrawElementsBaseVertex(GL_TRIANGLES, mesh->indexCount, GL_UNSIGNED_INT, indexOffset, mesh->baseVertex);
            }
        }

        // Cleanup
        glDisable(GL_BLEND);
    }
}
