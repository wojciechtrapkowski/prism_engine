#include "systems/subsystems/mesh_drawing_system/gpu_custom_raytraced_geometry_drawing_subsystem.hpp"

#include "components/aabb.hpp"
#include "components/mesh.hpp"
#include "components/camera.hpp"
#include "components/transform.hpp"
#include "components/tags.hpp"
#include "components/systems_settings.hpp"

#include "resources/resource_storage.hpp"
#include "resources/mesh_resource.hpp"

#include "utils/vulkan/common.hpp"

#include <optional>
#include <stack>
#include <format>
#include <string>

#include "glm/glm.hpp"
#include "imgui_impl_vulkan.h"

#ifndef BUILD_BVH_COMP_SHADER_PATH
#error "BUILD_BVH_COMP_SHADER_PATH is not defined!"
#endif

#ifndef RAYTRACE_COMP_SHADER_PATH
#error "RAYTRACE_COMP_SHADER_PATH is not defined!"
#endif

namespace Prism::Systems::Subsystems::MeshDrawingSystem
{
    namespace
    {
        VkDescriptorPool createDescriptorPool(VkDevice device)
        {
            VkDescriptorPool descriptorPool;

            std::array<VkDescriptorPoolSize, 1> poolSizes{};
            poolSizes[0].type            = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            poolSizes[0].descriptorCount = Resources::VulkanResource::FRAMES_IN_FLIGHT;

            VkDescriptorPoolCreateInfo poolInfo{};
            poolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
            poolInfo.maxSets       = Resources::VulkanResource::FRAMES_IN_FLIGHT;
            poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
            poolInfo.pPoolSizes    = poolSizes.data();

            if (vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool) != VK_SUCCESS) {
                throw std::runtime_error("Failed to create descriptor pool!");
            }

            return descriptorPool;
        }

        VkDescriptorSetLayout createDescriptorSetLayout(VkDevice device)
        {
            VkDescriptorSetLayout descriptorSetLayout;

            VkDescriptorSetLayoutBinding uboBinding{};
            uboBinding.binding            = 0;
            uboBinding.descriptorType     = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            uboBinding.descriptorCount    = 1;
            uboBinding.stageFlags         = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
            uboBinding.pImmutableSamplers = nullptr;

            std::array<VkDescriptorSetLayoutBinding, 1> bindings = {uboBinding};

            VkDescriptorSetLayoutCreateInfo layoutInfo{};
            layoutInfo.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
            layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
            layoutInfo.pBindings    = bindings.data();

            VkDescriptorSetLayoutBindingFlagsCreateInfo bindingFlagsInfo{};
            bindingFlagsInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;

            std::array<VkDescriptorBindingFlags, 1> bindingFlags = {0};
            bindingFlagsInfo.bindingCount                        = static_cast<uint32_t>(bindingFlags.size());
            bindingFlagsInfo.pBindingFlags                       = bindingFlags.data();

            layoutInfo.pNext = &bindingFlagsInfo;

            if (vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &descriptorSetLayout) != VK_SUCCESS) {
                throw std::runtime_error("failed to create descriptor set layout");
            }

            return descriptorSetLayout;
        }

        std::vector<VkDescriptorSet> createDescriptorSets(VkDevice device, VkDescriptorPool descriptorPool, VkDescriptorSetLayout descriptorSetLayout)
        {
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

            return descriptorSets;
        }

        VkPipelineLayout createPipelineLayout(VkDevice device, VkDescriptorSetLayout descriptorSetLayout)
        {
            VkPipelineLayout           pipelineLayout;
            VkPipelineLayoutCreateInfo pipelineLayoutInfo{};

            pipelineLayoutInfo.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            pipelineLayoutInfo.setLayoutCount         = 1;
            pipelineLayoutInfo.pSetLayouts            = &descriptorSetLayout;
            pipelineLayoutInfo.pushConstantRangeCount = static_cast<uint32_t>(0);
            pipelineLayoutInfo.pPushConstantRanges    = nullptr;

            if (vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, &pipelineLayout) != VK_SUCCESS) {
                throw std::runtime_error("Failed to create pipeline layout!");
            }

            return pipelineLayout;
        }

        VkPipeline createBuildBVHComputePipeline(VkDevice device, VkPipelineLayout pipelineLayout)
        {
            // Load shader modules
            VkShaderModule buildBVHShaderModule = Utils::Vulkan::Common::loadShaderModule(device, BUILD_BVH_COMP_SHADER_PATH);

            // Shader stages
            VkPipelineShaderStageCreateInfo shaderStages[1]{};

            shaderStages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            shaderStages[0].stage  = VK_SHADER_STAGE_COMPUTE_BIT;
            shaderStages[0].module = buildBVHShaderModule;
            shaderStages[0].pName  = "main";

            VkComputePipelineCreateInfo computePipelineCreateInfo{};
            computePipelineCreateInfo.sType              = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            computePipelineCreateInfo.basePipelineHandle = VK_NULL_HANDLE;
            computePipelineCreateInfo.basePipelineIndex  = -1;
            computePipelineCreateInfo.layout             = pipelineLayout;
            computePipelineCreateInfo.stage              = shaderStages[0];

            VkPipeline pipeline{};
            if (vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &computePipelineCreateInfo, nullptr, &pipeline) != VK_SUCCESS) {
                vkDestroyShaderModule(device, buildBVHShaderModule, nullptr);
                throw std::runtime_error("vkCreateGraphicsPipelines failed");
            }

            // Cleanup shader modules
            vkDestroyShaderModule(device, buildBVHShaderModule, nullptr);

            return pipeline;
        }

        void updateDescriptorSet(VkDevice device, VkDescriptorSet descriptorSet, VkBuffer commonUniformBuffer)
        {
            VkDescriptorBufferInfo bufferInfo{};
            bufferInfo.buffer = commonUniformBuffer;
            bufferInfo.offset = 0;
            bufferInfo.range  = VK_WHOLE_SIZE;

            std::vector<VkWriteDescriptorSet> descriptorWrites = {};

            VkWriteDescriptorSet descriptorWrite{};
            descriptorWrite.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            descriptorWrite.dstSet          = descriptorSet;
            descriptorWrite.dstBinding      = 0;
            descriptorWrite.dstArrayElement = 0;
            descriptorWrite.descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            descriptorWrite.descriptorCount = 1;
            descriptorWrite.pBufferInfo     = &bufferInfo;
            descriptorWrites.push_back(descriptorWrite);

            vkUpdateDescriptorSets(device, static_cast<uint32_t>(descriptorWrites.size()), descriptorWrites.data(), 0, nullptr);
        };
    } // namespace

    GPUCustomRaytracedGeometryDrawingSubsystem::GPUCustomRaytracedGeometryDrawingSubsystem(Resources::ContextResources& contextResources) :
        _contextResources(contextResources)
    {
        auto&    vulkanResource = _contextResources.GetVulkanResource();
        VkDevice device         = vulkanResource.GetDevice();

        _descriptorPool          = createDescriptorPool(device);
        _descriptorSetLayout     = createDescriptorSetLayout(device);
        _descriptorSets          = createDescriptorSets(device, _descriptorPool, _descriptorSetLayout);
        _pipelineLayout          = createPipelineLayout(device, _descriptorSetLayout);
        _buildBVHComputePipeline = createBuildBVHComputePipeline(device, _pipelineLayout);
    };

    GPUCustomRaytracedGeometryDrawingSubsystem::~GPUCustomRaytracedGeometryDrawingSubsystem()
    {
        auto&    vulkanResource = _contextResources.GetVulkanResource();
        VkDevice device         = vulkanResource.GetDevice();

        if (_buildBVHComputePipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, _buildBVHComputePipeline, nullptr);
            _buildBVHComputePipeline = VK_NULL_HANDLE;
        }
        if (_pipelineLayout != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device, _pipelineLayout, nullptr);
            _pipelineLayout = VK_NULL_HANDLE;
        }
        if (_descriptorSetLayout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device, _descriptorSetLayout, nullptr);
            _descriptorSetLayout = VK_NULL_HANDLE;
        }
        if (_descriptorPool != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(device, _descriptorPool, nullptr);
            _descriptorPool = VK_NULL_HANDLE;
        }
    }

    void GPUCustomRaytracedGeometryDrawingSubsystem::Update(
        float deltaTime, VkCommandBuffer commandBuffer, Resources::Scene& scene, Resources::VkStagingBufferResource& stagingBuffer)
    {}

    void GPUCustomRaytracedGeometryDrawingSubsystem::Render(
        float deltaTime, VkCommandBuffer commandBuffer, Resources::Scene& scene, Resources::RenderTargetResource& renderTarget)
    {}

} // namespace Prism::Systems::Subsystems::MeshDrawingSystem