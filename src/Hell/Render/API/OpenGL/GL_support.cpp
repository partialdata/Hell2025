#include "GL_support.h"

#include "Hell/Logging.h"

#include <glad/gl.h>
#include <GLFW/glfw3.h>

namespace OpenGL::Support {

    bool CheckSupport() {
        if (!GLAD_GL_ARB_bindless_texture) {
            Logging::Fatal() << "The OpenGL driver is missing GL_ARB_bindless_texture, required for texture sampling.\n";
            return false;
        }
        if (!glad_glGetTextureHandleARB || !glad_glMakeTextureHandleResidentARB ||
            !glad_glMakeTextureHandleNonResidentARB) {
            Logging::Fatal() << "The OpenGL driver advertised GL_ARB_bindless_texture, but its texture handle functions could not be loaded.\n";
            return false;
        }
        if (glfwExtensionSupported("GL_ARB_shader_viewport_layer_array") != GLFW_TRUE) {
            Logging::Fatal() << "The OpenGL driver is missing GL_ARB_shader_viewport_layer_array, required for point-light shadows.\n";
            return false;
        }

        GLint maxAttachments = 0;
        GLint maxDrawBuffers = 0;
        GLint64 maxShaderStorageBlockSize = 0;
        GLint maxComputeWorkGroupInvocations = 0;
        GLfloat maxAnisotropy = 0.0f;
        glGetIntegerv(GL_MAX_COLOR_ATTACHMENTS, &maxAttachments);
        glGetIntegerv(GL_MAX_DRAW_BUFFERS, &maxDrawBuffers);
        glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &maxShaderStorageBlockSize);
        glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS, &maxComputeWorkGroupInvocations);
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maxAnisotropy);

        Logging::Support() << "Max color attachments: " << maxAttachments << "\n";
        Logging::Support() << "Max draw buffers: " << maxDrawBuffers << "\n";
        Logging::Support() << "Max SSBO size: " << (maxShaderStorageBlockSize / 1024 / 1024) << " MB\n";
        Logging::Support() << "Max compute invocations: " << maxComputeWorkGroupInvocations << "\n";
        Logging::Support() << "Max anisotropy: " << maxAnisotropy << "x\n";
        Logging::Support() << "Bindless Textures supported\n";
        Logging::Support() << "All hardware requirements met\n";
        return true;
    }
}
