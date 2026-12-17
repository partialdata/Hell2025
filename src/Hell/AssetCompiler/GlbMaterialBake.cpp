#include "GlbMaterialBake.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Hell::AssetCompiler {
    namespace {
        float ReadChannel(const TextureMip& pixels, uint32_t x, uint32_t y, size_t channel) {
            return std::to_integer<uint8_t>(pixels.data[(static_cast<size_t>(y) * pixels.width + x) * 4 + channel]) / 255.0f;
        }

        std::byte PackChannel(float value) {
            return static_cast<std::byte>(static_cast<uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)));
        }

        float SrgbToLinear(float value) {
            return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
        }

        float LinearToSrgb(float value) {
            return value <= 0.0031308f ? 12.92f * value : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
        }

        const GlbTexture* GetTexture(const GlbMaterialData& model, int index) {
            return index < 0 ? nullptr : &model.textures[index];
        }

        BakedGlbTexture MakeTexture(const GlbTexture* source, ImageFormat format) {
            BakedGlbTexture output;
            output.image.type = ImageDataType::UNCOMPRESSED;
            output.image.format = format;
            TextureMip& pixels = output.image.mips.emplace_back();
            pixels.width = 1;
            pixels.height = 1;
            if (source) {
                output.wrapS = source->wrapS;
                output.wrapT = source->wrapT;
                pixels.width = source->pixels.width;
                pixels.height = source->pixels.height;
            }
            return output;
        }

        BakedGlbTexture BakeBaseColor(const GlbTexture* baseColor, glm::vec4 factor) {
            BakedGlbTexture output = MakeTexture(baseColor, ImageFormat::RGBA8_SRGB);
            TextureMip& pixels = output.image.mips.front();
            pixels.data.resize(static_cast<size_t>(pixels.width) * pixels.height * 4, std::byte{255});
            for (uint32_t y = 0; y < pixels.height; ++y) {
                for (uint32_t x = 0; x < pixels.width; ++x) {
                    const size_t offset = (static_cast<size_t>(y) * pixels.width + x) * 4;
                    for (size_t channel = 0; channel < 3; ++channel) {
                        const float srgb = baseColor ? ReadChannel(baseColor->pixels, x, y, channel) : 1.0f;
                        pixels.data[offset + channel] = PackChannel(LinearToSrgb(SrgbToLinear(srgb) * factor[static_cast<int>(channel)]));
                    }
                }
            }
            return output;
        }

        uint32_t WrapTexel(int64_t index, uint32_t size, TextureWrapMode wrap) {
            if (wrap == TextureWrapMode::CLAMP_TO_EDGE) {
                return static_cast<uint32_t>(std::clamp<int64_t>(index, 0, size - 1));
            }
            const int64_t period = wrap == TextureWrapMode::MIRRORED_REPEAT ? 2ll * size : size;
            int64_t position = (index % period + period) % period;
            if (position >= size) position = period - position - 1;
            return static_cast<uint32_t>(position);
        }

        float SampleChannel(const GlbTexture* source, const TextureMip& target, uint32_t x, uint32_t y, size_t channel) {
            if (!source) return 1.0f;
            const TextureMip& pixels = source->pixels;
            if (pixels.width == target.width && pixels.height == target.height) return ReadChannel(pixels, x, y, channel);

            const float sampleX = (x + 0.5f) * pixels.width / target.width - 0.5f;
            const float sampleY = (y + 0.5f) * pixels.height / target.height - 0.5f;
            const auto left = static_cast<int64_t>(std::floor(sampleX));
            const auto top = static_cast<int64_t>(std::floor(sampleY));
            const uint32_t x0 = WrapTexel(left, pixels.width, source->wrapS);
            const uint32_t x1 = WrapTexel(left + 1, pixels.width, source->wrapS);
            const uint32_t y0 = WrapTexel(top, pixels.height, source->wrapT);
            const uint32_t y1 = WrapTexel(top + 1, pixels.height, source->wrapT);
            const float horizontal = sampleX - static_cast<float>(left);
            const float vertical = sampleY - static_cast<float>(top);
            const float topValue = std::lerp(ReadChannel(pixels, x0, y0, channel), ReadChannel(pixels, x1, y0, channel), horizontal);
            const float bottomValue = std::lerp(ReadChannel(pixels, x0, y1, channel), ReadChannel(pixels, x1, y1, channel), horizontal);
            return std::lerp(topValue, bottomValue, vertical);
        }

        BakedGlbTexture BakeRma(const GlbTexture* metallicRoughness, const GlbTexture* occlusion, const GlbMaterial& material) {
            // Use the dimensions of the source with more texels.
            const GlbTexture* resolution = metallicRoughness;
            if (occlusion && (!resolution || occlusion->pixels.data.size() > resolution->pixels.data.size())) {
                resolution = occlusion;
            }
            BakedGlbTexture output = MakeTexture(resolution, ImageFormat::RGBA8_UNORM);
            TextureMip& pixels = output.image.mips.front();
            pixels.data.resize(static_cast<size_t>(pixels.width) * pixels.height * 4);
            for (uint32_t y = 0; y < pixels.height; ++y) {
                for (uint32_t x = 0; x < pixels.width; ++x) {
                    const size_t offset = (static_cast<size_t>(y) * pixels.width + x) * 4;
                    const float ambient = SampleChannel(occlusion, pixels, x, y, 0);
                    // glTF ORM stores occlusion, roughness, metallic. Hell RMA stores roughness, metallic, occlusion.
                    pixels.data[offset] = PackChannel(SampleChannel(metallicRoughness, pixels, x, y, 1) * material.roughness);
                    pixels.data[offset + 1] = PackChannel(SampleChannel(metallicRoughness, pixels, x, y, 2) * material.metallic);
                    pixels.data[offset + 2] = PackChannel(std::lerp(1.0f, ambient, material.occlusionStrength));
                }
            }
            return output;
        }
    }

    bool BakeGlbMaterials(const GlbMaterialData& model, std::vector<BakedGlbMaterial>& materials) {
        std::vector<BakedGlbMaterial> baked(model.materials.size());
        std::vector<bool> prepared(model.materials.size());
        for (uint32_t index : model.meshMaterials) {
            if (prepared[index]) continue;
            const GlbMaterial& source = model.materials[index];
            const GlbTexture* metallicRoughness = GetTexture(model, source.metallicRoughnessTexture);
            const GlbTexture* occlusion = GetTexture(model, source.occlusionTexture);
            if (metallicRoughness && occlusion &&
                (metallicRoughness->wrapS != occlusion->wrapS || metallicRoughness->wrapT != occlusion->wrapT)) {
                return false;
            }

            BakedGlbMaterial& material = baked[index];
            material.baseColor = BakeBaseColor(GetTexture(model, source.baseColorTexture), source.baseColor);
            material.rma = BakeRma(metallicRoughness, occlusion, source);
            if (const GlbTexture* normal = GetTexture(model, source.normalTexture)) {
                material.normal = MakeTexture(normal, ImageFormat::RGBA8_UNORM);
                material.normal.image.mips.front().data = normal->pixels.data;
                material.normalScale = source.normalScale;
            }
            prepared[index] = true;
        }
        materials = std::move(baked);
        return true;
    }
}
