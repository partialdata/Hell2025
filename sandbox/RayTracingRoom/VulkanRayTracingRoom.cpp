#include "VulkanRayTracingRoom.h"

#include "Hell/Backend/BackEnd.h"
#include "Hell/Geometry/PrimitiveMesh.h"
#include "Hell/Render/API/Vulkan/Managers/vk_command_manager.h"
#include "Hell/Render/API/Vulkan/Managers/vk_memory_manager.h"
#include "Hell/Render/API/Vulkan/Managers/vk_raytracing_manager.h"
#include "Hell/Render/API/Vulkan/Managers/vk_resource_manager.h"
#include "Hell/Render/API/Vulkan/Managers/vk_swapchain_manager.h"
#include "Hell/Render/API/Vulkan/Types/vk_allocated_image.h"
#include "Hell/Render/API/Vulkan/vk_tools.h"
#include "Hell/ResourceManagement/ResourceManager.h"
#include "Unloved/Render/API/Vulkan/VK_renderer_internal.h"

#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <vector>

namespace {
    constexpr uint32_t WIDTH = 1152;
    constexpr uint32_t HEIGHT = 648;
    constexpr glm::vec3 LIGHT_CENTER(-0.65f, 3.98f, -0.40f);
    constexpr glm::vec2 LIGHT_HALF_SIZE(1.4f, 0.95f);
    constexpr VkFormat ROOM_FORMAT = VK_FORMAT_R8G8B8A8_UNORM;
    constexpr VkFormat ACCUMULATION_FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;

    // Instance IDs match the material and normal selection in the room shader.
    enum MaterialId : uint32_t {
        WALL, FLOOR, TEAL, RED, PLINTH, LIGHT, CHROME, COPPER, CERAMIC
    };

    struct RoomPush {
        glm::vec4 eyeAndAspect;
        glm::vec4 forwardAndSamples;
        glm::vec4 lightCenterAndHistoryCount;
        glm::vec4 lightHalfSizeAndDirectOnly;
    };

    struct Room {
        AllocatedImage* target = nullptr;
        AllocatedImage* accumulation = nullptr;
        VulkanPipeline* pipeline = nullptr;
        VulkanDescriptorSet* descriptors = nullptr;
        VulkanPipeline* resolvePipeline = nullptr;
        VulkanDescriptorSet* resolveDescriptors = nullptr;
    };

    VkAccelerationStructureInstanceKHR MakeInstance(
        uint64_t address, MaterialId material, glm::vec3 center, glm::vec3 scale) {
        VkAccelerationStructureInstanceKHR instance{};
        instance.transform.matrix[0][0] = scale.x;
        instance.transform.matrix[1][1] = scale.y;
        instance.transform.matrix[2][2] = scale.z;
        instance.transform.matrix[0][3] = center.x;
        instance.transform.matrix[1][3] = center.y;
        instance.transform.matrix[2][3] = center.z;
        instance.instanceCustomIndex = material;
        instance.mask = 0xff;
        instance.flags = VK_GEOMETRY_INSTANCE_FORCE_OPAQUE_BIT_KHR;
        instance.accelerationStructureReference = address;
        return instance;
    }

    VkAccelerationStructureKHR CreateRoomGeometry() {
        auto& geometry = Hell::ResourceManager::GetMeshBuffer("AssetGeometry");
        const uint32_t boxId = geometry.AddMesh(Hell::PrimitiveMesh::GenerateCubeVertices(),
            Hell::PrimitiveMesh::GenerateCubeIndices(), "RayRoomBox");
        const uint32_t sphereId = geometry.AddMesh(Hell::PrimitiveMesh::GenerateSphereVertices(1.0f, 80, 128),
            Hell::PrimitiveMesh::GenerateSphereIndices(80, 128), "RayRoomSphere");

        const Mesh* box = geometry.GetMeshById(boxId);
        const Mesh* sphere = geometry.GetMeshById(sphereId);
        if (!box || !sphere || !box->vulkanBlasId || !sphere->vulkanBlasId) return VK_NULL_HANDLE;
        const auto* boxBlas = VulkanResourceManager::GetAccelerationStructure(box->vulkanBlasId);
        const auto* sphereBlas = VulkanResourceManager::GetAccelerationStructure(sphere->vulkanBlasId);
        if (!boxBlas || !sphereBlas || !boxBlas->GetDeviceAddress() || !sphereBlas->GetDeviceAddress()) {
            return VK_NULL_HANDLE;
        }
        const auto boxAddress = boxBlas->GetDeviceAddress();
        const auto sphereAddress = sphereBlas->GetDeviceAddress();

        const std::vector<VkAccelerationStructureInstanceKHR> instances = {
            MakeInstance(boxAddress, FLOOR,    { 0.0f, -0.1f, -0.6f }, { 9.0f, 0.2f, 12.2f }),
            MakeInstance(boxAddress, WALL,     { 0.0f,  2.1f, -5.1f }, { 9.0f, 4.2f, 0.2f }),
            MakeInstance(boxAddress, TEAL,     {-4.5f,  2.1f, -0.6f }, { 0.2f, 4.2f, 12.2f }),
            MakeInstance(boxAddress, WALL,     { 4.5f,  2.1f, -0.6f }, { 0.2f, 4.2f, 12.2f }),
            MakeInstance(boxAddress, WALL,     { 0.0f,  4.2f, -0.6f }, { 9.0f, 0.2f, 12.2f }),
            MakeInstance(boxAddress, TEAL,     { 0.9f,  2.1f, -4.96f }, { 2.9f, 3.05f, 0.10f }),
            MakeInstance(boxAddress, RED,      {-2.1f,  2.1f, -4.94f }, { 1.6f, 3.05f, 0.12f }),
            MakeInstance(boxAddress, PLINTH,   {-1.22f, 0.15f, -0.57f }, { 2.24f, 0.30f, 2.12f }),
            MakeInstance(boxAddress, PLINTH,   { 1.23f, 0.12f, -1.25f }, { 1.9f, 0.24f, 1.85f }),
            MakeInstance(boxAddress, LIGHT, LIGHT_CENTER + glm::vec3(0, 0.025f, 0),
                { LIGHT_HALF_SIZE.x * 2.0f, 0.05f, LIGHT_HALF_SIZE.y * 2.0f }),
            MakeInstance(sphereAddress, CHROME, { -1.22f, 1.35f, -0.57f }, glm::vec3(1.05f)),
            MakeInstance(sphereAddress, COPPER, {  1.23f, 1.05f, -1.25f }, glm::vec3(0.81f)),
            MakeInstance(sphereAddress, CERAMIC,{  1.93f, 0.46f,  0.70f }, glm::vec3(0.46f))
        };
        const auto tlasId = VulkanResourceManager::CreateAccelerationStructure();
        VulkanRaytracingManager::CreateTLAS(tlasId, instances);
        const auto* tlas = VulkanResourceManager::GetAccelerationStructure(tlasId);
        return tlas ? tlas->GetHandle() : VK_NULL_HANDLE;
    }

    bool InitRoom(Room& room) {
        const auto tlas = CreateRoomGeometry();
        if (!tlas) return false;

        const VkDescriptorSetLayoutBinding binding{
            0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr
        };
        VkDescriptorSetLayoutCreateInfo layoutInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        layoutInfo.bindingCount = 1;
        layoutInfo.pBindings = &binding;
        auto& descriptor = VulkanResourceManager::CreateDescriptorSet("RayRoom", layoutInfo, DescriptorSetLifetime::STATIC);
        if (!descriptor.GetLayout()) return false;
        room.descriptors = &descriptor.GetSet();
        if (!room.descriptors->GetHandle()) return false;
        room.descriptors->WriteAccelerationStructure(0, tlas);
        room.descriptors->Update();

        const auto& shader = VulkanResourceManager::CreateShader("RayRoom",
            { "VK_fullscreen_triangle.vert", "RayTracingRoom/VK_raytracing_room.frag" });
        room.pipeline = &VulkanResourceManager::CreatePipeline("RayRoom");
        room.pipeline->SetShader(&shader);
        room.pipeline->SetDepthTest(false, false);
        room.pipeline->SetCullMode(VK_CULL_MODE_NONE);
        room.pipeline->AddColorAttachmentFormat(ACCUMULATION_FORMAT);
        room.pipeline->AddDescriptorSetLayout(descriptor.GetLayout());
        room.pipeline->AddPushConstant(sizeof(RoomPush), VK_SHADER_STAGE_FRAGMENT_BIT);
        room.pipeline->SetColorBlending(true);
        room.pipeline->SetColorBlendFactors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
            VK_BLEND_OP_ADD, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD);
        if (!room.pipeline->Build()) return false;

        room.accumulation = &VulkanResourceManager::CreateAllocatedImage("RayRoomAccumulation", WIDTH, HEIGHT,
            VK_SAMPLE_COUNT_1_BIT, ACCUMULATION_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        room.target = &VulkanResourceManager::CreateAllocatedImage("RayRoomColor", WIDTH, HEIGHT,
            VK_SAMPLE_COUNT_1_BIT, ROOM_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        if (!room.target->GetImageView() || !room.accumulation->GetImageView()) return false;

        const VkDescriptorSetLayoutBinding resolveBinding{
            0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr
        };
        layoutInfo.pBindings = &resolveBinding;
        auto& resolveLayout = VulkanResourceManager::CreateDescriptorSet("RayRoomResolve", layoutInfo,
            DescriptorSetLifetime::STATIC);
        if (!resolveLayout.GetLayout()) return false;
        room.resolveDescriptors = &resolveLayout.GetSet();
        const auto sampler = VulkanResourceManager::CreateSampler("RayRoomResolve", VK_FILTER_NEAREST, VK_FILTER_NEAREST,
            VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE).GetSampler();
        if (!room.resolveDescriptors->GetHandle() || !sampler) return false;
        room.resolveDescriptors->WriteImage(0, room.accumulation->GetImageView(), sampler, VK_IMAGE_LAYOUT_GENERAL);
        room.resolveDescriptors->Update();
        const auto& resolveShader = VulkanResourceManager::CreateShader("RayRoomResolve",
            { "VK_fullscreen_triangle.vert", "RayTracingRoom/VK_raytracing_room_resolve.frag" });
        room.resolvePipeline = &VulkanResourceManager::CreatePipeline("RayRoomResolve");
        room.resolvePipeline->SetShader(&resolveShader);
        room.resolvePipeline->SetDepthTest(false, false);
        room.resolvePipeline->SetCullMode(VK_CULL_MODE_NONE);
        room.resolvePipeline->AddColorAttachmentFormat(ROOM_FORMAT);
        room.resolvePipeline->AddDescriptorSetLayout(resolveLayout.GetLayout());
        return room.resolvePipeline->Build();
    }

    void DrawFullscreen(VkCommandBuffer cmd, const VulkanPipeline& pipeline, const VulkanDescriptorSet& descriptors,
        AllocatedImage& target, VkAttachmentLoadOp loadOp, const RoomPush* push = nullptr) {
        target.Sync(cmd, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
        VkRenderingAttachmentInfo color{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        color.imageView = target.GetImageView();
        color.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        color.loadOp = loadOp;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

        VkRenderingInfo rendering{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        rendering.renderArea.extent = { WIDTH, HEIGHT };
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &color;
        vkCmdBeginRendering(cmd, &rendering);
        const VkViewport viewport{ 0.0f, 0.0f, static_cast<float>(WIDTH), static_cast<float>(HEIGHT), 0, 1 };
        const VkRect2D scissor{ {}, { WIDTH, HEIGHT } };
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &scissor);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.GetHandle());
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.GetLayout(),
            0, 1, descriptors.GetHandlePtr(), 0, nullptr);
        if (push) vkCmdPushConstants(cmd, pipeline.GetLayout(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(RoomPush), push);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
    }

    void PresentRoom(const Room& room, const VulkanRenderer::SwapchainFrame& frame) {
        VkCommandBuffer cmd = frame.commandBuffer;
        room.target->Sync(cmd, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT);
        vktools::setImageLayout(cmd, frame.swapchainImage, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageBlit region{};
        region.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.srcOffsets[1] = { static_cast<int32_t>(WIDTH), static_cast<int32_t>(HEIGHT), 1 };
        region.dstSubresource = region.srcSubresource;
        region.dstOffsets[1] = { static_cast<int32_t>(frame.extent.width), static_cast<int32_t>(frame.extent.height), 1 };
        vkCmdBlitImage(cmd, room.target->GetImage(), VK_IMAGE_LAYOUT_GENERAL, frame.swapchainImage,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region, VK_FILTER_NEAREST);
        vktools::setImageLayout(cmd, frame.swapchainImage, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
    }

    bool SavePreview(const AllocatedImage& image) {
        const auto allocator = VulkanMemoryManager::GetAllocator();
        VkBufferCreateInfo bufferInfo{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bufferInfo.size = WIDTH * HEIGHT * 4;
        bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo allocationInfo{};
        allocationInfo.usage = VMA_MEMORY_USAGE_AUTO;
        allocationInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VkBuffer buffer = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        VmaAllocationInfo mapped{};
        if (vmaCreateBuffer(allocator, &bufferInfo, &allocationInfo, &buffer, &allocation, &mapped) != VK_SUCCESS) {
            return false;
        }

        VulkanCommandManager::SubmitImmediate([&](VkCommandBuffer cmd) {
            VkBufferImageCopy copy{};
            copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            copy.imageExtent = { WIDTH, HEIGHT, 1 };
            vkCmdCopyImageToBuffer(cmd, image.GetImage(), VK_IMAGE_LAYOUT_GENERAL, buffer, 1, &copy);
            VkMemoryBarrier2 barrier{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
            VkDependencyInfo dependency{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
            dependency.memoryBarrierCount = 1;
            dependency.pMemoryBarriers = &barrier;
            vkCmdPipelineBarrier2(cmd, &dependency);
        });
        const bool saved = mapped.pMappedData && vmaInvalidateAllocation(allocator, allocation, 0, VK_WHOLE_SIZE) == VK_SUCCESS &&
            stbi_write_png("raytracing-room.png", WIDTH, HEIGHT, 4, mapped.pMappedData, WIDTH * 4);
        vmaDestroyBuffer(allocator, buffer, allocation);
        return saved;
    }
}

int RunVulkanRayTracingRoom(bool capturePreview) {
    if (!Hell::BackEnd::Init({
        .api = API::VULKAN,
        .title = "Hell | Ray Tracing Room",
        .windowedWidth = WIDTH,
        .windowedHeight = HEIGHT,
        .loadAssets = false
    })) return 1;

    Room room;
    bool ok = InitRoom(room);
    bool presentedPreview = false;
    bool directOnly = false;
    float angle = 0.22f;
    float distance = 6.0f;
    uint32_t historyCount = 0;
    const uint32_t historyLimit = capturePreview ? 48 : 128;
    VkExtent2D lastExtent{};
    const auto previewDeadline = std::chrono::steady_clock::now() + std::chrono::minutes(1);
    auto* window = static_cast<GLFWwindow*>(Hell::BackEnd::GetWindowPointer());
    glfwSetInputMode(window, GLFW_STICKY_KEYS, GLFW_TRUE);
    while (ok && Hell::BackEnd::WindowIsOpen() && !VulkanRenderer::HasFrameSubmissionFailed() &&
           (!capturePreview || (!presentedPreview && std::chrono::steady_clock::now() < previewDeadline))) {
        Hell::BackEnd::BeginFrame();
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
            Hell::BackEnd::ForceCloseWindow();
            break;
        }
        const float previousAngle = angle;
        const float previousDistance = distance;
        const bool previousDirectOnly = directOnly;
        if (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS) angle -= 0.025f;
        if (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS) angle += 0.025f;
        if (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS) distance -= 0.035f;
        if (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS) distance += 0.035f;
        if (glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS && directOnly) {
            directOnly = false;
            glfwSetWindowTitle(window, "Hell | Ray Tracing Room");
        }
        if (glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS && !directOnly) {
            directOnly = true;
            glfwSetWindowTitle(window, "Hell | Ray Tracing Room - Direct lighting");
        }
        angle = std::clamp(angle, -0.56f, 0.56f);
        distance = std::clamp(distance, 4.4f, 7.1f);
        if (angle != previousAngle || distance != previousDistance || directOnly != previousDirectOnly) historyCount = 0;
        const glm::vec3 focus(0.0f, 1.58f, -0.9f);
        const glm::vec3 eye = focus + glm::vec3(std::sin(angle) * distance, 0.57f, std::cos(angle) * distance);
        VulkanRenderer::SwapchainFrame frame;
        if (VulkanRenderer::BeginSwapchainFrame(frame, false)) {
            if (lastExtent.width != frame.extent.width || lastExtent.height != frame.extent.height) {
                historyCount = 0;
                lastExtent = frame.extent;
            }
            if (historyCount < historyLimit) {
                const float aspect = static_cast<float>(frame.extent.width) / static_cast<float>(frame.extent.height);
                const RoomPush push{
                    glm::vec4(eye, aspect),
                    glm::vec4(glm::normalize(focus - eye), capturePreview ? 48.0f : 12.0f),
                    glm::vec4(LIGHT_CENTER, static_cast<float>(historyCount)),
                    glm::vec4(LIGHT_HALF_SIZE, directOnly ? 1.0f : 0.0f, 0.0f)
                };
                const auto loadOp = historyCount == 0 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
                DrawFullscreen(frame.commandBuffer, *room.pipeline, *room.descriptors, *room.accumulation, loadOp, &push);
                room.accumulation->Sync(frame.commandBuffer, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
                DrawFullscreen(frame.commandBuffer, *room.resolvePipeline, *room.resolveDescriptors,
                    *room.target, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
                ++historyCount;
            }
            PresentRoom(room, frame);
            const bool presented = VulkanRenderer::EndSwapchainFrame(frame);
            presentedPreview = capturePreview && presented && historyCount == historyLimit;
        }
        Hell::BackEnd::EndFrame();
    }

    VulkanRenderer::WaitIdle();
    if (capturePreview) {
        ok = ok && presentedPreview && SavePreview(*room.target);
        if (ok) std::cout << "Wrote raytracing-room.png (" << historyCount * 48 << " samples per pixel)\n";
    }
    if (!ok) std::cerr << "Vulkan ray tracing room did not finish.\n";
    VulkanRenderer::CleanUp();
    Hell::BackEnd::CleanUp();
    return ok && !VulkanRenderer::HasFrameSubmissionFailed() ? 0 : 1;
}
