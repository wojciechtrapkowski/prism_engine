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
#include "glm/glm.hpp"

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

        struct Stage
        {
            VkDescriptorSetLayout        descriptorSetLayout = VK_NULL_HANDLE;
            std::vector<VkDescriptorSet> descriptorSets{};
            VkPipelineLayout             pipelineLayout = VK_NULL_HANDLE;
            VkPipeline                   pipeline       = VK_NULL_HANDLE;
        };

        struct AABB
        {
            glm::vec4 lower;
            glm::vec4 upper;
        };

        struct PrimitivesStagePushConstants
        {
            uint32_t primitiveCount     = 0;
            uint32_t meshInBufferOffset = 0;
        };

    private:
        inline static const Resources::Resource::ID PRIMITIVES_BUFFER_ID =
            std::hash<std::string_view>{}("GPUCustomRaytracedGeometryDrawingSubsystem/PrimitivesBuffer");

        Resources::ContextResources& _contextResources;

        VkDescriptorPool _descriptorPool = VK_NULL_HANDLE;

        Stage _createPrimitivesStage;

        std::optional<Resources::VkBufferResource<AABB>> _primitivesBufferToDeleteOpt            = std::nullopt;
        bool                                             _doWeHaveToFillPrimitivesBufferContents = false;
    };
}; // namespace Prism::Systems::Subsystems::MeshDrawingSystem