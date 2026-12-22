#include "systems/subsystems/mesh_drawing_system/gpu_custom_raytraced_geometry_drawing_subsystem.hpp"

#include "components/aabb.hpp"
#include "components/mesh.hpp"
#include "components/camera.hpp"
#include "components/transform.hpp"
#include "components/tags.hpp"
#include "components/systems_settings.hpp"

#include "resources/resource_storage.hpp"
#include "resources/mesh_resource.hpp"
#include "resources/common_resource.hpp"

#include "utils/vulkan/common.hpp"

#include <optional>
#include <stack>
#include <format>
#include <string>

#include "glm/glm.hpp"
#include "imgui_impl_vulkan.h"

#ifndef CREATE_PRIMITIVES_COMP_SHADER_PATH
#error "CREATE_PRIMITIVES_COMP_SHADER_PATH is not defined!"
#endif

#ifndef SAH_BUILD_BVH_COMP_SHADER_PATH
#error "BUILD_BVH_COMP_SHADER_PATH is not defined!"
#endif

#ifndef RAYTRACE_COMP_SHADER_PATH
#error "RAYTRACE_COMP_SHADER_PATH is not defined!"
#endif

namespace Prism::Systems::Subsystems::MeshDrawingSystem
{
    namespace
    {
        using Stage = GPUCustomRaytracedGeometryDrawingSubsystem::Stage;

        VkDescriptorPool createDescriptorPool(VkDevice device)
        {
            VkDescriptorPool descriptorPool;

            std::array<VkDescriptorPoolSize, 2> poolSizes{};
            poolSizes[0].type            = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            poolSizes[0].descriptorCount = 1 * Resources::VulkanResource::FRAMES_IN_FLIGHT;

            poolSizes[1].type            = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            poolSizes[1].descriptorCount = 3 * Resources::VulkanResource::FRAMES_IN_FLIGHT;

            VkDescriptorPoolCreateInfo poolInfo{};
            poolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
            poolInfo.maxSets       = Resources::VulkanResource::FRAMES_IN_FLIGHT;
            poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
            poolInfo.pPoolSizes    = poolSizes.data();
            poolInfo.flags |= VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;

            if (vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool) != VK_SUCCESS) {
                throw std::runtime_error("Failed to create descriptor pool!");
            }

            return descriptorPool;
        }

        Stage createPrimitivesStage(VkDevice device, VkDescriptorPool descriptorPool)
        {
            VkDescriptorSetLayout descriptorSetLayout;

            VkDescriptorSetLayoutBinding uboBinding{};
            uboBinding.binding            = 0;
            uboBinding.descriptorType     = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            uboBinding.descriptorCount    = 1;
            uboBinding.stageFlags         = VK_SHADER_STAGE_COMPUTE_BIT;
            uboBinding.pImmutableSamplers = nullptr;

            VkDescriptorSetLayoutBinding primitivesOutputBinding{};
            primitivesOutputBinding.binding            = 1;
            primitivesOutputBinding.descriptorType     = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            primitivesOutputBinding.descriptorCount    = 1;
            primitivesOutputBinding.stageFlags         = VK_SHADER_STAGE_COMPUTE_BIT;
            primitivesOutputBinding.pImmutableSamplers = nullptr;

            VkDescriptorSetLayoutBinding triangleIndicesBinding{};
            triangleIndicesBinding.binding            = 2;
            triangleIndicesBinding.descriptorType     = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            triangleIndicesBinding.descriptorCount    = 1;
            triangleIndicesBinding.stageFlags         = VK_SHADER_STAGE_COMPUTE_BIT;
            triangleIndicesBinding.pImmutableSamplers = nullptr;

            VkDescriptorSetLayoutBinding triangleVerticesBinding{};
            triangleVerticesBinding.binding            = 3;
            triangleVerticesBinding.descriptorType     = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            triangleVerticesBinding.descriptorCount    = 1;
            triangleVerticesBinding.stageFlags         = VK_SHADER_STAGE_COMPUTE_BIT;
            triangleVerticesBinding.pImmutableSamplers = nullptr;

            std::array<VkDescriptorSetLayoutBinding, 4> bindings = {uboBinding, primitivesOutputBinding, triangleIndicesBinding, triangleVerticesBinding};

            VkDescriptorSetLayoutCreateInfo layoutInfo{};
            layoutInfo.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
            layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
            layoutInfo.pBindings    = bindings.data();

            std::array<VkDescriptorBindingFlags, 4> bindingFlags = {
                0, VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT, VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT, VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT};

            VkDescriptorSetLayoutBindingFlagsCreateInfo bindingFlagsInfo{};
            bindingFlagsInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
            bindingFlagsInfo.bindingCount  = static_cast<uint32_t>(bindingFlags.size());
            bindingFlagsInfo.pBindingFlags = bindingFlags.data();

            layoutInfo.pNext = &bindingFlagsInfo;
            layoutInfo.flags |= VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;

            if (vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &descriptorSetLayout) != VK_SUCCESS) {
                throw std::runtime_error("failed to create descriptor set layout");
            }

            std::vector<VkDescriptorSet> descriptorSets;

            descriptorSets.resize(Resources::VulkanResource::FRAMES_IN_FLIGHT);

            std::vector<VkDescriptorSetLayout> layouts(Resources::VulkanResource::FRAMES_IN_FLIGHT, descriptorSetLayout);

            VkDescriptorSetAllocateInfo allocInfo{};
            allocInfo.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            allocInfo.descriptorPool     = descriptorPool;
            allocInfo.descriptorSetCount = static_cast<uint32_t>(layouts.size());
            allocInfo.pSetLayouts        = layouts.data();

            if (vkAllocateDescriptorSets(device, &allocInfo, descriptorSets.data()) != VK_SUCCESS) {
                throw std::runtime_error("Failed to allocate descriptor sets!");
            }

            VkPipelineLayout           pipelineLayout;
            VkPipelineLayoutCreateInfo pipelineLayoutInfo{};

            VkPushConstantRange pushConstantRange{};
            pushConstantRange.offset     = 0;
            pushConstantRange.size       = sizeof(GPUCustomRaytracedGeometryDrawingSubsystem::PrimitivesStagePushConstants);
            pushConstantRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

            pipelineLayoutInfo.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            pipelineLayoutInfo.setLayoutCount         = 1;
            pipelineLayoutInfo.pSetLayouts            = &descriptorSetLayout;
            pipelineLayoutInfo.pushConstantRangeCount = 1;
            pipelineLayoutInfo.pPushConstantRanges    = &pushConstantRange;

            if (vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, &pipelineLayout) != VK_SUCCESS) {
                throw std::runtime_error("Failed to create pipeline layout!");
            }

            // Load shader modules
            VkShaderModule createPrimitivesShaderModule = Utils::Vulkan::Common::loadShaderModule(device, CREATE_PRIMITIVES_COMP_SHADER_PATH);

            // Shader stages
            VkPipelineShaderStageCreateInfo shaderStages[1]{};

            shaderStages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            shaderStages[0].stage  = VK_SHADER_STAGE_COMPUTE_BIT;
            shaderStages[0].module = createPrimitivesShaderModule;
            shaderStages[0].pName  = "main";

            VkComputePipelineCreateInfo computePipelineCreateInfo{};
            computePipelineCreateInfo.sType              = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            computePipelineCreateInfo.basePipelineHandle = VK_NULL_HANDLE;
            computePipelineCreateInfo.basePipelineIndex  = -1;
            computePipelineCreateInfo.layout             = pipelineLayout;
            computePipelineCreateInfo.stage              = shaderStages[0];

            VkPipeline pipeline{};
            if (vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &computePipelineCreateInfo, nullptr, &pipeline) != VK_SUCCESS) {
                vkDestroyShaderModule(device, createPrimitivesShaderModule, nullptr);
                throw std::runtime_error("vkCreateGraphicsPipelines failed");
            }

            // Cleanup shader modules
            vkDestroyShaderModule(device, createPrimitivesShaderModule, nullptr);

            Stage stage{};
            stage.descriptorSetLayout = descriptorSetLayout;
            stage.descriptorSets      = descriptorSets;
            stage.pipelineLayout      = pipelineLayout;
            stage.pipeline            = pipeline;
            return stage;
        }

        void createPrimitivesStageUpdateDescriptorSet(
            VkDevice        device,
            VkDescriptorSet descriptorSet,
            VkBuffer        commonUniformBuffer,
            VkBuffer        primitivesOutputBuffer,
            VkBuffer        triangleIndicesBuffer,
            VkBuffer        triangleVerticesBuffer)
        {
            constexpr uint32_t kBindingCount = 4;

            const VkBuffer buffers[kBindingCount] = {
                commonUniformBuffer,    // binding 0
                primitivesOutputBuffer, // binding 1
                triangleIndicesBuffer,  // binding 2
                triangleVerticesBuffer  // binding 3
            };

            // How we can use vertex & index buffer here?
            /// Update after bind is needed.
            const VkDescriptorType types[kBindingCount] = {
                VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER};

            VkDescriptorBufferInfo bufferInfos[kBindingCount] = {};
            VkWriteDescriptorSet   writes[kBindingCount]      = {};

            for (uint32_t i = 0; i < kBindingCount; ++i) {
                bufferInfos[i].buffer = buffers[i];
                bufferInfos[i].offset = 0;
                bufferInfos[i].range  = VK_WHOLE_SIZE;

                writes[i].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[i].dstSet          = descriptorSet;
                writes[i].dstBinding      = i;
                writes[i].dstArrayElement = 0;
                writes[i].descriptorType  = types[i];
                writes[i].descriptorCount = 1;
                writes[i].pBufferInfo     = &bufferInfos[i];
            }

            vkUpdateDescriptorSets(device, kBindingCount, writes, 0, nullptr);
        }
    } // namespace

    GPUCustomRaytracedGeometryDrawingSubsystem::GPUCustomRaytracedGeometryDrawingSubsystem(Resources::ContextResources& contextResources) :
        _contextResources(contextResources)
    {
        auto&    vulkanResource = _contextResources.GetVulkanResource();
        VkDevice device         = vulkanResource.GetDevice();

        _descriptorPool        = createDescriptorPool(device);
        _createPrimitivesStage = createPrimitivesStage(device, _descriptorPool);
    };

    GPUCustomRaytracedGeometryDrawingSubsystem::~GPUCustomRaytracedGeometryDrawingSubsystem()
    {
        auto&    vulkanResource = _contextResources.GetVulkanResource();
        VkDevice device         = vulkanResource.GetDevice();

        if (_createPrimitivesStage.pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, _createPrimitivesStage.pipeline, nullptr);
        }
        if (_createPrimitivesStage.pipelineLayout != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device, _createPrimitivesStage.pipelineLayout, nullptr);
        }
        if (_createPrimitivesStage.descriptorSetLayout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device, _createPrimitivesStage.descriptorSetLayout, nullptr);
        }
        if (_descriptorPool != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(device, _descriptorPool, nullptr);
            _descriptorPool = VK_NULL_HANDLE;
        }
    }

    void GPUCustomRaytracedGeometryDrawingSubsystem::Update(
        float deltaTime, VkCommandBuffer commandBuffer, Resources::Scene& scene, Resources::VkStagingBufferResource& stagingBuffer)
    {
        _primitivesBufferToDeleteOpt = std::nullopt;

        uint32_t primitiveCount = 0;

        auto& registry       = scene.GetRegistry();
        auto& meshStorage    = scene.GetMeshStorage();
        auto& systemsStorage = scene.GetSystemsStorage();

        auto                              meshView = registry.view<Components::Mesh>();
        std::set<Resources::Resource::ID> meshesIds;
        for (auto&& [meshEntity, meshComponent] : meshView.each()) {
            meshesIds.insert(meshComponent.resourceId);
        }

        for (auto& id : meshesIds) {
            if (!meshStorage.Contains(id)) {
                continue;
            }

            auto& meshResource = meshStorage.Get<Resources::MeshResource>(id)->get();
            primitiveCount += meshResource.GetIndices().size() / 3; // 3 indices per triangle
        }

        auto primitivesBufferOpt = systemsStorage.Get<Resources::VkBufferResource<AABB>>(PRIMITIVES_BUFFER_ID);

        bool rebuildPrimitivesBuffer = false;

        rebuildPrimitivesBuffer |= !primitivesBufferOpt.has_value();

        if (primitivesBufferOpt) {
            auto& primitivesBuffer = primitivesBufferOpt->get();

            rebuildPrimitivesBuffer |= (primitiveCount != primitivesBuffer.GetElementCount());

            if (rebuildPrimitivesBuffer) {
                _primitivesBufferToDeleteOpt = std::move(primitivesBuffer);
                systemsStorage.Delete(PRIMITIVES_BUFFER_ID);
            }
        }

        if (rebuildPrimitivesBuffer) {
            auto& vmaAllocator = _contextResources.GetVulkanResource().GetVmaAllocator();

            Resources::VkBufferResource<AABB> primitivesBuffer{
                vmaAllocator, primitiveCount * sizeof(AABB), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_GPU_ONLY};

#ifdef DEBUG
            Utils::Vulkan::Common::addDebugName(_contextResources.GetVulkanResource().GetDevice(), primitivesBuffer.GetBuffer(), "Primitives Buffer");
#endif

            _doWeHaveToFillPrimitivesBufferContents |= true;

            systemsStorage.Insert(PRIMITIVES_BUFFER_ID, std::make_unique<Resources::VkBufferResource<AABB>>(std::move(primitivesBuffer)));
        }
    }

    void GPUCustomRaytracedGeometryDrawingSubsystem::Render(
        float deltaTime, VkCommandBuffer commandBuffer, Resources::Scene& scene, Resources::RenderTargetResource& renderTarget)
    {
        auto& resourceStorage = _contextResources.GetResourceStorage();
        auto& systemsStorage  = scene.GetSystemsStorage();
        auto& meshStorage     = scene.GetMeshStorage();
        auto& vulkanResource  = _contextResources.GetVulkanResource();
        auto  currentFrame    = vulkanResource.GetCurrentFrameOffset();
        auto& registry        = scene.GetRegistry();

        // This shouldn't be here.
        auto commonUniformBufferOpt =
            resourceStorage.Get<Resources::VkBufferResource<Resources::CommonResource>>(Resources::CommonResource::UNIFORM_BUFFER_ID, currentFrame);
        if (!commonUniformBufferOpt) {
            return;
        }
        auto& commonUniformBuffer = commonUniformBufferOpt->get();

        if (_doWeHaveToFillPrimitivesBufferContents) {
            auto primitivesBufferOpt = systemsStorage.Get<Resources::VkBufferResource<AABB>>(PRIMITIVES_BUFFER_ID);
            if (!primitivesBufferOpt) {
                return;
            }
            auto& primitivesBuffer = primitivesBufferOpt->get();

            vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, _createPrimitivesStage.pipeline);

            vkCmdBindDescriptorSets(
                commandBuffer,
                VK_PIPELINE_BIND_POINT_COMPUTE,
                _createPrimitivesStage.pipelineLayout,
                0,
                1,
                &_createPrimitivesStage.descriptorSets[currentFrame],
                0,
                nullptr);

            auto                              meshView = registry.view<Components::Mesh>();
            std::set<Resources::Resource::ID> meshesIds;
            for (auto&& [meshEntity, meshComponent] : meshView.each()) {
                meshesIds.insert(meshComponent.resourceId);
            }

            uint32_t meshInBufferOffset = 0;
            // For performance, we should probably do one dispatch.
            for (auto& meshId : meshesIds) {
                // push constant offset in primitives buffer

                if (!meshStorage.Contains(meshId)) {
                    continue;
                }
                auto& meshResource = meshStorage.Get<Resources::MeshResource>(meshId)->get();

                uint32_t primitiveCount = meshResource.GetIndices().size() / 3;

                createPrimitivesStageUpdateDescriptorSet(
                    vulkanResource.GetDevice(),
                    _createPrimitivesStage.descriptorSets[currentFrame],
                    commonUniformBuffer.GetBuffer(),
                    primitivesBuffer.GetBuffer(),
                    meshResource.GetIndexBuffer().GetBuffer(),
                    meshResource.GetVertexBuffer().GetBuffer());

                PrimitivesStagePushConstants pushConstants{};
                pushConstants.meshInBufferOffset = meshInBufferOffset;
                pushConstants.primitiveCount     = primitiveCount;

                vkCmdPushConstants(
                    commandBuffer, _createPrimitivesStage.pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PrimitivesStagePushConstants), &pushConstants);

                // Workgroup size is 64 for now.
                vkCmdDispatch(commandBuffer, (primitiveCount + 63) / 64, 1, 1);

                meshInBufferOffset += primitiveCount;
            }
        }
    }

} // namespace Prism::Systems::Subsystems::MeshDrawingSystem
