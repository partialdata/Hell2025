#include "Unloved/Render/API/OpenGL/GL_renderer.h"
#include "Unloved/Render/RenderDataManager.h"
#include "Unloved/Render/RenderView.h"
#include "Hell/ResourceManagement/ResourceManager.h"
#include "Hell/Time.h"

namespace OpenGL::Renderer {
    using namespace Unloved;


    void WinstonPass() {
        ProfilerOpenGLZoneFunction();

        const std::vector<ViewportData>& viewportData = Unloved::RenderDataManager::GetViewportData();
        const RendererData& rendererData = Unloved::RenderDataManager::GetRendererData();

        OpenGLShader* shader = OpenGL::ResourceManager::GetShaderPtr("Winston");
        OpenGLFrameBuffer* gBuffer = OpenGL::ResourceManager::GetFrameBufferPtr("GBuffer");
        if (!shader || !gBuffer) return;

        static float time = 0.0f;
        time += Hell::Time::DeltaTime();

        OpenGL::BindShader("Winston");
        OpenGL::SetUniformVec3("color", { 0, 0.9f, 1 });
        OpenGL::SetUniformFloat("alpha", 0.01f);
        OpenGL::SetUniformVec2("screensize", static_cast<float>(gBuffer->GetWidth()), static_cast<float>(gBuffer->GetHeight()));
        OpenGL::SetUniformFloat("near", rendererData.nearPlane);
        OpenGL::SetUniformFloat("far", rendererData.farPlane);
        OpenGL::SetUniformFloat("u_time", time);

        gBuffer->Bind();
        gBuffer->DrawBuffer("Lighting");

        OpenGLRasterizerState rasterizerState;
        rasterizerState.depthTestEnabled = true;
        rasterizerState.depthMask = false;
        rasterizerState.depthFunc = GL_EQUAL;
        rasterizerState.blendEnable = true;
        rasterizerState.blendFuncSrcfactor = GL_SRC_ALPHA;
        rasterizerState.blendFuncDstfactor = GL_ONE_MINUS_SRC_ALPHA;
        rasterizerState.cullfaceEnable = false;
        rasterizerState.colorMask = true;
        rasterizerState.stencilTestEnabled = false;
        OpenGL::RasterizerStateManager::ForceRasterizerState(rasterizerState);

        glBindTextureUnit(0, gBuffer->GetDepthAttachmentHandle());
        glBindVertexArray(OpenGL::ResourceManager::GetMeshBuffer("AssetGeometry").GetVAO());
        auto& meshBuffer = Hell::ResourceManager::GetMeshBuffer("AssetGeometry");

        for (uint32_t i = 0; i < MAX_VIEWPORT_COUNT; i++) {
            const auto* view = RenderDataManager::GetSubmittedView(i);
            if (!view || view->pickupHighlightItems.empty()) continue;

            const BlitRect rect = BlitRectFromFrameBufferViewport(gBuffer, view->position, view->size);
            glViewport(rect.x0, rect.y0, rect.x1 - rect.x0, rect.y1 - rect.y0);

            glm::mat4 projectionViewMatrix = viewportData[i].jitteredProjectionViewReverseZ;
            glm::mat4 viewMatrix = viewportData[i].view;

            OpenGL::SetUniformMat4("projectionView", projectionViewMatrix);
            OpenGL::SetUniformMat4("view", viewMatrix);
            OpenGL::SetUniformBool("useUniformColor", false);

            for (const RenderItem& renderItem : view->pickupHighlightItems) {
                Mesh* mesh = meshBuffer.GetMeshById(renderItem.meshId);
                if (!mesh) continue;
                OpenGL::SetUniformMat4("model", renderItem.modelMatrix);
                glDrawElementsBaseVertex(GL_TRIANGLES, mesh->indexCount, GL_UNSIGNED_INT, (void*)(sizeof(unsigned int) * mesh->baseIndex), mesh->baseVertex);
            }
        }

    }
}
