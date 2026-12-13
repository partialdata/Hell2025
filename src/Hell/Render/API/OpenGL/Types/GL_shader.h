#pragma once
#include <glm/glm.hpp>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <string>
#include <vector>

struct OpenGLShader {
    OpenGLShader() = default;
    OpenGLShader(std::vector<std::string> shaderPaths, std::string subDirectory, const std::vector<std::string>& defines);
    ~OpenGLShader();

    OpenGLShader(const OpenGLShader&) = delete;
    OpenGLShader& operator=(const OpenGLShader&) = delete;
    OpenGLShader(OpenGLShader&& other) noexcept;
    OpenGLShader& operator=(OpenGLShader&& other) noexcept;

    bool Hotload();

    uint32_t GetHandle();
    int32_t GetUniformLocation(const std::string& name);
    const std::vector<std::string>& GetPaths() const { return m_shaderPaths; }
    size_t GetCPUAllocatedByteCount() const;

private:
    void DeleteProgram() noexcept;

    std::vector<std::string> m_defines;
    std::vector<std::string> m_shaderPaths;
    std::unordered_map<std::string, int32_t> m_uniformLocations;
    uint32_t m_handle = 0;
    std::string m_subDirectory = "";
};
