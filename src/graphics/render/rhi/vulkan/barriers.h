#pragma once

#include "common/hash.h"
#include "stl/span.h"
#include "stl/vector.h"
#include "stl/unordered_map.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace engine::vulkan {

constexpr VkAccessFlags kAllWriteAccessMask =
    VK_ACCESS_SHADER_WRITE_BIT |
    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
    VK_ACCESS_TRANSFER_WRITE_BIT |
    VK_ACCESS_HOST_WRITE_BIT |
    VK_ACCESS_MEMORY_WRITE_BIT;

constexpr VkAccessFlags kAllReadAccessMask =
    // Core Vulkan 1.0
    VK_ACCESS_INDIRECT_COMMAND_READ_BIT |
    VK_ACCESS_INDEX_READ_BIT |
    VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT |
    VK_ACCESS_UNIFORM_READ_BIT |
    VK_ACCESS_INPUT_ATTACHMENT_READ_BIT |
    VK_ACCESS_SHADER_READ_BIT |
    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
    VK_ACCESS_TRANSFER_READ_BIT |
    VK_ACCESS_HOST_READ_BIT |
    VK_ACCESS_MEMORY_READ_BIT |
    // Extensions
    VK_ACCESS_COLOR_ATTACHMENT_READ_NONCOHERENT_BIT_EXT |
    VK_ACCESS_CONDITIONAL_RENDERING_READ_BIT_EXT |
    VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR |
    VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR |
    VK_ACCESS_FRAGMENT_DENSITY_MAP_READ_BIT_EXT |
    VK_ACCESS_COMMAND_PREPROCESS_READ_BIT_EXT |
    VK_ACCESS_TRANSFORM_FEEDBACK_COUNTER_READ_BIT_EXT;

class PipelineBarriers {
    struct Barriers {
        stl::vector<VkBufferMemoryBarrier> bufferBarriers;
        stl::vector<VkImageMemoryBarrier> imageBarriers;
    };

    struct BarrierStage {
        VkPipelineStageFlags srcStageMask = VkPipelineStageFlagBits::VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        VkPipelineStageFlags dstStageMask = VkPipelineStageFlagBits::VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
        VkDependencyFlags dependencyFlags = VkDependencyFlagBits::VK_DEPENDENCY_BY_REGION_BIT;
        size_t hashValue = 0u;

        BarrierStage(VkPipelineStageFlags srcStageMask, 
            VkPipelineStageFlags dstStageMask, 
            VkDependencyFlags dependencyFlags = VkDependencyFlagBits::VK_DEPENDENCY_BY_REGION_BIT) :
            srcStageMask(srcStageMask),
            dstStageMask(dstStageMask),
            dependencyFlags(dependencyFlags),
            hashValue(hash::hash_combine(srcStageMask, dstStageMask, dependencyFlags)) {}

        inline bool operator == (const BarrierStage & other) const noexcept = default;
            
        inline size_t hash() const noexcept {
            return hashValue;
        }
    };

    using BarriersMap = stl::unordered_map<BarrierStage, Barriers, 
                                            hash::Hasher<BarrierStage>, std::equal_to<>>;

public:
    void insertBufferBarrier(VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage, VkDependencyFlags flags, VkBufferMemoryBarrier barrier);
    void insertImageBarrier(VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage, VkDependencyFlags flags, VkImageMemoryBarrier barrier);

    void flush(VkCommandBuffer commandBuffer);
    void reset();

private:
    BarriersMap _barriers;
    
};

}