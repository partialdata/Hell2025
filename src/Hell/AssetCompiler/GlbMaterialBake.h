#pragma once

#include "Hell/AssetCompiler/AssimpImporter.h"

namespace Hell::AssetCompiler {

    struct BakedGlbTexture {
        ImageData image;
        TextureWrapMode wrapS = TextureWrapMode::REPEAT;
        TextureWrapMode wrapT = TextureWrapMode::REPEAT;
    };

    struct BakedGlbMaterial {
        BakedGlbTexture baseColor;
        BakedGlbTexture normal;
        BakedGlbTexture rma;
        float normalScale = 0.0f;
    };

    // Convert GLB material bindings to the runtime's ALB, NRM and RMA inputs.
    bool BakeGlbMaterials(const GlbMaterialData& model, std::vector<BakedGlbMaterial>& materials);
}
