#include "Unloved/Render/API/OpenGL/GL_renderer.h"
#include "Hell/Math/Transform.h"
#include "Unloved/Render/RenderDataManager.h"
#include "Unloved/Render/RenderView.h"

#include "Hell/ResourceManagement/ResourceManager.h"

namespace OpenGL::Renderer {

    void InventoryGaussianPass() {
        ProfilerOpenGLZoneFunction();

        OpenGLFrameBuffer* gBuffer = nullptr;
        for (uint32_t i = 0; i < MAX_VIEWPORT_COUNT; i++) {
            const auto* view = Unloved::RenderDataManager::GetSubmittedView(i);
            if (!view || !view->blurInventoryBackground) continue;
            if (!gBuffer) {
                gBuffer = OpenGL::ResourceManager::GetFrameBufferPtr("GBuffer");
                if (!gBuffer) return;
            }
            const BlitRect rect = BlitRectFromFrameBufferViewport(gBuffer, view->position, view->size);
            GaussianBlur(*gBuffer, *gBuffer, "Lighting", "Lighting", rect, rect, 5, 1);
        }
    }

    void ExamineItemPass() {
        ProfilerOpenGLZoneFunction();
        OpenGLFrameBuffer* gBuffer = nullptr;

        for (uint32_t i = 0; i < MAX_VIEWPORT_COUNT; i++) {
            const auto* view = Unloved::RenderDataManager::GetSubmittedView(i);
            if (!view || view->inventoryExamineItems.empty()) continue;

            // Set up the shared framebuffer once, when the first viewport has an item to draw.
            if (!gBuffer) {
                gBuffer = OpenGL::ResourceManager::GetFrameBufferPtr("GBuffer");
                if (!gBuffer || !OpenGL::ResourceManager::GetShaderPtr("ExamineItem")) return;

                gBuffer->Bind();
                gBuffer->DrawBuffers({ "Lighting" });
                OpenGL::RasterizerStateManager::ForceRasterizerState("GeometryPass_Default");
                gBuffer->ClearDepthAttachment(0.0f);

                const glm::vec3 cameraPosition(0, 0, 1.5f);
                Transform cameraTransform;
                cameraTransform.position = cameraPosition;
                const glm::mat4 viewMatrix = glm::inverse(cameraTransform.to_mat4());

                OpenGL::BindShader("ExamineItem");
                OpenGL::BindSSBO(SSBO_IDX_VIEWPORT_DATA, "ViewportData");
                OpenGL::SetUniformMat4("u_viewMatrix", viewMatrix);
                OpenGL::SetUniformVec3("u_viewPos", cameraPosition);
                OpenGL::SetUniformBool("u_flipNormalMapY", ShouldFlipNormalMapY());
                glBindVertexArray(OpenGL::ResourceManager::GetMeshBuffer("AssetGeometry").GetVAO());
            }

            const BlitRect rect = BlitRectFromFrameBufferViewport(gBuffer, view->position, view->size);
            glViewport(rect.x0, rect.y0, rect.x1 - rect.x0, rect.y1 - rect.y0);
            OpenGL::SetUniformInt("u_viewportIndex", static_cast<int>(i));
            auto& meshBuffer = Hell::ResourceManager::GetMeshBuffer("AssetGeometry");
            for (const RenderItem& renderItem : view->inventoryExamineItems) {
                Mesh* mesh = meshBuffer.GetMeshById(renderItem.meshId);
                OpenGL::SetUniformMat4("u_model", renderItem.modelMatrix);
                OpenGL::SetUniformMat4("u_inverseModel", renderItem.inverseModelMatrix);
                Material* material = Hell::ResourceManager::GetMaterialByIndex(renderItem.materialIndex);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, Hell::ResourceManager::GetTextureByBindlessIndex(material->m_basecolor)->GetGLTexture().GetHandle());
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, Hell::ResourceManager::GetTextureByBindlessIndex(material->m_normal)->GetGLTexture().GetHandle());
                glActiveTexture(GL_TEXTURE2);
                glBindTexture(GL_TEXTURE_2D, Hell::ResourceManager::GetTextureByBindlessIndex(material->m_rma)->GetGLTexture().GetHandle());

                glDrawElementsBaseVertex(GL_TRIANGLES, mesh->indexCount, GL_UNSIGNED_INT, (GLvoid*)(mesh->baseIndex * sizeof(GLuint)), mesh->baseVertex);
            }
        }
    }
}


