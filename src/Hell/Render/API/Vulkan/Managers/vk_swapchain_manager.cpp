#include "vk_swapchain_manager.h"
#include "vk_device_manager.h"
#include "vk_instance_manager.h"

#include "Hell/Backend/BackEnd.h"
#include "Hell/Logging.h"

#include <algorithm>
#include <limits>

namespace VulkanSwapchainManager {
    VkSwapchainKHR g_swapchain = VK_NULL_HANDLE;
    VkExtent2D g_swapchainExtent = {};
    constexpr VkFormat SWAPCHAIN_FORMAT = VK_FORMAT_R8G8B8A8_UNORM;
    constexpr VkColorSpaceKHR SWAPCHAIN_COLOR_SPACE = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    std::vector<VkImage> g_swapchainImages;
    std::vector<VkImageView> g_swapchainImageViews;
    // A render fence does not track presentation. Reacquiring the image does.
    std::vector<VkSemaphore> g_renderFinishedSemaphores;

    static bool CreateSwapchain();

    bool Init() {
        if (!CreateSwapchain()) return false;
        Logging::Init() << "VulkanSwapchainManager::Init()\n";
        return true;
    }

    bool RecreateSwapchain() {
        if (vkDeviceWaitIdle(VulkanDeviceManager::GetDevice()) != VK_SUCCESS) {
            Logging::Error() << "Vulkan swapchain recreation could not wait for the device.\n";
            return false;
        }

        Cleanup();
        if (!CreateSwapchain()) return false;
        Logging::Init() << "Vulkan swapchain recreated at " << g_swapchainExtent.width << "x" << g_swapchainExtent.height << "\n";
        return true;
    }

    static bool CreateSwapchain() {
        VkDevice device = VulkanDeviceManager::GetDevice();
        VkPhysicalDevice physicalDevice = VulkanDeviceManager::GetPhysicalDevice();
        VkSurfaceKHR surface = VulkanInstanceManager::GetSurface();

        // Query Surface Capabilities
        VkSurfaceCapabilitiesKHR capabilities{};
        constexpr VkImageUsageFlags imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice, surface, &capabilities) != VK_SUCCESS ||
            (capabilities.supportedUsageFlags & imageUsage) != imageUsage) {
            Logging::Error() << "Vulkan surface cannot support the required swapchain image usage.\n";
            return false;
        }

        uint32_t formatCount = 0;
        if (vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &formatCount, nullptr) != VK_SUCCESS ||
            formatCount == 0) {
            Logging::Error() << "Vulkan surface has no usable swapchain formats.\n";
            return false;
        }
        std::vector<VkSurfaceFormatKHR> formats(formatCount);
        if (vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &formatCount, formats.data()) != VK_SUCCESS ||
            std::none_of(formats.begin(), formats.begin() + formatCount, [](const VkSurfaceFormatKHR& format) {
                return (format.format == SWAPCHAIN_FORMAT || format.format == VK_FORMAT_UNDEFINED) &&
                       format.colorSpace == SWAPCHAIN_COLOR_SPACE;
            })) {
            Logging::Error() << "Vulkan surface does not support the renderer's RGBA8 swapchain format.\n";
            return false;
        }

        // Resolve Extent
        VkExtent2D extent = capabilities.currentExtent;
        if (extent.width == std::numeric_limits<uint32_t>::max()) {
            extent.width = static_cast<uint32_t>(std::max(1, Hell::BackEnd::GetDrawableWidth()));
            extent.height = static_cast<uint32_t>(std::max(1, Hell::BackEnd::GetDrawableHeight()));
            extent.width = std::clamp(extent.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
            extent.height = std::clamp(extent.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);
        }
        g_swapchainExtent = extent;

        // Determine Image Count
        uint32_t imageCount = capabilities.minImageCount + 1;
        if (capabilities.maxImageCount > 0 && imageCount > capabilities.maxImageCount) {
            imageCount = capabilities.maxImageCount;
        }

        // Configure Creation Info
        VkSwapchainCreateInfoKHR createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        createInfo.surface = surface;
        createInfo.minImageCount = imageCount;
        createInfo.imageFormat = SWAPCHAIN_FORMAT;
        createInfo.imageColorSpace = SWAPCHAIN_COLOR_SPACE;
        createInfo.imageExtent = extent;
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage = imageUsage;

        uint32_t queueFamilyIndices[] = {
            VulkanDeviceManager::GetGraphicsQueueFamily(),
            VulkanDeviceManager::GetPresentQueueFamily()
        };

        if (queueFamilyIndices[0] == queueFamilyIndices[1]) {
            createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        }
        else {
            createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            createInfo.queueFamilyIndexCount = 2;
            createInfo.pQueueFamilyIndices = queueFamilyIndices;
        }

        createInfo.preTransform = capabilities.currentTransform;
        for (auto mode : { VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                           VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR }) {
            if (capabilities.supportedCompositeAlpha & mode) {
                createInfo.compositeAlpha = mode;
                break;
            }
        }
        createInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR; // Standard fallback
        createInfo.clipped = VK_TRUE;
        createInfo.oldSwapchain = VK_NULL_HANDLE;

        if (vkCreateSwapchainKHR(device, &createInfo, nullptr, &g_swapchain) != VK_SUCCESS) {
            Logging::Error() << "Failed to create the Vulkan swapchain.\n";
            return false;
        }

        // Retrieve Images
        uint32_t actualImageCount = 0;
        if (vkGetSwapchainImagesKHR(device, g_swapchain, &actualImageCount, nullptr) != VK_SUCCESS || actualImageCount == 0) {
            Logging::Error() << "Vulkan swapchain has no usable images.\n";
            Cleanup();
            return false;
        }
        g_swapchainImages.resize(actualImageCount);
        if (vkGetSwapchainImagesKHR(device, g_swapchain, &actualImageCount, g_swapchainImages.data()) != VK_SUCCESS) {
            Logging::Error() << "Could not read Vulkan swapchain images.\n";
            Cleanup();
            return false;
        }
        g_swapchainImages.resize(actualImageCount);

        // Create Image Views
        g_swapchainImageViews.resize(g_swapchainImages.size());
        g_renderFinishedSemaphores.resize(g_swapchainImages.size());
        const VkSemaphoreCreateInfo semaphoreInfo{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        for (size_t i = 0; i < g_swapchainImages.size(); i++) {
            VkImageViewCreateInfo viewInfo{};
            viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            viewInfo.image = g_swapchainImages[i];
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = SWAPCHAIN_FORMAT;
            viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            viewInfo.subresourceRange.baseMipLevel = 0;
            viewInfo.subresourceRange.levelCount = 1;
            viewInfo.subresourceRange.baseArrayLayer = 0;
            viewInfo.subresourceRange.layerCount = 1;

            if (vkCreateImageView(device, &viewInfo, nullptr, &g_swapchainImageViews[i]) != VK_SUCCESS ||
                vkCreateSemaphore(device, &semaphoreInfo, nullptr, &g_renderFinishedSemaphores[i]) != VK_SUCCESS) {
                Logging::Error() << "Could not create Vulkan swapchain image resources.\n";
                Cleanup();
                return false;
            }
        }
        return true;
    }

    void Cleanup() {
        for (auto imageView : g_swapchainImageViews) {
            vkDestroyImageView(VulkanDeviceManager::GetDevice(), imageView, nullptr);
        }
        for (auto semaphore : g_renderFinishedSemaphores) {
            vkDestroySemaphore(VulkanDeviceManager::GetDevice(), semaphore, nullptr);
        }
        vkDestroySwapchainKHR(VulkanDeviceManager::GetDevice(), g_swapchain, nullptr);
        g_swapchain = VK_NULL_HANDLE;
        g_swapchainExtent = {};
        g_swapchainImageViews.clear();
        g_swapchainImages.clear();
        g_renderFinishedSemaphores.clear();
    }

    VkSwapchainKHR GetSwapchain() { return g_swapchain; }
    VkExtent2D GetSwapchainExtent() { return g_swapchainExtent; }
    VkFormat GetSwapchainImageFormat() { return SWAPCHAIN_FORMAT; }
    VkSemaphore GetRenderFinishedSemaphore(uint32_t imageIndex) { return g_renderFinishedSemaphores[imageIndex]; }
    std::vector<VkImage>& GetSwapchainImages() { return g_swapchainImages; }
    std::vector<VkImageView>& GetSwapchainImageViews() { return g_swapchainImageViews; }
}
