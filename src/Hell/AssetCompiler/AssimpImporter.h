#pragma once

#include "Hell/AssetFormats/AssetData.h"
#include "Hell/Render/TextureTypes.h"

#include <string>
#include <unordered_set>

namespace Hell::AssetCompiler {

    struct GlbTexture {
        TextureMip pixels;
        bool srgb = false;
        TextureWrapMode wrapS = TextureWrapMode::REPEAT;
        TextureWrapMode wrapT = TextureWrapMode::REPEAT;
    };

    struct GlbMaterial {
        glm::vec4 baseColor{1.0f};
        float roughness = 1.0f;
        float metallic = 1.0f;
        float normalScale = 1.0f;
        float occlusionStrength = 1.0f;
        int baseColorTexture = -1;
        int normalTexture = -1;
        int metallicRoughnessTexture = -1;
        int occlusionTexture = -1;
    };

    struct GlbModel {
        ModelData model;
        std::vector<GlbMaterial> materials;
        std::vector<uint32_t> meshMaterials;
        std::vector<GlbTexture> textures;
    };

    ModelData ImportModel(const std::string& path);
    // Static, opaque glTF 2.0 binary models with embedded images and TEXCOORD_0.
    bool ImportGlb(const std::string& path, GlbModel& result);
    ModelData ImportVatCarrierModel(const std::string& path);
    SkinnedModelData ImportSkinnedModel(const std::string& path, const std::unordered_set<std::string>& requestedMorphTargets = {});
}
