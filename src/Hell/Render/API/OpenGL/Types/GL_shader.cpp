#include "GL_shader.h"
#include <glad/gl.h>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <sstream>
#include <unordered_set>
#include <algorithm>
#include <utility>
#include "Hell/Logging.h"

struct ShaderParseContext {
    std::unordered_set<std::string> includedPaths;
    bool rootVersionSeen = false;
};

void InsertDefines(std::string& source, const std::vector<std::string>& defines);
static void ParseFile(const std::string& filepath, std::string& outputString, std::vector<std::string>& lineToFile, ShaderParseContext& context, const std::string& rootFilepath);
void StripUTF8BOMFromLine(std::string& line);
int GetErrorLineNumber(const std::string& error);
std::string GetErrorMessage(const std::string& line);
std::string GetLinkingErrors(uint32_t shader);
std::string GetShaderCompileErrors(uint32_t shader, const std::vector<std::string>& lineToFile);

namespace {
    struct ShaderStage {
        ShaderStage() = default;
        ShaderStage(const ShaderStage&) = delete;
        ShaderStage& operator=(const ShaderStage&) = delete;

        ShaderStage(ShaderStage&& other) noexcept
            : handle(std::exchange(other.handle, 0)),
              filename(std::move(other.filename)),
              errors(std::move(other.errors)) {}

        ~ShaderStage() {
            if (handle) glDeleteShader(handle);
        }

        void Compile(const std::string& path, const std::vector<std::string>& defines);

        uint32_t handle = 0;
        std::string filename;
        std::string errors;
    };
}

static std::string LTrimCopy(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r')) {
        i++;
    }
    return s.substr(i);
}

static bool StartsWith(const std::string& s, const char* prefix) {
    const size_t n = std::char_traits<char>::length(prefix);
    if (s.size() < n) return false;
    return s.compare(0, n, prefix) == 0;
}

static bool TryParseInclude(const std::string& line, std::string& outIncludeFile) {
    std::string trimmed = LTrimCopy(line);
    if (!StartsWith(trimmed, "#include")) {
        return false;
    }
    size_t firstQuote = trimmed.find('"');
    if (firstQuote == std::string::npos) return false;
    size_t secondQuote = trimmed.find('"', firstQuote + 1);
    if (secondQuote == std::string::npos) return false;
    outIncludeFile = trimmed.substr(firstQuote + 1, secondQuote - firstQuote - 1);
    return !outIncludeFile.empty();
}

OpenGLShader::OpenGLShader(std::vector<std::string> shaderPaths, std::string subDirectory, const std::vector<std::string>& defines)
    : m_defines(defines), m_shaderPaths(std::move(shaderPaths)), m_subDirectory(std::move(subDirectory)) {
    Hotload();
}

OpenGLShader::~OpenGLShader() {
    DeleteProgram();
}

OpenGLShader::OpenGLShader(OpenGLShader&& other) noexcept
    : m_defines(std::move(other.m_defines)),
      m_shaderPaths(std::move(other.m_shaderPaths)),
      m_uniformLocations(std::move(other.m_uniformLocations)),
      m_handle(std::exchange(other.m_handle, 0)),
      m_subDirectory(std::move(other.m_subDirectory)) {}

OpenGLShader& OpenGLShader::operator=(OpenGLShader&& other) noexcept {
    if (this != &other) {
        DeleteProgram();
        m_defines = std::move(other.m_defines);
        m_shaderPaths = std::move(other.m_shaderPaths);
        m_uniformLocations = std::move(other.m_uniformLocations);
        m_handle = std::exchange(other.m_handle, 0);
        m_subDirectory = std::move(other.m_subDirectory);
    }
    return *this;
}

void OpenGLShader::DeleteProgram() noexcept {
    if (m_handle) glDeleteProgram(std::exchange(m_handle, 0));
}

bool OpenGLShader::Hotload() {
    if (m_shaderPaths.empty()) return false;

    std::vector<ShaderStage> stages;
    stages.reserve(m_shaderPaths.size());
    for (const std::string& path : m_shaderPaths) {
        const std::string fullPath = m_subDirectory.empty() ? path : m_subDirectory + "/" + path;
        stages.emplace_back().Compile(fullPath, m_defines);
    }

    if (std::any_of(stages.begin(), stages.end(), [](const ShaderStage& stage) { return !stage.errors.empty(); })) {
        std::cout << "\n-------------------------------------------------------------------------\n\n";
        for (const ShaderStage& stage : stages) {
            if (!stage.errors.empty()) {
                std::cout << " COMPILATION ERROR: " << stage.filename << "\n\n";
                std::cout << stage.errors << "\n";
            }
        }
        std::cout << "-------------------------------------------------------------------------\n";
        return false;
    }
    OpenGLShader replacement;
    replacement.m_handle = glCreateProgram();
    if (!replacement.m_handle) {
        Logging::Error() << "Could not create OpenGL shader program\n";
        return false;
    }
    for (const ShaderStage& stage : stages) {
        glAttachShader(replacement.m_handle, stage.handle);
    }
    glLinkProgram(replacement.m_handle);
    const std::string linkingErrors = GetLinkingErrors(replacement.m_handle);

    if (!linkingErrors.empty()) {
        std::cout << "\n-------------------------------------------------------------------------\n\n";
        std::cout << " LINKING ERROR: ";
        for (size_t i = 0; i < stages.size(); i++) {
            std::cout << stages[i].filename;
            if (i != stages.size() - 1) {
                std::cout << "/";
            }
        }
        std::cout << linkingErrors << "\n";
        std::cout << "-------------------------------------------------------------------------\n";
        return false;
    }

    for (const ShaderStage& stage : stages) {
        glDetachShader(replacement.m_handle, stage.handle);
    }
    std::swap(m_handle, replacement.m_handle);
    m_uniformLocations.clear();
    return true;
}

int32_t OpenGLShader::GetUniformLocation(const std::string& name) {
    if (m_uniformLocations.find(name) == m_uniformLocations.end()) {
        m_uniformLocations[name] = glGetUniformLocation(m_handle, name.c_str());
    }
    return m_uniformLocations[name];
}

uint32_t OpenGLShader::GetHandle() {
    return m_handle;
}

size_t OpenGLShader::GetCPUAllocatedByteCount() const {
    size_t byteCount = m_subDirectory.capacity();

    byteCount += m_defines.capacity() * sizeof(std::string);
    for (const std::string& define : m_defines) {
        byteCount += define.capacity();
    }

    byteCount += m_shaderPaths.capacity() * sizeof(std::string);
    for (const std::string& shaderPath : m_shaderPaths) {
        byteCount += shaderPath.capacity();
    }

    byteCount += m_uniformLocations.size() * (sizeof(std::string) + sizeof(int32_t));
    for (const auto& uniformLocation : m_uniformLocations) {
        byteCount += uniformLocation.first.capacity();
    }

    return byteCount;
}

void ShaderStage::Compile(const std::string& path, const std::vector<std::string>& defines) {
    filename = path;
    // Parse the source code
    ShaderParseContext context;
    std::vector<std::string> lineMap;
    std::string shaderSource;

    const std::string sourcePath = "res/shaders/OpenGL/" + filename;
    ParseFile(sourcePath, shaderSource, lineMap, context, sourcePath);
    InsertDefines(shaderSource, defines);

    // Get type based on extension
    std::string extension = std::filesystem::path(filename).extension().string();
    static const std::unordered_map<std::string, uint32_t> shaderTypeMap = {
        {".vert", GL_VERTEX_SHADER},
        {".frag", GL_FRAGMENT_SHADER},
        {".geom", GL_GEOMETRY_SHADER},
        {".tesc", GL_TESS_CONTROL_SHADER},
        {".tese", GL_TESS_EVALUATION_SHADER},
        {".comp", GL_COMPUTE_SHADER},
        {".task", GL_TASK_SHADER_EXT},
        {".mesh", GL_MESH_SHADER_EXT}
    };
    const auto type = shaderTypeMap.find(extension);
    if (type == shaderTypeMap.end()) {
        errors = "Unsupported shader stage: " + extension;
        return;
    }

    handle = glCreateShader(type->second);
    if (!handle) {
        errors = "Could not create OpenGL shader stage";
        return;
    }
    const char* shaderCode = shaderSource.c_str();
    glShaderSource(handle, 1, &shaderCode, nullptr);
    glCompileShader(handle);
    errors = GetShaderCompileErrors(handle, lineMap);
}

static void ParseFile(const std::string& filepath, std::string& outputString, std::vector<std::string>& lineToFile, ShaderParseContext& context, const std::string& rootFilepath) {
    std::string baseDir = std::filesystem::path(filepath).parent_path().string();
    std::string filename = std::filesystem::path(filepath).filename().string();
    std::ifstream file(filepath);
    std::string line;
    bool firstLineOfThisFile = true;
    int fileLineNumber = 1;

    if (!file.is_open()) {
        std::cout << "\n-------------------------------------------------------------------------\n\n";
        std::cout << " SHADER PARSE ERROR: failed to open file: " << filepath << "\n";
        std::cout << "-------------------------------------------------------------------------\n";
        return;
    }

    while (std::getline(file, line)) {
        // Strip BOM chars
        if (firstLineOfThisFile) {
            StripUTF8BOMFromLine(line);
            firstLineOfThisFile = false;
        }

        // Handle includes
        std::string includeFile;
        if (TryParseInclude(line, includeFile)) {
            std::string includePath = std::filesystem::weakly_canonical(baseDir + "/" + includeFile).string();

            // Check if the included file is already in includedPaths
            if (context.includedPaths.insert(includePath).second) {
                ParseFile(includePath, outputString, lineToFile, context, rootFilepath);
            }

            fileLineNumber++;
            continue;
        }

        // Protect the output from accidental #version in includes.
        std::string trimmed = LTrimCopy(line);
        if (StartsWith(trimmed, "#version")) {
            if (filepath != rootFilepath) {
                std::cout << "\n-------------------------------------------------------------------------\n\n";
                std::cout << " SHADER PARSE WARNING: #version found in an included file, skipping it: " << filepath << " (line " << fileLineNumber << ")\n";
                std::cout << "-------------------------------------------------------------------------\n";
                fileLineNumber++;
                continue;
            }
            context.rootVersionSeen = true;
        }

        outputString += line + "\n";
        lineToFile.emplace_back(filename + " (line " + std::to_string(fileLineNumber) + ")");

        fileLineNumber++;
    }
}

std::string GetShaderCompileErrors(uint32_t shader, const std::vector<std::string>& lineToFile) {
    int success = GL_FALSE;
    char infoLog[1024] = {};
    std::string result = "";
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        glGetShaderInfoLog(shader, 1024, nullptr, infoLog);
        // Parse error log to extract line numbers
        std::stringstream logStream(infoLog);
        std::string line;
        while (std::getline(logStream, line)) {
            if ((line.substr(0, 7) == "ERROR: ")) {
                int lineNumber = GetErrorLineNumber(line);
                if (lineNumber >= 0 && lineNumber < (int)lineToFile.size()) {
                    result += "  " + lineToFile[lineNumber] + ": " + GetErrorMessage(line) + "\n";
                }
            }
        }
        if (result.empty()) {
            result = infoLog[0] ? infoLog : "OpenGL reported a shader compile failure without an info log.";
        }
    }
    return result;
}

std::string GetLinkingErrors(uint32_t programId) {
    GLint linkStatus;
    glGetProgramiv(programId, GL_LINK_STATUS, &linkStatus);

    if (linkStatus == GL_FALSE) {
        GLint logLength;
        glGetProgramiv(programId, GL_INFO_LOG_LENGTH, &logLength);

        if (logLength > 0) {
            std::vector<char> infoLogBuffer(logLength + 1); // +1 for null terminator
            glGetProgramInfoLog(programId, logLength, NULL, &infoLogBuffer[0]);

            std::string fullLog(infoLogBuffer.data());
            std::stringstream logStream(fullLog);
            std::string line;
            std::string resultToShow = "\n";

            const std::string assemblyStartDelimiter = "-- internal assembly text --";
            bool assemblySectionEncountered = false;

            while (std::getline(logStream, line)) {
                if (assemblySectionEncountered) {
                    break;
                }

                resultToShow += "    " + line + "\n";

                // Now, check if THIS line was the delimiter
                if (line.find(assemblyStartDelimiter) != std::string::npos) {
                    resultToShow += "    (Following internal assembly text omitted for brevity)\n";
                    assemblySectionEncountered = true;
                    break;
                }
            }
            return resultToShow;
        }
        else {
            return "\n    An unknown linking error occurred (no info log available).\n";
        }
    }
    return "";
}

void InsertDefines(std::string& source, const std::vector<std::string>& defines) {
    if (defines.empty()) return;

    // Build defines string
    std::string definesBlock = "";
    for (const std::string& define : defines) {
        definesBlock += "#define " + define + "\n";
    }

    // Find the #version directive
    size_t versionPos = source.find("#version");

    if (versionPos != std::string::npos) {

        // Find the end of the version line
        size_t newlinePos = source.find('\n', versionPos);

        // Insert the defines
        if (newlinePos != std::string::npos) {
            source.insert(newlinePos + 1, definesBlock);
        }
    }
}

int GetErrorLineNumber(const std::string& error) {
    size_t firstColon = error.find(':');
    if (firstColon != std::string::npos) {
        size_t secondColon = error.find(':', firstColon + 1);
        if (secondColon != std::string::npos) {
            size_t thirdColon = error.find(':', secondColon + 1);
            if (thirdColon != std::string::npos) {
                std::string lineNumberStr = error.substr(secondColon + 1, thirdColon - secondColon - 1);
                return std::stoi(lineNumberStr);
            }
        }
    }
    return -1;
}

std::string GetErrorMessage(const std::string& line) {
    size_t firstColon = line.find(':');
    if (firstColon != std::string::npos) {
        size_t secondColon = line.find(':', firstColon + 1);
        if (secondColon != std::string::npos) {
            size_t thirdColon = line.find(':', secondColon + 1);
            if (thirdColon != std::string::npos) {
                size_t messageStart = thirdColon + 2; // Skip the colon and space
                if (messageStart < line.length()) {
                    return line.substr(messageStart);
                }
            }
        }
    }
    return ""; // Return empty string if parsing fails
}

void StripUTF8BOMFromLine(std::string& line) {
    if (line.size() >= 3) {
        const unsigned char b0 = (unsigned char)line[0];
        const unsigned char b1 = (unsigned char)line[1];
        const unsigned char b2 = (unsigned char)line[2];
        if (b0 == 0xEF && b1 == 0xBB && b2 == 0xBF) {
            line.erase(0, 3);
        }
    }
}
