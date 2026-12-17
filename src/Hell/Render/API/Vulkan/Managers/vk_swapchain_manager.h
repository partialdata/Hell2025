#pragma once
#include "Hell/Render/API/Vulkan/vk_common.h"
#include <vector>

namespace VulkanSwapchainManager {
    bool Init();
    void Cleanup();

    bool RecreateSwapchain();

    VkSwapchainKHR GetSwapchain();
    VkExtent2D GetSwapchainExtent();
    VkFormat GetSwapchainImageFormat();
    VkSemaphore GetRenderFinishedSemaphore(uint32_t imageIndex);
    std::vector<VkImage>& GetSwapchainImages();
    std::vector<VkImageView>& GetSwapchainImageViews();
}
