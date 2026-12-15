#include "Unloved/Render/API/OpenGL/GL_renderer.h"
#include "Hell/Render/API/OpenGL/GL_back_end.h"
#include "Hell/Backend/BackEnd.h"
#include "Unloved/Session/Session.h"
#include "Unloved/Viewport/ViewportManager.h"
#include "Unloved/EditorSession/EditorSession.h"
#include "Unloved/Render/RenderDataManager.h"
#include "World/LegacyWorld.h"

#include "Hell/ResourceManagement/ResourceManager.h"

namespace OpenGL::Renderer {

    void InventoryGaussianPass() {
        ProfilerOpenGLZoneFunction();

        if (Unloved::EditorSession::IsActive()) return;

        OpenGLFrameBuffer& gBuffer = OpenGL::ResourceManager::GetFrameBuffer("GBuffer");

        for (int i = 0; i < Unloved::Session::GetLocalPlayerCount(); i++) {
            Unloved::Viewport* viewport = Unloved::ViewportManager::GetViewportByIndex(i);
            Unloved::Player* player = Unloved::Session::GetLocalPlayerByViewportIndex(i);

            if (!viewport->IsVisible()) continue;
            if (!player->InventoryIsOpen()) continue;

            BlitRect blitRect = BlitRectFromFrameBufferViewport(&gBuffer, viewport);

            GaussianBlur(gBuffer, gBuffer, "Lighting", "Lighting", blitRect, blitRect, 5, 1);
        }
    }

    void ExamineItemPass() {
        ProfilerOpenGLZoneFunction();
        OpenGLFrameBuffer* gBuffer = nullptr;

        for (int i = 0; i < Unloved::Session::GetLocalPlayerCount(); i++) {
            Unloved::Viewport* viewport = Unloved::ViewportManager::GetViewportByIndex(i);
            Unloved::Player* player = Unloved::Session::GetLocalPlayerByViewportIndex(i);
            if (!viewport || !viewport->IsVisible() || !player) continue;
            if (player->GetInventoryState() != InventoryState::EXAMINE_ITEM) continue;

            const std::vector<RenderItem>& renderItems = player->GetInventoryExamineRenderItems();
            if (renderItems.empty()) continue;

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
                OpenGL::SetUniformInt("u_viewportIndex", 0);
                glBindVertexArray(OpenGL::ResourceManager::GetMeshBuffer("AssetGeometry").GetVAO());
            }

            OpenGL::Renderer::SetViewport(gBuffer, viewport);
            auto& meshBuffer = Hell::ResourceManager::GetMeshBuffer("AssetGeometry");
            for (const RenderItem& renderItem : renderItems) {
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


