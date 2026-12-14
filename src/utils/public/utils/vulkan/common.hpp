#pragma once

#include <optional>
#include <vector>
#include <volk/volk.h>

namespace Prism::Utils::Vulkan::Common
{
    struct QueueFamilyIndices
    {
        std::optional<uint32_t> graphicsFamily;
        std::optional<uint32_t> presentFamily;

        bool isComplete() const { return graphicsFamily.has_value() && presentFamily.has_value(); }
    };

    QueueFamilyIndices findQueueFamilies(VkSurfaceKHR surface, VkPhysicalDevice device);

    VkShaderModule loadShaderModule(VkDevice device, const char* spvPath);

#ifdef DEBUG
    void addDebugName(VkDevice device, VkBuffer buffer, const char* name);
#endif
} // namespace Prism::Utils::Vulkan::Common