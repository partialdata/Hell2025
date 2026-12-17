#include "GL_renderer.h"
#include "Hell/Backend/BackEnd.h"

#include "Hell/ResourceManagement/ResourceManager.h"

namespace OpenGL::Renderer {

    void BlitFrameBufferDepth(OpenGLFrameBuffer* srcFrameBuffer, OpenGLFrameBuffer* dstFrameBuffer, const Unloved::Viewport* viewport) {
        glm::vec2 position = viewport->GetPosition();
        glm::vec2 size = viewport->GetSize();
        const BlitRect srcRect{
            static_cast<GLint>(position.x * srcFrameBuffer->GetWidth()),
            static_cast<GLint>(position.y * srcFrameBuffer->GetHeight()),
            static_cast<GLint>((position.x + size.x) * srcFrameBuffer->GetWidth()),
            static_cast<GLint>((position.y + size.y) * srcFrameBuffer->GetHeight())
        };
        const BlitRect dstRect{
            static_cast<GLint>(position.x * dstFrameBuffer->GetWidth()),
            static_cast<GLint>(position.y * dstFrameBuffer->GetHeight()),
            static_cast<GLint>((position.x + size.x) * dstFrameBuffer->GetWidth()),
            static_cast<GLint>((position.y + size.y) * dstFrameBuffer->GetHeight())
        };
        OpenGL::BlitFrameBufferDepth(srcFrameBuffer, dstFrameBuffer, srcRect, dstRect);
    }

    GLint CreateQuadVAO() {
        GLuint vao = 0;
        GLuint vbo = 0;
        float vertices[] = {
            -1.0f, -1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f,
             1.0f, -1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f,
            -1.0f,  1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
             1.0f,  1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f
        };
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(2 * sizeof(float)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(4 * sizeof(float)));
        glBindVertexArray(0);
        return vao;
    }

    BlitRect BlitRectFromFrameBufferViewport(OpenGLFrameBuffer* framebuffer, Unloved::Viewport* viewport) {
        return BlitRectFromFrameBufferViewport(framebuffer, viewport->GetPosition(), viewport->GetSize());
    }

    BlitRect BlitRectFromFrameBufferViewport(const OpenGLFrameBuffer* framebuffer, const glm::vec2& pos, const glm::vec2& size) {
        GLuint fbWidth = framebuffer->GetWidth();
        GLuint fbHeight = framebuffer->GetHeight();
        GLint x = static_cast<GLint>(pos.x * fbWidth);
        GLint y = static_cast<GLint>(pos.y * fbHeight);
        GLsizei w = static_cast<GLsizei>(size.x * fbWidth);
        GLsizei h = static_cast<GLsizei>(size.y * fbHeight);
        BlitRect blitRect;
        blitRect.x0 = x;
        blitRect.x1 = x + w;
        blitRect.y0 = y;
        blitRect.y1 = y + h;
        return blitRect;
    }

    void SetViewport(OpenGLFrameBuffer* framebuffer, Unloved::Viewport* viewport) {
        GLuint fbWidth = framebuffer->GetWidth();
        GLuint fbHeight = framebuffer->GetHeight();
        glm::vec2 pos = viewport->GetPosition();
        glm::vec2 size = viewport->GetSize();
        GLint x = static_cast<GLint>(pos.x * fbWidth);
        GLint y = static_cast<GLint>(pos.y * fbHeight);
        GLsizei w = static_cast<GLsizei>(size.x * fbWidth);
        GLsizei h = static_cast<GLsizei>(size.y * fbHeight);
        glViewport(x, y, w, h);
    }

    void ClearFrameBufferByViewport(OpenGLFrameBuffer* framebuffer, const char* attachmentName, Unloved::Viewport* viewport, GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
        const BlitRect rect = BlitRectFromFrameBufferViewport(framebuffer, viewport);
        framebuffer->ClearAttachmenSubRegion(attachmentName, rect.x0, rect.y0, rect.x1 - rect.x0, rect.y1 - rect.y0, r, g, b, a);
    }

    void ClearFrameBufferByViewportInt(OpenGLFrameBuffer* framebuffer, const char* attachmentName, Unloved::Viewport* viewport, GLint r, GLint g, GLint b, GLint a) {
        const BlitRect rect = BlitRectFromFrameBufferViewport(framebuffer, viewport);
        framebuffer->ClearAttachmenSubRegionInt(attachmentName, rect.x0, rect.y0, rect.x1 - rect.x0, rect.y1 - rect.y0, r, g, b, a);
    }

    void ClearFrameBufferByViewportUInt(OpenGLFrameBuffer* framebuffer, const char* attachmentName, Unloved::Viewport* viewport, GLuint r, GLuint g, GLuint b, GLuint a) {
        const BlitRect rect = BlitRectFromFrameBufferViewport(framebuffer, viewport);
        framebuffer->ClearAttachmenSubRegionUInt(attachmentName, rect.x0, rect.y0, rect.x1 - rect.x0, rect.y1 - rect.y0, r, g, b, a);
    }

}
