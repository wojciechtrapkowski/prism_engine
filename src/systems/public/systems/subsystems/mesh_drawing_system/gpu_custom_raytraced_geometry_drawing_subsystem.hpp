#pragma once

#include "resources/vulkan_resource.hpp"
#include "resources/scene.hpp"
#include "resources/context_resources.hpp"
#include "resources/render_target_resource.hpp"
#include "resources/vulkan/vk_staging_buffer_resource.hpp"
#include "resources/vulkan/vk_acceleration_structure_resource.hpp"

#include "components/transform.hpp"

#include "events/raytrace_events.hpp"

#include "volk/volk.h"
#include "entt/signal/sigh.hpp"

#include <vector>

namespace Prism::Systems::Subsystems::MeshDrawingSystem
{
    struct GPUCustomRaytracedGeometryDrawingSubsystem
    {
    public:
        GPUCustomRaytracedGeometryDrawingSubsystem(Resources::ContextResources& contextResources);
        ~GPUCustomRaytracedGeometryDrawingSubsystem();

        GPUCustomRaytracedGeometryDrawingSubsystem(GPUCustomRaytracedGeometryDrawingSubsystem& other)            = delete;
        GPUCustomRaytracedGeometryDrawingSubsystem& operator=(GPUCustomRaytracedGeometryDrawingSubsystem& other) = delete;

        GPUCustomRaytracedGeometryDrawingSubsystem(GPUCustomRaytracedGeometryDrawingSubsystem&& other)            = delete;
        GPUCustomRaytracedGeometryDrawingSubsystem& operator=(GPUCustomRaytracedGeometryDrawingSubsystem&& other) = delete;

        void Update(float deltaTime, VkCommandBuffer commandBuffer, Resources::Scene& scene, Resources::VkStagingBufferResource& stagingBuffer);

        void Render(float deltaTime, VkCommandBuffer commandBuffer, Resources::Scene& scene, Resources::RenderTargetResource& renderTarget);

    private:
        Resources::ContextResources& _contextResources;

        VkDescriptorPool             _descriptorPool          = VK_NULL_HANDLE;
        VkDescriptorSetLayout        _descriptorSetLayout     = VK_NULL_HANDLE;
        std::vector<VkDescriptorSet> _descriptorSets          = {};
        VkPipelineLayout             _pipelineLayout          = VK_NULL_HANDLE;
        VkPipeline                   _buildBVHComputePipeline = VK_NULL_HANDLE;
    };
}; // namespace Prism::Systems::Subsystems::MeshDrawingSystem