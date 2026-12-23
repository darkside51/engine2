#include "pipeline.h"
#include "device.h"
#include "physical_device.h"
#include "instance.h"

#include "vk_types.h"

#include "log/log.h"

namespace engine::vulkan {

    VkPipelineViewportStateCreateInfo pipelineViewportStateInfo(uint32_t viewportCount, uint32_t scissorCount) noexcept {
        return {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .viewportCount = viewportCount,
            .pViewports = nullptr,
            .scissorCount = scissorCount,
            .pScissors = nullptr
        };
    }

    VkPipelineDynamicStateCreateInfo pipelineDynamicStateInfo(
        const stl::pair<stl::array<VkDynamicState, rhi::kDynamicStatesCount>, uint8_t> & statesArray) noexcept {
        return {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .dynamicStateCount = statesArray.second,
            .pDynamicStates = statesArray.first.data()
        };
    }

    VkPipelineMultisampleStateCreateInfo pipelineMultisampleStateInfo() noexcept {
        // todo: setup this
        return {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
            .sampleShadingEnable = false,
            .minSampleShading = 0.0f,
            .pSampleMask = nullptr,
            .alphaToCoverageEnable = false,
            .alphaToOneEnable = false
        };
    }

    VkPipelineRasterizationStateCreateInfo pipelineRasterizationStateInfo(
        rhi::PolygonMode polygonMode, 
        rhi::CullMode cullmode, 
        rhi::FrontFace frontFace,
        bool depthBiasEnable,
        float depthBiasFactor,
        float depthBiasSlopeFactor,
        float depthBiasClamp,
        float lineWidth
    ) noexcept {
        return {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .depthClampEnable = false,
            .rasterizerDiscardEnable = false,
            .polygonMode = utils::convert2vk(polygonMode),
            .cullMode = utils::convert2vk(cullmode),
            .frontFace = utils::convert2vk(frontFace),
            .depthBiasEnable = depthBiasEnable,
            .depthBiasConstantFactor = depthBiasFactor,
            .depthBiasClamp = depthBiasClamp,
            .depthBiasSlopeFactor = depthBiasSlopeFactor,
            .lineWidth = lineWidth
        };
    }

    VkPipelineInputAssemblyStateCreateInfo pipelineInputAssemblyStateInfo(rhi::PrimitiveTopology topology, bool restartEnabled) noexcept {
        return {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .topology = utils::convert2vk(topology),
            .primitiveRestartEnable = restartEnabled,
        };
    }

    VkPipelineDepthStencilStateCreateInfo pipelineDepthStencilStateInfo(const rhi::DepthState & depth, const rhi::StencilState & stencil) noexcept {
        return {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .depthTestEnable = depth.depthTestEnable,
            .depthWriteEnable = depth.depthWriteEnable,
            .depthCompareOp = utils::convert2vk(depth.depthCompareOp),
            .depthBoundsTestEnable = depth.depthBoundsTestEnable,
            .stencilTestEnable = stencil.stencilTestEnable,
            .front = utils::convert2vk(stencil.front),
            .back = utils::convert2vk(stencil.back),
            .minDepthBounds = depth.minDepthBounds,
            .maxDepthBounds = depth.maxDepthBounds
        };
    }

    VkPipelineColorBlendStateCreateInfo pipelineColorBlendStateCreateInfo(
        stl::span<const VkPipelineColorBlendAttachmentState> blendStates) noexcept {
            return {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
                .pNext = nullptr,
                .flags = 0,
                .logicOpEnable = false,
                .logicOp = VK_LOGIC_OP_CLEAR,
                .attachmentCount = static_cast<uint32_t>(blendStates.size()),
                .pAttachments = blendStates.data(),
                .blendConstants = {0.0f, 0.0f, 0.0f, 0.0f}
            };
        }

        VkPipelineTessellationStateCreateInfo pipelineTessellationStateInfo(uint32_t patchControlPoints) noexcept {
            return {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO,
                .pNext = nullptr,
                .flags = 0,
                .patchControlPoints = patchControlPoints
            };
        }

        VkPipelineVertexInputStateCreateInfo pipelineVertexInputStateInfo(
            stl::span<const VkVertexInputBindingDescription> inputBindings,
            stl::span<const VkVertexInputAttributeDescription> attributes
        ) noexcept {

            // can used dinamyc with command if has extensions or vulkan 1.3 :
            
            // // Provided by VK_EXT_shader_object, VK_EXT_vertex_input_dynamic_state
            // typedef struct VkVertexInputBindingDescription2EXT {
            //     VkStructureType      sType;
            //     void*                pNext;
            //     uint32_t             binding;
            //     uint32_t             stride;
            //     VkVertexInputRate    inputRate;
            //     uint32_t             divisor;
            // } VkVertexInputBindingDescription2EXT;


            // Provided by VK_EXT_shader_object, VK_EXT_vertex_input_dynamic_state
            // typedef struct VkVertexInputAttributeDescription2EXT {
            //     VkStructureType    sType;
            //     void*              pNext;
            //     uint32_t           location;
            //     uint32_t           binding;
            //     VkFormat           format;
            //     uint32_t           offset;
            // } VkVertexInputAttributeDescription2EXT;

            // Provided by VK_EXT_shader_object, VK_EXT_vertex_input_dynamic_state
            // void vkCmdSetVertexInputEXT(
            //     VkCommandBuffer                             commandBuffer,
            //     uint32_t                                    vertexBindingDescriptionCount,
            //     const VkVertexInputBindingDescription2EXT*  pVertexBindingDescriptions,
            //     uint32_t                                    vertexAttributeDescriptionCount,
            //     const VkVertexInputAttributeDescription2EXT* pVertexAttributeDescriptions);

            return {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
                .pNext = nullptr,
                .flags = 0,
                .vertexBindingDescriptionCount = static_cast<uint32_t>(inputBindings.size()),
                .pVertexBindingDescriptions = inputBindings.data(),
                .vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size()),
                .pVertexAttributeDescriptions = attributes.data()
            };
        }

        VkComputePipelineCreateInfo computePipelineCreateInfo(
            const GpuProgram & program,
            VkPipeline basePipelineHandle,
            int32_t basePipelineIndex
        ) noexcept {
            return {
                .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
                .pNext = nullptr,
                .flags = 0,
                .stage = program.stages()[0],
                .layout = program.pipelineLayout(),
                .basePipelineHandle = basePipelineHandle,
                .basePipelineIndex = basePipelineIndex
            };
        }

        VkGraphicsPipelineCreateInfo graphicsPipelineCreateInfo(
            const GpuProgram & program, 
            const VkPipelineVertexInputStateCreateInfo * vertexInputState,
            const VkPipelineInputAssemblyStateCreateInfo * inputAssemblyState,
            const VkPipelineTessellationStateCreateInfo * tessellationState,
            const VkPipelineViewportStateCreateInfo * viewportState,
            const VkPipelineRasterizationStateCreateInfo * rasterizationState,
            const VkPipelineMultisampleStateCreateInfo * multisampleState,
            const VkPipelineDepthStencilStateCreateInfo * depthStencilState,
            const VkPipelineColorBlendStateCreateInfo * colorBlendState,
            const VkPipelineDynamicStateCreateInfo * dynamicState,
            VkRenderPass renderPass,
            uint32_t subpass,
            VkPipeline basePipelineHandle,
            int32_t basePipelineIndex
        ) noexcept {
            auto const stages = program.stages();
            return {
                .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
                .pNext = nullptr,
                .flags = 0,
                .stageCount = static_cast<uint32_t>(stages.size()),
                .pStages = stages.data(),
                .pVertexInputState = vertexInputState,
                .pInputAssemblyState = inputAssemblyState,
                .pTessellationState = tessellationState,
                .pViewportState = viewportState,
                .pRasterizationState = rasterizationState,
                .pMultisampleState = multisampleState,
                .pDepthStencilState = depthStencilState,
                .pColorBlendState = colorBlendState,
                .pDynamicState = dynamicState,
                .layout = program.pipelineLayout(),
                .renderPass = renderPass,
                .subpass = subpass,
                .basePipelineHandle = basePipelineHandle,
                .basePipelineIndex = basePipelineIndex
            };
        }

        ///////
        GraphicsPipelineInfo & GraphicsPipelineInfo::viewportStateInfo(uint32_t viewportCount, uint32_t scissorCount) noexcept {
            _viewportState = pipelineViewportStateInfo(viewportCount, scissorCount);
            return *this;
        }

        GraphicsPipelineInfo & GraphicsPipelineInfo::dynamicStateInfo(rhi::DynamicState states) noexcept {
            _statesArray = utils::convert2vk(states);
            _dynamicState = pipelineDynamicStateInfo(_statesArray);
            return *this;
        }

        GraphicsPipelineInfo & GraphicsPipelineInfo::multisampleStateInfo() noexcept {
            _multisampleState = pipelineMultisampleStateInfo();
            return *this;
        }

        GraphicsPipelineInfo & GraphicsPipelineInfo::rasterizationStateInfo(
            rhi::PolygonMode polygonMode, 
            rhi::CullMode cullmode, 
            rhi::FrontFace frontFace,
            bool depthBiasEnable,
            float depthBiasFactor,
            float depthBiasSlopeFactor,
            float depthBiasClamp,
            float linewidth) noexcept {
            _rasterizationState = pipelineRasterizationStateInfo(
                polygonMode, cullmode, frontFace,
                depthBiasEnable, depthBiasFactor,
                depthBiasSlopeFactor, depthBiasClamp,
                linewidth
            );
            return *this;
        }

        GraphicsPipelineInfo & GraphicsPipelineInfo::inputAssemblyStateInfo(rhi::PrimitiveTopology topology,
            bool restartEnabled) noexcept {
            _inputAssemblyState = pipelineInputAssemblyStateInfo(topology, restartEnabled);
            return *this;
        }

        GraphicsPipelineInfo & GraphicsPipelineInfo::depthStencilStateInfo(const rhi::DepthState & depth, 
            const rhi::StencilState & stencil) noexcept {
            _depthStencilState = pipelineDepthStencilStateInfo(depth, stencil);
            return *this;
        }

        GraphicsPipelineInfo & GraphicsPipelineInfo::tessellationStateInfo(uint32_t patchControlPoints) noexcept {
            _tessellationState = pipelineTessellationStateInfo(patchControlPoints);
            return *this;
        }

        GraphicsPipelineInfo & GraphicsPipelineInfo::colorBlendStateCreateInfo(
            stl::span<const rhi::EncodedBlendMode> blendModes) noexcept {
                _blendAttachmentState.resize(blendModes.size());
                auto view = _blendAttachmentState.view();
                size_t i = 0u;
                for (const auto blendValue : blendModes) {
                    view[i++] = utils::convert2vk(rhi::BlendMode{blendValue});
                }
  
            _colorBlendState = pipelineColorBlendStateCreateInfo(view);

            return *this; 
        }

        GraphicsPipelineInfo & GraphicsPipelineInfo::vertexInputStateInfo(
            stl::span<const rhi::VertexInputBinding> inputBindings,
            stl::span<const rhi::VertexInputAttribute> attributes
            ) noexcept {
            _vertexBindings = utils::convert2vk<decltype(_vertexBindings)::maxArrayCount()>(inputBindings);
            _vertexAttributes = utils::convert2vk<decltype(_vertexAttributes)::maxArrayCount()>(attributes);
            _vertexInputState = vulkan::pipelineVertexInputStateInfo(_vertexBindings.view(), _vertexAttributes.view());
            return *this;
        }

        GraphicsPipelineInfo::GraphicsPipelineInfo(const rhi::GraphicsPipelineStatesInfo & info) {
            viewportStateInfo(info.viewportState.viewportCount, info.viewportState.scissorCount);
            dynamicStateInfo(info.dynamicStates);
            rasterizationStateInfo(
                info.rasterisationState.polygonMode, 
                info.rasterisationState.cullmode, 
                info.rasterisationState.frontFace,
                info.rasterisationState.depthBiasEnable,
                info.rasterisationState.depthBiasFactor,
                info.rasterisationState.depthBiasSlopeFactor,
                info.rasterisationState.depthBiasClamp,
                info.rasterisationState.lineWidth
            );
            multisampleStateInfo();
            inputAssemblyStateInfo(info.inputAssemblyState.topology, info.inputAssemblyState.restartEnabled);
            depthStencilStateInfo(info.depthStencilState.depth, info.depthStencilState.stencil);
            tessellationStateInfo(info.tessellationState.patchControlPoints);
            colorBlendStateCreateInfo(info.blendModes);
            vertexInputStateInfo(info.vertexInputState.inputBindings, info.vertexInputState.attributes);
        }

        VkGraphicsPipelineCreateInfo GraphicsPipelineInfo::create(
            const GpuProgram & program, 
            VkRenderPass renderPass,
            uint32_t subpass,
            VkPipeline basePipelineHandle,
            int32_t basePipelineIndex) const noexcept {
                return graphicsPipelineCreateInfo(
                    program,
                    &_vertexInputState,
                    &_inputAssemblyState,
                    &_tessellationState,
                    &_viewportState,
                    &_rasterizationState,
                    &_multisampleState,
                    &_depthStencilState,
                    &_colorBlendState,
                    &_dynamicState,
                    renderPass,
                    subpass,
                    basePipelineHandle,
                    basePipelineIndex
                );
            }

        ///////
        void Pipeline::assignResourceStages() {
            size_t i = 0u;
            auto setsView = _program->setsView();
            resourceStages.reserve(setsView.size());
            for (const auto & [setLayout, id] : setsView) {
                assert(i == id);
                auto & setStages = resourceStages.emplace_back();
                setStages.resize(setLayout.layouts.size());
                for (const auto & l : setLayout.layouts.view()) {
                    assert(l.binding < setStages.size());
                    setStages[l.binding] = l.shaderStages;
                }
                ++i;
            }
        }

        Pipeline::Pipeline(Device & device, const GpuProgram & program, const VkComputePipelineCreateInfo & info) : 
            rhi::runtime::Pipeline{rhi::PipelineBindPoint::eCompute},
            layout(info.layout),
            _device(&device), 
            _program(&program) {
            auto const allocationCallbacks = device.gpu().getInstance().getAllocationCallbacks();
            if (auto result = vkCreateComputePipelines(device(), device.pipelineCache(), 1, &info, allocationCallbacks, &pipeline); 
                result != VK_SUCCESS) {
                LOG_E("vulkan error : compute pipeline create no success!");
            }

            assignResourceStages();
            LOG_I("vulkan: compute pipeline created");
        }

        Pipeline::Pipeline(Device & device, const GpuProgram & program, const VkGraphicsPipelineCreateInfo & info) :
            rhi::runtime::Pipeline{rhi::PipelineBindPoint::eGraphics},
            layout(info.layout),
            _device(&device), 
            _program(&program) {
            auto const allocationCallbacks = device.gpu().getInstance().getAllocationCallbacks();
            if (auto result = vkCreateGraphicsPipelines(device(), device.pipelineCache(), 1, &info, allocationCallbacks, &pipeline); 
                result != VK_SUCCESS) {
                LOG_E("vulkan error : graphics pipeline create no success!");
                return;
            }

            assignResourceStages();
            LOG_I("vulkan: graphics pipeline created");
        }

        Pipeline::~Pipeline() {
            if (_device && pipeline) {
                auto const allocationCallbacks = _device->gpu().getInstance().getAllocationCallbacks();
                vkDestroyPipeline((*_device)(), pipeline, allocationCallbacks);
                LOG_I("vulkan: pipeline destroyed");
            }
        }

        const rhi::shaders::BindingSetLayout * Pipeline::getLayout(uint8_t setId) const noexcept {
            return _program->getLayout(setId);
        }
}