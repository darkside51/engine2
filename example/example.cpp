#include "example.h"

#include "engine/src/threads/executor.h"
#include "engine/src/threads/worker.h"
#include "engine/src/file/common_file_system.h"
#include "engine/src/common/random.h"
#include "engine/src/graphics/render/rhi/vulkan/runtime.h"
#include "engine/src/graphics/render/rhi/common/command_list.h"
#include "engine/src/graphics/render/rhi/common/pipeline.h"

#include "engine/src/graphics/render/staging_buffer.h"

#include "engine/src/math/math.h"
#include "engine/src/math/geometry.h"

#include "engine/src/graphics/scene/camera_controller.h"

#include "engine/src/graphics/common/render_pass_manager.h"
#include "engine/src/graphics/common/pipelines_manager.h"
#include "engine/src/graphics/texture/texture_data_loader.h"
#include "engine/src/graphics/texture/texture_manager.h"
#include "engine/src/graphics/mesh/gltf_loader.h"
#include "engine/src/graphics/mesh/mesh_data.h"

#include "engine/src/utils/parsers/renderpass_json_parser.h"
#include "engine/src/utils/parsers/graphics_pipeline_json_parser.h"

#include "engine/src/common/type_id.h"
#include "engine/src/graphics/scene/node.h"
#include "engine/src/graphics/scene/scene.h"
#include "engine/src/graphics/scene/transform.h"

#include "engine/src/graphics/common/graphics_service.h"
#include "engine/src/graphics/common/draw_helper.h"
#include "engine/src/graphics/texture/atlas.h"
#include "engine/src/graphics/scene/animation/texture/frame_sequence_animation.h"
#include "engine/src/graphics/scene/animation/mesh/skeletal_animation.h"
#include "engine/src/graphics/scene/animation_manager.h"
#include "engine/src/graphics/scene/scene_helper.h"
#include "engine/src/graphics/mesh/model_manager.h"
#include "engine/src/graphics/common/material.h"
#include "engine/src/graphics/common/background_command_context.h"
#include "engine/src/graphics/render/features/cascade_shadow_map.h"
#include "engine/src/graphics/render/features/ssao.h"
#include "engine/src/graphics/render/features/color_picker.h"

#include "engine/src/graphics/utils/image_processing.h"

#include "engine/src/network/network.h"

#include "engine/src/stl/helper.h"

#include "engine/src/stl/span.h"
#include "engine/src/stl/vector.h"
#include "engine/src/stl/unordered_map.h"

#include "engine/src/common/flags.h"

#include "engine/src/threads/snapshots.h"

#include "map/tile_id.h"
#include "map/geography.h"
#include "map/vector_tile_parser.h"

#include "game_map/map_tile.h"

#include "graphics/ui/utils/texture_viewer.h"

#include "ecs/archetype.h"
#include "ecs/chunk.h"
#include "ecs/commands.h"
#include "ecs/global.h"
#include "ecs/mask.h"
#include "ecs/meta.h"

#include <imgui.h>

#include <deque>
#include <optional>

// https://www.saschawillems.de/blog/2018/07/19/vulkan-input-attachments-and-sub-passes/
// https://docs.vulkan.org/samples/latest/samples/api/timestamp_queries/README.html
// https://nikitablack.github.io/post/how_to_use_vulkan_timestamp_queries/

namespace example {
    constexpr uint8_t kDepthFormatTargetBits = 32u;

    uint8_t gScreenRenderPass = 0u;
    uint8_t gSceneRenderPass = 0u;
    uint8_t gGbufferRenderPass = 0u;
    uint8_t gBlurRenderPass = 0u;

    constexpr uint8_t kImguiProgram = 0u;
    constexpr uint8_t kPostEffectProgram = 1u;
    constexpr uint8_t kDebugProgram = 2u;
    constexpr uint8_t kSpritesProgram = 3u;
    constexpr uint8_t kMeshProgram = 4u;
    // constexpr uint8_t kMeshSkeletalInstancedProgram = 5u;
    constexpr uint8_t kMeshInstancedProgram = 5u;
    constexpr uint8_t kComputeProgram = 6u;
    constexpr uint8_t kMeshAfterComputeProgram = 7u;
    constexpr uint8_t kSsaoProgram = 8u;
    constexpr uint8_t kEmissiveBlurProgram = 9u;
    constexpr uint8_t kMeshShadowProgram = 10u;
    constexpr uint8_t kMeshAfterComputeShadowProgram = 11u;

    constexpr uint8_t kMeshInstancedProgramNoPbr = 12u;
    constexpr uint8_t kMeshAfterComputeProgramNoPbr = 13u;

    constexpr uint8_t kMeshColorIdProgram = 18u;
    constexpr uint8_t kMeshAfterComputeColorIdProgram = 19u;

    constexpr uint8_t kPostEffectPipeline = 0u;
    constexpr uint8_t kSsaoPipeline = 1u;
    constexpr uint8_t kEmissiveBlurPipeline = 2u;

    constexpr uint8_t kMapBuildingsPipeline = 3u;
    constexpr uint8_t kMapAreaPipeline = 4u;
    constexpr uint8_t kMapBuildingsShadowsPipeline = 5u;

    constexpr uint8_t kSpritesProgram2 = 14u;
    constexpr uint8_t kMapBuildingsProgram = 15u;
    constexpr uint8_t kMapBuildingsShadowsProgram = 16u;
    constexpr uint8_t kMapPolygonsProgram = 17u;

    constexpr uint8_t kTerrainTileProgram = 20u;
    constexpr uint8_t kTerrainTileComputeProgram = 21u;
    constexpr uint8_t kTerrainTileComputeNormalsProgram = 22u;
    constexpr uint8_t kTerrainTilePipeline = 6u;
    constexpr uint8_t kTerrainTileComputePipeline = 7u;

    constexpr uint8_t kSsaoKernelSize = 32u;
    constexpr uint8_t kSsaoNoiseDim = 4u;

    threads::SnapshotManager<engine::scene::GraphicsParams> snaphots;

    engine::graphics::DrawHelper drawHelper;
    
    engine::FileManager fileManager;
    engine::graphics::MaterialManager materialManager;
    engine::scene::AnimationManager animationManager;
    std::optional<engine::graphics::RenderPassManager> renderPassManager;
    std::optional<engine::graphics::PipelinesManager> pipelinesManager;
    std::optional<engine::graphics::ModelManager> modelManager;
    std::optional<engine::graphics::TextureManager> textureManager;
    std::optional<engine::graphics::GraphicsService> graphicsService{};
    std::optional<engine::scene::Scene> scene{};

    // engine::vec2f kNearFarPlane = {0.001f, 100.0f}; // common depth
    // engine::vec2f kNearFarPlane = {50.0f, 0.01f}; // reverse depth
    engine::vec2f kNearFarPlane = {300.0f, 0.01f}; // reverse depth
    engine::scene::Camera camera;
    engine::scene::SphereCameraController controller{camera};
    engine::scene::Node * sceneWorldRoot = nullptr;
    engine::scene::Node * swordNode = nullptr;
    engine::scene::Node * underCursorNode = nullptr;
    engine::scene::Node * testDummyNode = nullptr;

    engine::stl::vector<engine::scene::AttachmentObject*> shadowObjects(1024u);
    engine::stl::vector<engine::scene::AttachmentObject*> objects(1024u);
    engine::stl::unordered_map<uint32_t, engine::scene::Node*> selectableNodes;

    std::unique_ptr<engine::graphics::CascadeShadowMap> shadowMap = nullptr;
    std::unique_ptr<engine::graphics::InflightBuffer> shadowMapUniformBuffer = nullptr;
    struct ShadowMapUniforms {
        engine::stl::array<engine::mat4f, 2u> cascades;
        engine::mat4f invViewMatrix;
        engine::vec4f splits;
        engine::vec4f texelSizes;
        engine::vec4f options;
    };

    engine::graphics::Ssao ssao;

    std::unique_ptr<engine::graphics::ColorPicker> colorPicker = nullptr;
    uint32_t gColorId = 0u;

    //
    engine::rhi::runtime::ImagePtr interriorCubeMapImage = nullptr;

    // options
    bool showTextureViewer = false;
    bool showOptions = false;

    engine::TextureViewer textureViewer;
    
    enum class DebugShow : uint8_t {
        eCommon = 0u,
        eSsao = 1u,
        eAlbedo = 2u,
        eEmissive = 3u,
        eMetallicRoughness = 4u,
        eWorldPos = 5u,
        eNormal = 6u,
        eShadowCascade0 = 7u,
        eShadowCascade1 = 8u,
        eDebugCascades = 9u
    };

    float sceneAnimationSpeed = 1.0f;
    float ssaoEnable = 1.0f;
    bool ssaoBlur = true;
    bool showBboxes = false;
    DebugShow debugShow = DebugShow::eCommon;
    float ssaoRadius = 0.067f;
    float ssaoBias = 0.001f;
    float ssaoRangeDepth = 10.0f;
    enum class SsaoRangeMethod : uint8_t {
        eSmoothstep = 0u,
        eClamp = 1u
    };
    SsaoRangeMethod ssaoRangeMethod = SsaoRangeMethod::eSmoothstep;

    bool emissiveBlur = true;
    float emissiveBlurScale = 1.25f;
    float emissiveBlurStrength = 2.0f;
    float emissiveBloomThreshold = 0.15f;
    int emissiveBlurSteps = 2;

    float vignetteExtent = 0.1f;

    uint32_t clearColor = 0xcd'cd'cd'ffu;
    engine::vec4f ambientColor = {1.0f, 1.0f, 1.0f, 0.35f};
    engine::vec4f directionalLightColor = {1.0f, 1.0f, 1.0f, 1.600f};
    engine::vec3f lightDir = {0.26f, 0.15f, -0.75f};
    engine::vec4f shadowsOptions = {0.0f, 0.0f, 0.0f, 0.0f};
    bool lightDirty = true;
    float saturation = 1.0f;

    engine::network::HttpNetworkService curlNetworkService;

    struct MapPolygonGeometry {
        engine::rhi::runtime::BufferPtr positions;
        engine::rhi::runtime::BufferPtr colors;
        engine::rhi::runtime::BufferPtr indices;
        uint8_t renderPassMask = 1u << static_cast<uint8_t>(engine::scene::RenderPass::eCommon);
    };

    struct MapPolygonGeometrySceneAttachment : public engine::scene::AttachmentImpl {
        std::vector<MapPolygonGeometry> geometry;
    };

    MapPolygonGeometrySceneAttachment g_mapGeometry;
    engine::rhi::runtime::Pipeline* g_mapGeometryCommonPipeline;
    engine::rhi::runtime::Pipeline* g_mapGeometryCommonAreaPipeline;
    engine::rhi::runtime::Pipeline* g_mapGeometryShadowPipeline;

    class TileGeometryRenderer : public engine::scene::ICustomSceneDelegate {
        float _extent = 8192.0f;
        engine::stl::array<const engine::graphics::ImageHandler*, 2u> _images;

    public:
        using object_type = MapPolygonGeometrySceneAttachment;

        void setExtent(float extent) noexcept {
            _extent = extent;
        }

        void setImage(const engine::graphics::ImageHandler* img, uint8_t slot) noexcept {
            _images[slot] = img;
        }

        void draw(engine::scene::AttachmentsIterator begin, engine::scene::AttachmentsIterator end, 
            const engine::scene::Scene & scene, const engine::scene::ViewParams & viewParams, engine::scene::RenderPass pass, 
            engine::rhi::runtime::CommandList & commandList, uint8_t frame) override {
            for (auto it = begin; it != end; ++it) { // dirty!!!
                const auto & object = *static_cast<const engine::scene::CustomSceneObject*>(*it);
                draw(object, scene, viewParams, pass, object.node->getWorldTransform(), commandList, frame);
            }
        }
        
        void draw(
            const engine::scene::CustomSceneObject & object, const engine::scene::Scene & scene, const engine::scene::ViewParams & viewParams, 
            engine::scene::RenderPass pass, const engine::mat4f & worldTransform, 
            engine::rhi::runtime::CommandList & commandList, uint8_t frameId
        ) const {
            struct TileUniform {
                engine::mat4f worldTransform;
                float extent;
            };

            TileUniform uniform {
                worldTransform,
                _extent
            };

            auto const sceneViewParamBufferOffset = scene.getCurrentViewParamsBufferOffset();
            const auto & mapGeometry = static_cast<const MapPolygonGeometrySceneAttachment&>(object.getImpl());
            const auto & geometry = mapGeometry.geometry;
            switch (pass) {
                case engine::scene::RenderPass::eCommon:
                {
                    engine::rhi::SamplerValue sampler{};
                    sampler.info.minFilter = engine::rhi::FilterMode::eNearest;
                    sampler.info.magFilter = engine::rhi::FilterMode::eNearest;
                    sampler.info.mipMapFilter = engine::rhi::FilterMode::eLinear;
                    sampler.info.addressModeU = engine::rhi::SamplerAddressMode::eClamp_To_Border;
                    sampler.info.addressModeV = engine::rhi::SamplerAddressMode::eClamp_To_Border;
                    sampler.info.addressModeW = engine::rhi::SamplerAddressMode::eClamp_To_Border;
                    
                    for (const auto & g : geometry) {
                        engine::rhi::runtime::Pipeline * pipeline = nullptr;
                        if (g.renderPassMask & (1u << static_cast<uint8_t>(engine::scene::RenderPass::eShadow))) {
                            pipeline = g_mapGeometryCommonPipeline;
                        } else {
                            pipeline = g_mapGeometryCommonAreaPipeline;
                        }

                        if (commandList.bindPipeline(*pipeline)) {
                            commandList.pushConstants(
                                engine::rhi::shaders::Stages::eVertex, 
                                0u, sizeof(TileUniform), &uniform
                            );
                            commandList.bindBuffer(engine::rhi::shaders::Stages::eVertex | engine::rhi::shaders::Stages::eFragment, 0u, scene.getViewParamsUniformBuffer(frameId), 0u, sceneViewParamBufferOffset);
                            commandList.bindImage(engine::rhi::shaders::Stages::eFragment, 1u, _images[0u]->image, sampler, 0u);
                            commandList.bindImage(engine::rhi::shaders::Stages::eFragment, 2u, _images[1u]->image, sampler, 0u, 
                                engine::rhi::ImageAspectFlags::eColor, engine::rhi::ImageViewType::eType_Cube);
                        }

                        commandList.bindVertexBuffer(0u, g.positions);
                        commandList.bindVertexBuffer(1u, g.colors);
                        commandList.bindIndexBuffer(g.indices, 0u, engine::rhi::IndexType::eU32);
                        commandList.drawIndexed(g.indices->sizeInBytes() / sizeof(uint32_t));
                    }
                }
                break;
                case engine::scene::RenderPass::eShadow:
                {
                    commandList.bindPipeline(*g_mapGeometryShadowPipeline);
                    commandList.bindBuffer(engine::rhi::shaders::Stages::eVertex, 0u, scene.getViewParamsUniformBuffer(frameId), 0u, sceneViewParamBufferOffset);
                    commandList.pushConstants(engine::rhi::shaders::Stages::eVertex, 0u, sizeof(TileUniform), &uniform);

                    for (const auto & g : geometry) {
                        if (g.renderPassMask & (1u << static_cast<uint8_t>(engine::scene::RenderPass::eShadow))) {
                            commandList.bindVertexBuffer(0u, g.positions);
                            commandList.bindIndexBuffer(g.indices, 0u, engine::rhi::IndexType::eU32);
                            commandList.drawIndexed(g.indices->sizeInBytes() / sizeof(uint32_t), 2u);
                        }
                    }
                }
                break;
                default: 
                break;
            }
        }
    };

    TileGeometryRenderer gTileGeometryRenderer;
    g_map::TerrainTileRenderer gTerrainTileRenderer;
    g_map::TerrainTile terrainTile(4u, 31u);
    uint8_t gTerrainPipeline;
    uint8_t gTerrainComputePipeline;
    uint8_t gTerrainComputeNormalsPipeline;

    g_map::TerrainSceneDelegate terrainSceneDelegate{};
    std::optional<g_map::Terrain> terrain{};

    void optionsWindow(threads::ExecutionContext * mainThread) {
        ImGui::SetNextWindowSize(ImVec2(540, 840), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("options", &showOptions, 0)) {
            // early out if the window is collapsed, as an optimization.
            ImGui::End();
            return;
        }

        if (mainThread) {
            if (ImGui::Button("reset camera")) {
                mainThread->emplaceTask(threads::WorkerTask{
                        []() noexcept {
                            controller.setDistance(10.0f);
                            controller.setPosition({0.0f, 0.0f, 0.0f});
                        }
                    }
                );
            }
        }

        static float color[3u] = {
            static_cast<float>(0xffu & (clearColor >> 24u)) / 255.0f, 
            static_cast<float>(0xffu & (clearColor >> 16u)) / 255.0f,
            static_cast<float>(0xffu & (clearColor >> 8u)) / 255.0f
        };
        if (ImGui::ColorEdit3("clear color", &color[0u])) {
            clearColor = static_cast<uint32_t>(color[0u] * 255u) << 24u | 
                         static_cast<uint32_t>(color[1u] * 255u) << 16u |
                         static_cast<uint32_t>(color[2u] * 255u) << 8u | 
                         255u;
        }
        ImGui::NewLine();

        bool enableSsao = ssaoEnable > 0.0f;
        ImGui::Checkbox("ssao", &enableSsao);
        ImGui::SameLine();
        ImGui::Checkbox("blur", &ssaoBlur);
        ImGui::SameLine();
        ImGui::Checkbox("bboxes", &showBboxes);
        ssaoEnable = enableSsao ? (ssaoBlur ? 3.0f : 1.0f) : 0.0f;
        ImGui::DragFloat("ssao radius", &ssaoRadius, 0.001f, 0.0f, 1.0f);
        ImGui::DragFloat("ssao bias", &ssaoBias, 0.001f, 0.0f, 1.0f);
        ImGui::DragFloat("ssao range depth", &ssaoRangeDepth, 0.05f, 0.0f, 100.0f);
        ImGui::Text("range method:");
        static int ssaoRange = 0;
        if (ImGui::RadioButton("smoothstep", ssaoRangeMethod == SsaoRangeMethod::eSmoothstep)) { 
            ssaoRangeMethod = SsaoRangeMethod::eSmoothstep; 
         }
        if (ImGui::RadioButton("clamp", ssaoRangeMethod == SsaoRangeMethod::eClamp)) { 
            ssaoRangeMethod = SsaoRangeMethod::eClamp;
        }
        
        ImGui::NewLine();
        ImGui::Checkbox("bloom emissive", &emissiveBlur);
        ImGui::DragInt("bloom steps", &emissiveBlurSteps, 1, 0, 8);
        ImGui::DragFloat("bloom radius", &emissiveBlurScale, 0.1f, 0.0f, 20.0f);
        ImGui::DragFloat("bloom intensity", &emissiveBlurStrength, 0.1f, 0.0f, 100.0f);
        ImGui::DragFloat("bloom threshold", &emissiveBloomThreshold, 0.01f, 0.0f, 2.0f);
        
        ImGui::NewLine();
        if (ImGui::DragFloat3("light direction", &lightDir[0u], 0.005f, -1.0f, 1.0f)) {
            //lightDir.z = std::min(lightDir.z, -0.01f);
            lightDirty = true;
        }
        
        ImGui::ColorEdit3("ambient color", &ambientColor[0u]);
        ImGui::DragFloat("ambient factor", &ambientColor[3u], 0.01f, 0.0f, 100.0f);
        ImGui::ColorEdit3("directional light color", &directionalLightColor[0u]);
        ImGui::DragFloat("directional light factor", &directionalLightColor[3u], 0.01f, 0.0f, 100.0f);
        if (ImGui::DragFloat("shadow factor", &shadowsOptions[0u], 0.01f, 0.0f, 1.0f)) {
            lightDirty = true;
        }
        
        ImGui::NewLine();
        ImGui::DragFloat("saturation", &saturation, 0.01f, 0.0f, 10.0f);
        ImGui::DragFloat("vignette", &vignetteExtent, 0.01f, 0.0f, 1.0f);

        ImGui::NewLine();
        if(ImGui::DragFloat("animation speed", &sceneAnimationSpeed, 0.01f, -4.0f, 4.0f)) {
            if (scene.has_value()) {
                scene->setAnimationSpeed(sceneAnimationSpeed);
            }
        }

        ImGui::NewLine();
        if (ImGui::RadioButton("composite", debugShow == DebugShow::eCommon)) { 
            debugShow = DebugShow::eCommon;
         }
        if (ImGui::RadioButton("ambient occlusion", debugShow == DebugShow::eSsao)) { 
            debugShow = DebugShow::eSsao;
        }
        if (ImGui::RadioButton("albedo", debugShow == DebugShow::eAlbedo)) { 
            debugShow = DebugShow::eAlbedo;
        }
        if (ImGui::RadioButton("emissive", debugShow == DebugShow::eEmissive)) { 
            debugShow = DebugShow::eEmissive;
        }
        if (ImGui::RadioButton("metallic roughness", debugShow == DebugShow::eMetallicRoughness)) { 
            debugShow = DebugShow::eMetallicRoughness;
        }
        if (ImGui::RadioButton("world positions", debugShow == DebugShow::eWorldPos)) { 
            debugShow = DebugShow::eWorldPos;
        }
        if (ImGui::RadioButton("normals", debugShow == DebugShow::eNormal)) { 
            debugShow = DebugShow::eNormal;
        }
        if (ImGui::RadioButton("shadow cascade 0", debugShow == DebugShow::eShadowCascade0)) { 
            debugShow = DebugShow::eShadowCascade0;
        }
        if (ImGui::RadioButton("shadow cascade 1", debugShow == DebugShow::eShadowCascade1)) { 
            debugShow = DebugShow::eShadowCascade1;
        }
        if (ImGui::RadioButton("debug cascades", debugShow == DebugShow::eDebugCascades)) { 
            debugShow = DebugShow::eDebugCascades;
        }
        ImGui::End();
    }

    class BackgroundWorker{
    public:
        using GpuJob = engine::graphics::BackgroundCommandContext::Command;
        using CpuJob = threads::WorkerTask;

        BackgroundWorker(engine::rhi::runtime::Rhi * api, engine::rhi::runtime::Device * device) : 
            _commandContext(&_worker, *api, *device, device->inFlightFramesCount()) {
            _worker.run();
        }

        ~BackgroundWorker() {
            destroy();
        }

        void destroy() {
            _commandContext.destroy();
        }

        void execute(engine::stl::vector<CpuJob> && tasks) {
            _worker.emplaceTasks(std::move(tasks));
        }

        void submit(engine::stl::vector<GpuJob> && tasks, auto && executor) {
            _commandContext.submit(std::move(tasks), std::forward<decltype(executor)>(executor));
        }

        threads::Worker & getScheduler() noexcept { return _worker; }
        engine::graphics::BackgroundCommandContext & getCommandContext() noexcept { return _commandContext; }

    private:
        threads::Worker _worker;
        engine::graphics::BackgroundCommandContext _commandContext;
    };

    std::optional<BackgroundWorker> backgroundgWorker;
    std::deque<BackgroundWorker::GpuJob> gpuTasks;
    std::deque<BackgroundWorker::CpuJob> cpuTasks;

    auto loadImageAsync(
        engine::rhi::runtime::Device & device, 
        engine::FileManager & fileManager, 
        engine::graphics::TextureManager & textureManager, 
        std::string imageKey, 
        std::string path, 
        engine::graphics::TextureFlags flags
    ) -> engine::graphics::ImageHandler * {
        using namespace engine;
        const auto & [imageHandler, isNew] = textureManager.addImage(imageKey);

        if (isNew) {
            gpuTasks.emplace_back(BackgroundWorker::GpuJob{[&device, &fileManager, &textureManager, imageKey = std::move(imageKey), path = std::move(path), flags]
                (engine::rhi::runtime::CommandList & commandList, engine::stl::vector<threads::WorkerTask> & callbacks) mutable {

                const auto imageBytes = fileManager.readFile(path);
                auto textureData = engine::graphics::parseTextureData(imageBytes, {
                        .flags = flags
                    }
                );

                const auto formatSupport = device.isFormatSupported(
                    textureData.metaInfo.format, 
                    rhi::FormatFeatureFlags::eFormatFeature_Sampled_Image
                );

                const bool sampledSupport = formatSupport.checkBit(rhi::FormatFeatureAccess::Bit::eOptimalTilingFeaturesBit);

                if (!sampledSupport) {
                    const bool srgb = static_cast<uint8_t>(flags & engine::graphics::TextureFlags::eAllowSrgbColorSpace) != 0u;
                    convertTextureDataFormat(srgb ? rhi::Format::eR8G8B8A8_Srgb : rhi::Format::eR8G8B8A8_Unorm, textureData);
                }

                auto image = textureManager.generateImage(std::move(textureData), commandList);

                callbacks.emplace_back([&textureManager, image = std::move(image), imageKey = std::move(imageKey)](){
                    textureManager.getImageHandler(imageKey)->image = std::move(image);
                });
            }});
        }

        return imageHandler;
    };

    auto loadRawImageAsync(
        engine::rhi::runtime::Device & device, 
        engine::FileManager & fileManager, 
        engine::graphics::TextureManager & textureManager, 
        std::string imageKey, 
        std::string path, 
        engine::graphics::TextureFlags flags,
        engine::rhi::Format format,
        engine::vec3u size
    ) -> engine::graphics::ImageHandler * {
        using namespace engine;
        const auto & [imageHandler, isNew] = textureManager.addImage(imageKey);

        if (isNew) {
            gpuTasks.emplace_back(BackgroundWorker::GpuJob{[&device, &fileManager, &textureManager, 
                imageKey = std::move(imageKey), path = std::move(path), 
                flags, format, size]
                (engine::rhi::runtime::CommandList & commandList, engine::stl::vector<threads::WorkerTask> & callbacks) mutable {

                const auto imageBytes = fileManager.readFile(path);
                engine::graphics::TextureCreateInfo textureData = {
                    .metaInfo = {
                        .size = size,
                        .bytesPerRow = 0u,
                        .format = format,
                        .bitsPerPixel = 0u,
                        .numLevels = 1u,
                        .hasPalette = false,
                        .parserType = engine::graphics::TextureLoaderType::eRaw, 
                        .flags = flags
                    },
                    .data = engine::stl::vector<engine::graphics::TextureLevelData>{
                        std::move(imageBytes)
                    }
                };

                const auto formatSupport = device.isFormatSupported(
                    textureData.metaInfo.format, 
                    rhi::FormatFeatureFlags::eFormatFeature_Sampled_Image
                );

                const bool sampledSupport = formatSupport.checkBit(rhi::FormatFeatureAccess::Bit::eOptimalTilingFeaturesBit);

                if (!sampledSupport) {
                    const bool srgb = static_cast<uint8_t>(flags & engine::graphics::TextureFlags::eAllowSrgbColorSpace) != 0u;
                    convertTextureDataFormat(srgb ? rhi::Format::eR8G8B8A8_Srgb : rhi::Format::eR8G8B8A8_Unorm, textureData);
                }

                auto image = textureManager.generateImage(std::move(textureData), commandList);

                callbacks.emplace_back([&textureManager, image = std::move(image), imageKey = std::move(imageKey)](){
                    textureManager.getImageHandler(imageKey)->image = std::move(image);
                });
            }});
        }

        return imageHandler;
    };

    uint32_t loadModelAsync(
        engine::rhi::runtime::Rhi & api,
        engine::rhi::runtime::Device & device, 
        threads::ExecutionContext * renderThread,
        engine::FileManager & fileManager,
        engine::graphics::ModelManager & modelManager,
        engine::graphics::TextureManager & textureManager,
        engine::scene::AnimationManager & animationManager,
        std::string key, 
        std::string folder,
        std::string file,
        std::move_only_function<void(uint32_t modelIndex)> loadCallback = nullptr
    ) {
        auto const [modelIdx, isNew] = modelManager.addModel2(key);
        if (isNew) {
            cpuTasks.emplace_back(threads::WorkerTask{[
                &api, &device, renderThread, 
                &fileManager, 
                &modelManager,
                &textureManager, 
                &animationManager,
                modelIdx, 
                key = std::move(key),
                folder = std::move(folder),
                file = std::move(file),
                loadCallback = std::move(loadCallback)
            ]() mutable {
                auto const modelBytes = fileManager.readFile(engine::fmt_string("%s%s", folder.c_str(), file.c_str()));
                auto modelLayout = engine::graphics::models::loadModelLayout(modelBytes, fileManager, folder);
                auto buffers = modelManager.loadModel(modelIdx, key, modelLayout);

                renderThread->emplaceTask(threads::WorkerTask{[
                    &api, &device, modelIdx, 
                    &fileManager, 
                    &modelManager,
                    &textureManager,
                    &animationManager,
                    buffers = std::move(buffers), 
                    modelLayout = std::move(modelLayout),
                    key = std::move(key),
                    loadCallback = std::move(loadCallback)
                ]() mutable {
                    //modelManager.setBuffers(modelIdx, std::move(buffers)); // ??
                    auto texturesToLoad = modelManager.prepareMaterials(key, modelIdx, modelLayout, textureManager);

                    gpuTasks.emplace_back(BackgroundWorker::GpuJob{[
                            &api, &device, 
                            &fileManager, 
                            &modelManager,
                            &textureManager, 
                            texturesToLoad = std::move(texturesToLoad), 
                            modelLayout = std::move(modelLayout),
                            modelIdx, 
                            buffers = std::move(buffers),
                            loadCallback = std::move(loadCallback)
                        ](
                            engine::rhi::runtime::CommandList & commandList, 
                            engine::stl::vector<threads::WorkerTask> & callbacks
                        ) mutable {
                        materialManager.createMaterialTextures(modelLayout, texturesToLoad, fileManager, textureManager, commandList);
                        modelManager.generateGpuBuffers(modelIdx, std::move(buffers), api, device, commandList); // ??
                        callbacks.emplace_back([
                            &modelManager,
                            modelIdx,
                            texturesToLoad = std::move(texturesToLoad), 
                            loadCallback = std::move(loadCallback)
                        ]() mutable {
                            modelManager.setDataReady(modelIdx, true);
                            for (auto & t : texturesToLoad) {
                                t.imageHandler->image = t.image;
                            }
                            if (loadCallback) {
                                loadCallback(modelIdx);
                            }
                        });
                    }});

                    const auto & modelData = modelManager.getModelData(modelIdx);
                    uint8_t i = 0u;
                    for (const auto & animation : modelData.animations) {
                        animationManager.registerAnimation(
                            engine::fmt_string("%s_anim%d", key.c_str(), i), 
                            engine::scene::SkeletalAnimation(animation)
                        );
                        ++i;
                    }
                }});
            }});
        }

        return modelIdx;
    }

    // engine::scene::GraphicsParams sceneGraphicsParams;
    // bool viewParamsUpdated = false;

    struct Stats {
        float cpuFrameTime = 0.0f;
        float gpuFrameTime = 0.0f;
        uint8_t inFlightFramesCount = 1u;
        uint32_t drawCalls = 0u;
        uint32_t dispatchCalls = 0u;
        uint16_t fps = 0u;
        uint16_t width = 0u;
        uint16_t height = 0u;
        uint8_t activeThreads = 0u;
    };

    Stats gStats;

    class SceneEventHandler final : public engine::InputObserver {
        inline static const auto kPlaneXOY = engine::vec4f(0.0f, 0.0f, 1.0f, 0.0f);
        engine::vec2f cursorPosition = {0.0f, 0.0f};
        bool pressedLeft = false;
        bool pressedRight = false;
    public:
        engine::vec2f getCursorPosition() const noexcept {
            return cursorPosition;
        }

        bool isLeftPressed() const noexcept {
            return pressedLeft;
        }

        bool onInputPointerEvent(const engine::PointerEvent & event) override {
            

            const auto ex = event.x;
            const auto ey = camera.getSize().y - event.y;

            switch (event.state) {
            case engine::InputEventState::ePress:
            {
                switch(event.button) {
                case engine::PointerButton::eButton0:
                {
                    pressedLeft = true;
                }
                    break;
                case engine::PointerButton::eButton1:
                    pressedRight = true;
                    break;
                }
            }
                break;
            case engine::InputEventState::eRelease:
            {
                switch(event.button) {
                case engine::PointerButton::eButton0:
                    pressedLeft = false;
                    break;
                case engine::PointerButton::eButton1:
                    pressedRight = false;
                    break;
                }
            }
                break;
            case engine::InputEventState::eNone:
            {
                if (pressedRight) {
                    constexpr float kRotationSpeed = 0.005f;
                    const auto rotation = engine::vec3f(kRotationSpeed * (ey - cursorPosition.y), 0.0f, kRotationSpeed * (ex - cursorPosition.x));
                    auto resultRotation = controller.getRotation() + rotation;
                    //resultRotation.x = std::clamp(resultRotation.x, -1.50f, 1.50f);
                    controller.setRotation(resultRotation);
                }

                if (pressedLeft) {
                    const auto ray0 = camera.screenToWorld(cursorPosition);
                    const auto ray1 = camera.screenToWorld({ex, ey});
                    const auto worldPoint0 = engine::intersectionLinePlane(ray0.begin, ray0.end, kPlaneXOY);
                    const auto worldPoint1 = engine::intersectionLinePlane(ray1.begin, ray1.end, kPlaneXOY);
                    
                    controller.setPosition(controller.getPosition() + worldPoint0 - worldPoint1);
                }
            }
                break;
            default:
                break;
            }

            cursorPosition = {ex,  ey};

            return true;
        }

        bool onInputWheelEvent(float /*dx*/, float dy) override {

            controller.calculateTransform();
            const auto ray0 = camera.screenToWorld(cursorPosition);
            const auto worldPoint0 = engine::intersectionLinePlane(ray0.begin, ray0.end, kPlaneXOY);

            const auto d = controller.getDistance();
            controller.setDistance(d - (dy / std::max(std::pow(2.0f, (8.0f - d)), 1.0f)));

            //
            controller.calculateTransform();
            const auto ray1 = camera.screenToWorld(cursorPosition);
            const auto worldPoint1 = engine::intersectionLinePlane(ray1.begin, ray1.end, kPlaneXOY);

            controller.setPosition(controller.getPosition() + worldPoint0 - worldPoint1);

            return true;
        }

        bool onInpuKeyEvent(const engine::KeyEvent & event, const engine::InputKeyMod & mod) override {
            if (event.state == engine::InputEventState::ePress && event.key == engine::KeyboardKey::eM) {
                const map::TileID tid {
                    .x = 15u, .y = 25u, .z = 7u
                };
                const auto encoded = map::encode(tid);
                const map::TileID tid2 = map::decode(encoded);

                printf("tid [x: %d, y: %d, z: %d] \n", tid.x, tid.y, tid.z);
                printf("encoded tid: %lu\n", encoded);
                printf("tid [x: %d, y: %d, z: %d] \n", tid2.x, tid2.y, tid2.z);
            }
            if (event.state == engine::InputEventState::ePress && event.key == engine::KeyboardKey::eK) {
                // threads::StopSource2 stopSource;
                // // https://maptiler.com/{z}/{x}/{y}.pbf?key=YOUR_API_KEY
                // auto const tileId = map::latLonToTileID(68.971447, 33.074109, 14u);
                // auto const tileId = map::latLonToTileID(55.750982, 37.617958, 14u);

                const map::TileID tileId {
                    .x = 9905u, .y = 5120u, .z = 14u
                };

                // curlNetworkService.sendRequest(backgroundgWorker->getScheduler(),
                //     //engine::network::http::Request{"https://i.pinimg.com/originals/97/3e/fd/973efd74e4edfa29b2e939c6a8774c4e.jpg"},
                //     // {z}/{x}/{y}
                //     // max zoom 5 on maptiler for heightmap
                //     engine::network::http::Request{"https://api.maptiler.com/tiles/terrain-rgb/5/2/2.png?key=6ks89yREYo9GEfWO2i8h"},
                //     [](engine::stl::vector<std::byte> && response, engine::network::RequestResult resultCode) {
                //         if (resultCode == engine::network::RequestResult::eSuccess) {
                //             // fileManager.getFileSystem("common_fs0")->writeFile("download/image.jpg", response.data(), response.size());
                //             fileManager.getFileSystem("common_fs0")->writeFile(
                //                 "download/tile_5_2_2.png", 
                //                 response.data(), response.size());
                //         }
                //         printf("result code %d\n", static_cast<uint8_t>(resultCode));
                //         //std::string_view str{reinterpret_cast<char*>(response.data()), response.size()};
                //         //printf("resonse: %s\n", str.data());
                // }, {}/*stopSource.get_token()*/);


//https://api.maptiler.com/tiles/buildings/?key=6ks89yREYo9GEfWO2i8h#14.0/47.37000/8.53000
//https://api.maptiler.com/tiles/buildings/{z}/{x}/{y}.pbf?key=6ks89yREYo9GEfWO2i8h
//https://maptiler.com/{z}/{x}/{y}.pbf?key=6ks89yREYo9GEfWO2i8h
                
// export MAPBOX_ACCESS_TOKEN=pk.eyJ1IjoibWFpbHJ1bWFwcyIsImEiOiJja2p2NXdrMDMwMXRoMndtbGc0aG5tNTdzIn0.Q7c8BRWs63n--X4nkt7QPw
// export MLN_API_KEY=pk.eyJ1IjoibWFpbHJ1bWFwcyIsImEiOiJja2p2NXdrMDMwMXRoMndtbGc0aG5tNTdzIn0.Q7c8BRWs63n--X4nkt7QPw

// https://api.protomaps.com/tiles/v4/{z}/{x}/{y}.mvt?key=1356a5e8566eb869


                auto tileBytes = fileManager.getFileSystem("common_fs0")->readFile(
                                    engine::fmt_string("download/tile_%d_%d_%d.pbf", tileId.z, tileId.x, tileId.y));
                if (tileBytes.empty()) {
                    curlNetworkService.sendRequest(backgroundgWorker->getScheduler(),
                        engine::network::http::Request{
                            // engine::fmt_string("https://api.protomaps.com/tiles/v4/%d/%d/%d.mvt?key=1356a5e8566eb869", tileId.z, tileId.x, tileId.y)},
                            engine::fmt_string("https://tiles.api.hexawall.ru/api/tiles/%d/%d/%d.pbf?source=2", tileId.z, tileId.x, tileId.y)},

                            [tileId](engine::stl::vector<std::byte> && response, engine::network::RequestResult resultCode) {
                                if (resultCode == engine::network::RequestResult::eSuccess) {
                                    fileManager.getFileSystem("common_fs0")->writeFile(
                                        engine::fmt_string("download/tile_%d_%d_%d.pbf", tileId.z, tileId.x, tileId.y), 
                                        response.data(), response.size());
                                }
                                printf("result code %d\n", static_cast<uint8_t>(resultCode));
                            }, {}/*stopSource.get_token()*/
                        );
                } else {
                    map::VectorTileParser parser;
                    parser.parseData(tileId, std::move(tileBytes), [](map::TileParsedGeometry && geometry) {
                        if (!geometry.polygons.empty()) {
                            auto & commandContext = backgroundgWorker->getCommandContext();
                            auto & api = commandContext.getApi();
                            auto & device = commandContext.getDevice();

                            const engine::rhi::BufferInfo vertexBufferInfo {
                                engine::rhi::BufferUsageFlags::eVertex_Buffer | engine::rhi::BufferUsageFlags::eTransfer_Dst,
                                engine::rhi::MemoryPropertyFlags::eDeviceLocal
                            };

                            const engine::rhi::BufferInfo indexBufferInfo {
                                engine::rhi::BufferUsageFlags::eIndex_Buffer | engine::rhi::BufferUsageFlags::eTransfer_Dst,
                                engine::rhi::MemoryPropertyFlags::eDeviceLocal
                            };
                            
                            // struct MapPolygonGeometry {
                            //     engine::rhi::runtime::BufferPtr positions;
                            //     engine::rhi::runtime::BufferPtr indices;
                            // };

                            std::vector<MapPolygonGeometry> mapGeometry;

                            size_t allDataSize = 0u;

                            for (const auto & polygon : geometry.polygons) {
                                const auto & pg = polygon.geometry;
                                const auto vtxSize = sizeof(int16_t) * 4u * pg.totalVerices.size();
                                const auto vtxColorSize = sizeof(uint32_t) * pg.totalColors.size();
                                const auto idxSize = sizeof(uint32_t) * pg.totalIndices.size();
                                if (vtxSize == 0u || idxSize == 0u) {
                                    continue;
                                }
                                allDataSize += vtxSize + idxSize + vtxColorSize;

                                auto & g = mapGeometry.emplace_back();
                                g.renderPassMask = 1u << static_cast<uint8_t>(engine::scene::RenderPass::eCommon);

                                if (polygon.flags & map::kFeatureFlag3D) {
                                    g.renderPassMask |= 1u << static_cast<uint8_t>(engine::scene::RenderPass::eShadow);
                                }

                                g.positions = api.createBuffer(
                                    device, 
                                    vertexBufferInfo, 
                                    vtxSize
                                );

                                g.colors = api.createBuffer(
                                    device, 
                                    vertexBufferInfo, 
                                    vtxColorSize
                                );

                                g.indices = api.createBuffer(
                                    device,
                                    indexBufferInfo, 
                                    idxSize
                                );
                            }

                            engine::graphics::StagingBuffer staging{api, device, allDataSize};
                            std::byte * memory = staging.map();

                            for (const auto & polygon : geometry.polygons) {
                                const auto & pg = polygon.geometry;
                                const auto vtxSize = sizeof(int16_t) * 4u * pg.totalVerices.size();
                                const auto vtxColorSize = sizeof(uint32_t) * pg.totalColors.size();
                                const auto idxSize = sizeof(uint32_t) * pg.totalIndices.size();
                                if (vtxSize == 0u || idxSize == 0u) {
                                    continue;
                                }

                                const auto vtxOffset = staging.requestBytes(vtxSize);
                                const auto colorsOffset = staging.requestBytes(vtxColorSize);
                                const auto idxOffset = staging.requestBytes(idxSize);

                                auto * vtxData = reinterpret_cast<int16_t*>(memory + vtxOffset);
                                auto * colorsData = reinterpret_cast<int16_t*>(memory + colorsOffset);
                                auto * idxData = reinterpret_cast<uint32_t*>(memory + idxOffset);

                                memcpy(vtxData, pg.totalVerices.data(), vtxSize);
                                memcpy(colorsData, pg.totalColors.data(), vtxColorSize);
                                memcpy(idxData, pg.totalIndices.data(), idxSize);
                            }

                            staging.flush();
                            staging.unmap();

                            gpuTasks.emplace_back(BackgroundWorker::GpuJob{[
                                staging = std::move(staging),
                                mapGeometry = std::move(mapGeometry),
                                device = &device,
                                tileHeight = geometry.tileMaxHeight,
                                extent = geometry.extent
                            ](
                                engine::rhi::runtime::CommandList & commandList, 
                                engine::stl::vector<threads::WorkerTask> & callbacks
                            ) mutable {
                                size_t offset = 0u;
                                for (auto & geometry : mapGeometry) {
                                    commandList.copyBuffer2Buffer(staging.getBuffer(), geometry.positions, 
                                        {.srcOffset = offset, .dstOffset = 0u, .size = geometry.positions->sizeInBytes()});
                                    offset += geometry.positions->sizeInBytes();

                                    commandList.copyBuffer2Buffer(staging.getBuffer(), geometry.colors, 
                                        {.srcOffset = offset, .dstOffset = 0u, .size = geometry.colors->sizeInBytes()});
                                    offset += geometry.colors->sizeInBytes();

                                    commandList.copyBuffer2Buffer(staging.getBuffer(), geometry.indices, 
                                        {.srcOffset = offset, .dstOffset = 0u, .size = geometry.indices->sizeInBytes()});
                                    offset += geometry.indices->sizeInBytes();
                                }

                                callbacks.emplace_back([mapGeometry = std::move(mapGeometry), device, tileHeight, extent]() mutable {
                                    g_mapGeometry.geometry = std::move(mapGeometry);

                                    auto * node = scene->createNode();
                                    node->setScale(engine::vec3f{16.0f});
                                    node->setPivot({0.5f, 0.5f, 0.0f}); // center of tile
                                    node->setPosition(engine::vec3f(0.0f, 18.0f, 0.001f));
                                    node->setBounds(
                                        engine::scene::Bounds::createCube(
                                            engine::vec3f{1.0f, 1.0f, 0.0f}, 
                                            engine::vec3f{0.0f, 0.0f, tileHeight}
                                        )
                                    );

                                    const auto * brikcsImageHandler = loadImageAsync(*device, fileManager, *textureManager, 
                                        "walls", "assets/walls_texture.png", 
                                        engine::graphics::TextureFlags::eAllowSrgbColorSpace | engine::graphics::TextureFlags::eUseMipMaps);

                                    auto * interriorImageHandler = textureManager->getImageHandler("interriorCubeMapImage");//

                                    gTileGeometryRenderer.setExtent(extent);
                                    gTileGeometryRenderer.setImage(brikcsImageHandler, 0u);
                                    gTileGeometryRenderer.setImage(interriorImageHandler, 1u);

                                    auto * object = scene->createObject<engine::scene::CustomSceneObject>(gTileGeometryRenderer, g_mapGeometry);
                                    engine::scene::attachObjectToNode(*object, *node);
                                    sceneWorldRoot->addChild(node);
                                });
                            }});
                        }
                    });
                }

                

                // curlNetworkService.sendRequest(backgroundgWorker->getScheduler(),
                //     engine::network::http::Request{
                //         engine::fmt_string("https://api.maptiler.com/tiles/v4/%d/%d/%d.pbf?key=6ks89yREYo9GEfWO2i8h", tileId.z, tileId.x, tileId.y)},
                //     [tileId](engine::stl::vector<std::byte> && response, engine::network::RequestResult resultCode) {
                //         if (resultCode == engine::network::RequestResult::eSuccess) {
                //             map::VectorTileParser parser;
                //             parser.parseData(std::move(response));
                            
                //             fileManager.getFileSystem("common_fs0")->writeFile(
                //                 engine::fmt_string("download/tile_%d_%d_%d.pbf", tileId.z, tileId.x, tileId.y), 
                //                 response.data(), response.size());
                //         }
                //         printf("result code %d\n", static_cast<uint8_t>(resultCode));
                // }, {}/*stopSource.get_token()*/);


                // curlNetworkService.sendRequest(backgroundgWorker->getScheduler(),
                //     engine::network::http::Request{
                //         engine::fmt_string("https://api.maptiler.com/data/maptiler-buildings/v4/%d/%d/%d.pbf?key=6ks89yREYo9GEfWO2i8h", tileId.z, tileId.x, tileId.y)},
                //     [tileId](engine::stl::vector<std::byte> && response, engine::network::RequestResult resultCode) {
                //         if (resultCode == engine::network::RequestResult::eSuccess) {
                //             map::VectorTileParser parser;
                //             parser.parseData(std::move(response));
                            
                //             fileManager.getFileSystem("common_fs0")->writeFile(
                //                 engine::fmt_string("download/tile_buildings_%d_%d_%d.pbf", tileId.z, tileId.x, tileId.y), 
                //                 response.data(), response.size());
                //         }
                //         printf("result code %d\n", static_cast<uint8_t>(resultCode));
                // }, {}/*stopSource.get_token()*/);



                /*stopSource.request_stop();*/
            }
            return false;
        }

        bool onInpuCharEvent(uint16_t code) override { 
            return false;
        }
    } sceneEventHandler;

    Example::Example() : _imgui() {
        using namespace engine;
        
        fileManager.createFileSystem<CommonFileSystem>("common_fs0", CommonFileSystem::getCurrentDirectory() + "./resources/");

        addInputObserver(&_imgui);
        addInputObserver(&sceneEventHandler);

        controller.setDistance(10.0f);
        controller.setMinMaxDistance(0.01f, 30.0f);
        controller.setRotation({deg_to_rad(-35.0f), 0.0f, 0.5f});

        camera.makePerspective(std::numbers::pi_v<float> / 3.0f, 16.0f / 9.0f, kNearFarPlane.x, kNearFarPlane.y);
    }

    Example::~Example() = default;

    void Example::destroy() {
        backgroundgWorker->destroy();

        if (_renderQueue) {
            _renderQueue->waitIdle();
        }
        if (_device) {
            _device->waitIdle();
        }

        for (auto & semaphore : _readyToPresentSemaphores) {
            _api->destroySemaphore(*_device, semaphore);
        }

        for (auto & semaphore : _transfersCompleteSemaphores) {
            _api->destroySemaphore(*_device, semaphore);
        }
        
        _commandLists.clear();
        _transferCommandLists.clear();
        _externalCommandLists.clear();

        _queryPool = nullptr;

        terrainSceneDelegate.destroy();
        terrain = std::nullopt;

        scene->destroy();

        textureViewer.destroy();

        _imgui.destroy();
        drawHelper.destroy();
        
        ssao.destroy();

        shadowMapUniformBuffer = nullptr;
        shadowMap = nullptr;

        colorPicker = nullptr;

        interriorCubeMapImage = nullptr;

        g_mapGeometryCommonPipeline = nullptr;
        g_mapGeometryCommonAreaPipeline = nullptr;
        g_mapGeometryShadowPipeline = nullptr;
        g_mapGeometry.geometry.clear();

        terrainTile.destroy();
        
        graphicsService->destroy();

        _pipelines.clear();
        _programs.clear();
        _mainFrameBuffers.clear();
        _depthImages.clear();
        _swapchain = nullptr;
    }

    void Example::createApi() {
        using namespace engine;
        using Api = vulkan::Api;

        #ifndef NDEBUG
            bool const kUseApiDebugMessages = true;
            engine::stl::vector<std::string_view> extensions = {"VK_KHR_surface", "VK_KHR_win32_surface", 
                "VK_KHR_xcb_surface", "VK_KHR_xlib_surface", 
                "VK_KHR_wayland_surface", "VK_MVK_macos_surface", "VK_QNX_screen_surface", 
                Api::kDebugUtilExtName // for validation
            };
            engine::stl::vector<std::string_view> layers = {Api::kLayerValidationKHR};
        #else
            bool const kUseApiDebugMessages = false;
            engine::stl::vector<std::string_view> extensions = {"VK_KHR_surface", "VK_KHR_win32_surface", 
                "VK_KHR_xcb_surface", "VK_KHR_xlib_surface", 
                "VK_KHR_wayland_surface", "VK_MVK_macos_surface", "VK_QNX_screen_surface"
            };
            engine::stl::vector<std::string_view> layers = {};
        #endif
        // auto const vkVersion = VK_HEADER_VERSION_COMPLETE; // version from vulkan_core.h
        // engine::common::Version{VK_VERSION_MAJOR(vkVersion), VK_VERSION_MINOR(vkVersion), VK_VERSION_PATCH(vkVersion)};

        rhi::InstanceCreateInfo instanceCreateInfo {
            .apiVersion = engine::common::Version{1, 1, 0}, // need no use PhysicalDeviceFeatures2 to set 1.0.0
            .extensions = extensions,
            .layers = layers,
            .createDebugMessages = kUseApiDebugMessages,
            .allocationCallback = nullptr
        };

        _api = std::make_unique<vulkan::runtime::Rhi>(instanceCreateInfo);
    }

    bool Example::createSurface(const engine::rhi::SurfaceCreateInfo & surfaceInfo) {
        _gpuFeatures = {};
        _gpuFeatures.features.fillModeNonSolid = true;
        _gpuFeatures.features.independentBlend = true;

        auto gpuDevices = _api->enumerateDevices({
            _gpuFeatures, 
            {
                engine::vulkan::runtime::Rhi::Api::Impl::kSwapchainExtName, 
                VK_KHR_DEDICATED_ALLOCATION_EXTENSION_NAME,
                VK_EXT_HOST_QUERY_RESET_EXTENSION_NAME, // for Resetting the query pool
                VK_EXT_SHADER_VIEWPORT_INDEX_LAYER_EXTENSION_NAME // for use gl_Layer into vertex shaders (since Vulkan 1.2 support natively)
            }
        });

        if (gpuDevices.empty()) {
            return false;
        }

        _surface = _api->createSurface(surfaceInfo);

        for (auto & gpuDevice : gpuDevices) {
            if (gpuDevice->checkSurfaceSupport(*_surface)) {
                _gpu = std::move(gpuDevice);
                break;
            }
        }

        if (!_gpu) {
            return false;
        }

        return true;
    }

    void Example::createDevice() {
        using namespace engine;

        constexpr auto queueFlags = rhi::queue_flags::graphics | rhi::queue_flags::present;
        const auto [index, family] = _gpu->getQueueFamily(queueFlags);

        rhi::DeviceCreateInfo deviceCreateInfo{_gpuFeatures};
        deviceCreateInfo.queueFamilies.push_back({index, 1u, {1.0f}, queueFlags});
        deviceCreateInfo.commandPoolThreadsCount = 2u;
        deviceCreateInfo.inFlightFramesCount = 2u;
        deviceCreateInfo.largeHeapBlockSize = 64u * 1024u * 1024u; // 64Mb

        _device = _api->createDevice(_gpu, deviceCreateInfo);

        const bool isSupportShaderIndexLayer = _device->isExtensionSupported(VK_EXT_SHADER_VIEWPORT_INDEX_LAYER_EXTENSION_NAME);

        backgroundgWorker.emplace(_api.get(), _device.get());

        renderPassManager.emplace(*_api, *_device);
        pipelinesManager.emplace(*_api, *_device);
        modelManager.emplace(materialManager);
        textureManager.emplace(*_api, *_device);
        graphicsService.emplace(*_api, *_device, 
            *renderPassManager, *pipelinesManager, 
            *textureManager, materialManager, *modelManager);
    }

    void Example::createSwapchain() {
        using namespace engine;

        constexpr auto queueFlags = rhi::queue_flags::graphics | rhi::queue_flags::present;
        const auto [index, family] = _gpu->getQueueFamily(queueFlags);
        const uint8_t inflightFrames = _device->inFlightFramesCount();

        rhi::SwapchainCreateInfo swapchainCreateInfo = {};
        swapchainCreateInfo.imagesCount = inflightFrames;
        swapchainCreateInfo.queueFamilies.push_back(index);

        _swapchain = _api->createSwapchain(*_device, *_surface, swapchainCreateInfo);
    }

    void Example::sizeChanged() {
        const uint32_t swapchainImagesCount = _swapchain->getImagesCount();
        const auto framesCount = _device->inFlightFramesCount();

        auto const size = _swapchain->getSize();

        const auto depthFormat = _device->getSupportedDepthFormat(kDepthFormatTargetBits, false);

        auto imageInfo = engine::rhi::ImageInfo{
            engine::rhi::ImageUsageFlags::eDepth_Stencil_Attachment | engine::rhi::ImageUsageFlags::eTransient_Attachment,
            depthFormat, {size.width, size.height, 1u}
        };
        imageInfo.memoryFlags = engine::rhi::MemoryPropertyFlags::eDeviceLocal | engine::rhi::MemoryPropertyFlags::eLazilyAllocated;
        imageInfo.memoryExtFlags = engine::rhi::MemoryExtendedFlags::eDedicated;

        _depthImages.clear();
        _depthImages.reserve(framesCount);
        for (uint32_t i = 0u; i < framesCount; ++i) {
            _depthImages.emplace_back(std::move(_api->createImage(*_device, imageInfo)));
        }

        //
        auto colorImageInfo = engine::rhi::ImageInfo{
            engine::rhi::ImageUsageFlags::eColor_Attachment | engine::rhi::ImageUsageFlags::eSampled,
            engine::rhi::Format::eR8G8B8A8_Unorm, {size.width, size.height, 1u}
        }; 
        colorImageInfo.memoryExtFlags = engine::rhi::MemoryExtendedFlags::eDedicated;

        _colorAttachmentImages.clear();
        _colorAttachmentImages.reserve(framesCount);
        for (uint32_t i = 0u; i < framesCount; ++i) {
            _colorAttachmentImages.emplace_back(std::move(_api->createImage(*_device, colorImageInfo)));
        }

        // _sceneFrameBuffers.clear();
        // _sceneFrameBuffers.reserve(framesCount);
        // auto && sceneRenderPass = graphicsService->getRenderPassManager().getRenderPass(gSceneRenderPass);
        // for (uint32_t i = 0u; i < framesCount; ++i) {
        //     engine::stl::vector<engine::rhi::FrameBufferAttachment> fbAttachemnts{2u};

        //     auto & colorImage = _colorAttachmentImages[i];
        //     fbAttachemnts[0u].image = colorImage.get();
        //     fbAttachemnts[0u].imageSize = {colorImage->getExtent().width, colorImage->getExtent().height};
        //     fbAttachemnts[0u].aspect = engine::rhi::ImageAspectFlags::eColor;  // can get it from colorImage?

        //     auto & depthImage = _depthImages[i];
        //     fbAttachemnts[1u].image = depthImage.get();
        //     fbAttachemnts[1u].imageSize = {depthImage->getExtent().width, depthImage->getExtent().height};
        //     fbAttachemnts[1u].aspect = engine::rhi::ImageAspectFlags::eDepth;  // can get it from depthImage?

        //     _sceneFrameBuffers.emplace_back(_api->createFrameBuffer(*_device, std::move(fbAttachemnts), sceneRenderPass));
        // }

        _mainFrameBuffers.clear();
        _mainFrameBuffers.reserve(swapchainImagesCount);
        auto && screenRenderPass = graphicsService->getRenderPassManager().getRenderPass(gScreenRenderPass);
        for (uint32_t i = 0u; i < swapchainImagesCount; ++i) {
            auto & image = _swapchain->getImage(i);

            engine::stl::vector<engine::rhi::FrameBufferAttachment> fbAttachemnts{1u};
            fbAttachemnts[0u].image = &image;
            fbAttachemnts[0u].imageSize = {image.getExtent().width, image.getExtent().height};

            _mainFrameBuffers.emplace_back(_api->createFrameBuffer(*_device, std::move(fbAttachemnts), screenRenderPass));
        }

        // ssao:
        ssao.resize(*_api, *_device, framesCount, size.width / 1, size.height / 1);

        // gBuffer attachments
        _gBufferAttachments.clear();
        _gBufferAttachments.reserve(framesCount);

        auto positionImageInfo = engine::rhi::ImageInfo{
            engine::rhi::ImageUsageFlags::eColor_Attachment | engine::rhi::ImageUsageFlags::eSampled,
            engine::rhi::Format::eR32_Sfloat, {size.width, size.height, 1u}
        };
        positionImageInfo.memoryExtFlags = engine::rhi::MemoryExtendedFlags::eDedicated;

        auto colorImageInfo565 = engine::rhi::ImageInfo{
            engine::rhi::ImageUsageFlags::eColor_Attachment | engine::rhi::ImageUsageFlags::eSampled,
            engine::rhi::Format::eR5G6B5_Unorm_Pack16, {size.width, size.height, 1u}
        };
        colorImageInfo565.memoryExtFlags = engine::rhi::MemoryExtendedFlags::eDedicated;

        auto colorImageInfo8888 = engine::rhi::ImageInfo{
            engine::rhi::ImageUsageFlags::eColor_Attachment | engine::rhi::ImageUsageFlags::eSampled,
            engine::rhi::Format::eR8G8B8A8_Unorm, {size.width, size.height, 1u}
        };
        colorImageInfo8888.memoryExtFlags = engine::rhi::MemoryExtendedFlags::eDedicated;

        auto colorImageInfoHDR = engine::rhi::ImageInfo{
            engine::rhi::ImageUsageFlags::eColor_Attachment | engine::rhi::ImageUsageFlags::eSampled,
            engine::rhi::Format::eR16G16B16A16_Sfloat, {size.width, size.height, 1u}
        };
        colorImageInfoHDR.memoryExtFlags = engine::rhi::MemoryExtendedFlags::eDedicated;

        auto colorImageInfoHDR2 = engine::rhi::ImageInfo{
            engine::rhi::ImageUsageFlags::eColor_Attachment | engine::rhi::ImageUsageFlags::eSampled,
            engine::rhi::Format::eR16G16B16A16_Sfloat, {size.width / 2u, size.height / 2u, 1u}
        };
        //colorImageInfoHDR2.memoryExtFlags = engine::rhi::MemoryExtendedFlags::eDedicated;

        auto depthImageInfo = engine::rhi::ImageInfo{
            engine::rhi::ImageUsageFlags::eDepth_Stencil_Attachment | 
            /*engine::rhi::ImageUsageFlags::eTransient_Attachment |*/ 
            engine::rhi::ImageUsageFlags::eTransfer_Src,
            depthFormat, {size.width, size.height, 1u}
        };
        depthImageInfo.memoryFlags = engine::rhi::MemoryPropertyFlags::eDeviceLocal | engine::rhi::MemoryPropertyFlags::eLazilyAllocated;
        depthImageInfo.memoryExtFlags = engine::rhi::MemoryExtendedFlags::eDedicated;

        auto metallicRoughnessColorImageInfo = engine::rhi::ImageInfo{
            engine::rhi::ImageUsageFlags::eColor_Attachment | engine::rhi::ImageUsageFlags::eSampled,
            engine::rhi::Format::eR8G8_Unorm, {size.width, size.height, 1u}
        };
        metallicRoughnessColorImageInfo.memoryExtFlags = engine::rhi::MemoryExtendedFlags::eDedicated;

        for (uint32_t i = 0u; i < framesCount; ++i) {
            _gBufferAttachments.emplace_back(
                _api->createImage(*_device, positionImageInfo),                 // position linear depth
                _api->createImage(*_device, colorImageInfo8888),                // normal
                _api->createImage(*_device, colorImageInfo8888),                // albedo
                _api->createImage(*_device, colorImageInfoHDR),                 // emissive (sharp)
                _api->createImage(*_device, colorImageInfoHDR2),                // emissiveBloom (bloom ping-pong)
                _api->createImage(*_device, colorImageInfoHDR2),                // emissiveBloom2 (bloom result)
                _api->createImage(*_device, depthImageInfo),                    // depth
                _api->createImage(*_device, metallicRoughnessColorImageInfo)    // metallicRoughness
            );
        }

        // gBuffer framebuffers
        _gBuffers.clear();
        _gBuffers.reserve(framesCount);

        auto && gbufferRenderPass = graphicsService->getRenderPassManager().getRenderPass(gGbufferRenderPass);
        for (uint32_t i = 0u; i < framesCount; ++i) {
            {
                engine::stl::vector<engine::rhi::FrameBufferAttachment> fbAttachemnts{6u};

                auto & positionImage = _gBufferAttachments[i].positionDepth;
                fbAttachemnts[0u].image = positionImage.get();
                fbAttachemnts[0u].imageSize = {positionImage->getExtent().width, positionImage->getExtent().height};
                fbAttachemnts[0u].aspect = engine::rhi::ImageAspectFlags::eColor;

                auto & normalImage = _gBufferAttachments[i].normal;
                fbAttachemnts[1u].image = normalImage.get();
                fbAttachemnts[1u].imageSize = {normalImage->getExtent().width, normalImage->getExtent().height};
                fbAttachemnts[1u].aspect = engine::rhi::ImageAspectFlags::eColor;

                auto & albedoImage = _gBufferAttachments[i].albedo;
                fbAttachemnts[2u].image = albedoImage.get();
                fbAttachemnts[2u].imageSize = {albedoImage->getExtent().width, albedoImage->getExtent().height};
                fbAttachemnts[2u].aspect = engine::rhi::ImageAspectFlags::eColor;

                auto & emissiveImage = _gBufferAttachments[i].emissive;
                fbAttachemnts[3u].image = emissiveImage.get();
                fbAttachemnts[3u].imageSize = {emissiveImage->getExtent().width, emissiveImage->getExtent().height};
                fbAttachemnts[3u].aspect = engine::rhi::ImageAspectFlags::eColor;

                auto & metallicRoughnessImage = _gBufferAttachments[i].metallicRoughness;
                fbAttachemnts[4u].image = metallicRoughnessImage.get();
                fbAttachemnts[4u].imageSize = {metallicRoughnessImage->getExtent().width, metallicRoughnessImage->getExtent().height};
                fbAttachemnts[4u].aspect = engine::rhi::ImageAspectFlags::eColor;

                auto & depthImage = _gBufferAttachments[i].depth;
                fbAttachemnts[5u].image = depthImage.get();
                fbAttachemnts[5u].imageSize = {depthImage->getExtent().width, depthImage->getExtent().height};
                fbAttachemnts[5u].aspect = engine::rhi::ImageAspectFlags::eDepth;

                _gBuffers.emplace_back(_api->createFrameBuffer(*_device, std::move(fbAttachemnts), gbufferRenderPass));
            }
        }

        _emissiveBluredBuffers.clear();
        _emissiveBluredBuffers.reserve(framesCount * 2u);
        auto && blurRenderPass = graphicsService->getRenderPassManager().getRenderPass(gBlurRenderPass);
        // even bloom passes render into emissiveBloom, odd ones into emissiveBloom2 (which keeps the final result)
        for (uint32_t i = 0u; i < framesCount; ++i) {
            engine::stl::vector<engine::rhi::FrameBufferAttachment> fbAttachemnts{1u};
            auto & image = _gBufferAttachments[i].emissiveBloom;
            fbAttachemnts[0u].image = image.get();
            fbAttachemnts[0u].imageSize = {image->getExtent().width, image->getExtent().height};

            _emissiveBluredBuffers.emplace_back(_api->createFrameBuffer(*_device, std::move(fbAttachemnts), blurRenderPass));
        }

        for (uint32_t i = 0u; i < framesCount; ++i) {
            engine::stl::vector<engine::rhi::FrameBufferAttachment> fbAttachemnts{1u};
            auto & image = _gBufferAttachments[i].emissiveBloom2;
            fbAttachemnts[0u].image = image.get();
            fbAttachemnts[0u].imageSize = {image->getExtent().width, image->getExtent().height};

            _emissiveBluredBuffers.emplace_back(_api->createFrameBuffer(*_device, std::move(fbAttachemnts), blurRenderPass));
        }

        // texture viewer images set
        textureViewer.setTexture("gBufferAlbedo", _gBufferAttachments[0].albedo);
        textureViewer.setTexture("gBufferMetallicRoughness", _gBufferAttachments[0].metallicRoughness);
        textureViewer.setTexture("gBufferEmissiveBloom", _gBufferAttachments[0].emissiveBloom);
        textureViewer.setTexture("ssao", ssao.getImage(0u));

        auto depthArray = engine::stl::vector<engine::rhi::runtime::ImagePtr>(_device->inFlightFramesCount());
        size_t i = 0u;
        for (auto & img : depthArray) {
            img = _gBufferAttachments[i++].depth;
        }
        colorPicker->createRenderData2(depthArray);
        textureViewer.setTexture("colorPicker", colorPicker->getImage(0u));
    }

    void Example::resize(uint16_t w, uint16_t h) {
        if (_renderQueue) {
            _renderQueue->waitIdle();
        }
        if (_device) {
            _device->waitIdle();
        }

        _swapchain->resize(w, h, false);
        camera.resize(w, h);

        sizeChanged();

        gStats.inFlightFramesCount = _swapchain->getImagesCount();
        gStats.inFlightFramesCount = _device->inFlightFramesCount();
        gStats.width = w;
        gStats.height = h;
        gStats.activeThreads = threads::gThreadsCount.load(std::memory_order_acquire);
    }

    void Example::createRenderPasses() {
        const auto bytes = fileManager.readFile("descriptors/render_pass.json");

        engine::json::Json json{};
        std::string_view input(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        const auto err = engine::json::read_json(json, input);

        const auto depthFormat = _device->getSupportedDepthFormat(kDepthFormatTargetBits, false);
        const auto formats0 = engine::stl::array{engine::rhi::Format::eB8G8R8A8_Unorm};
        const auto formats1 = engine::stl::array{engine::rhi::Format::eR8G8B8A8_Unorm, depthFormat};

        gScreenRenderPass = graphicsService->getRenderPassManager().registerRenderPass(engine::parseRenderPass(json["screen"], formats0));
        gSceneRenderPass = graphicsService->getRenderPassManager().registerRenderPass(engine::parseRenderPass(json["scene"], formats1));

        { // gbuffer
            const auto formatsGBuffer = engine::stl::array {
                engine::rhi::Format::eR32_Sfloat,           // position linear depth
                engine::rhi::Format::eR8G8B8A8_Unorm,       // normal
                engine::rhi::Format::eR8G8B8A8_Unorm,       // albedo
                engine::rhi::Format::eR16G16B16A16_Sfloat,  // emissive
                engine::rhi::Format::eR8G8_Unorm,           // metalicRoughness
                depthFormat
            };

            gGbufferRenderPass = graphicsService->getRenderPassManager().registerRenderPass(engine::parseRenderPass(json["gBuffer"], formatsGBuffer));
        }

        { // blur
            const auto formatsEmissiveBlur = engine::stl::array{engine::rhi::Format::eR16G16B16A16_Sfloat};
            gBlurRenderPass = graphicsService->getRenderPassManager().registerRenderPass(engine::parseRenderPass(json["blur"], formatsEmissiveBlur));
        }

        // ssao
        ssao.createRenderPass(*_api, *_device);
    }

    void Example::loadShaders() {
        auto & shaderModulesManager = pipelinesManager->getShaderModulesManager();

        { // kImguiProgram
            auto const vBytes = fileManager.readFile("shaders/imgui.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/imgui.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("imgui.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("imgui.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }
        { // kPostEffectProgram
            auto const vBytes = fileManager.readFile("shaders/postEffect.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/postEffect.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("postEffect.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("postEffect.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kDebugProgram
            auto const vBytes = fileManager.readFile("shaders/debug.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/debug.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("debug.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("debug.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kSpritesProgram
            auto const vBytes = fileManager.readFile("shaders/sprite.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/sprite.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("sprite.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("sprite.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kMeshProgram
            auto const vBytes = fileManager.readFile("shaders/mesh.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/mesh.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("mesh.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("mesh.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        // { // kMeshSkeletalInstancedProgram
        //     auto const vBytes = fileManager.readFile("shaders/mesh_skeletal_instanced.vert.spv");
        //     auto const fBytes = fileManager.readFile("shaders/mesh.frag.spv");

        //     const auto & vsModule = shaderModulesManager.registerModule("mesh_skeletal_instanced.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
        //     const auto & fsModule = shaderModulesManager.registerModule("mesh.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

        //     _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}, {.dynamicDescriptorsMask = 0x0u}));
        // }

        { // kMeshInstancedProgram
            auto const vBytes = fileManager.readFile("shaders/mesh_instanced.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/mesh.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("mesh_instanced.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("mesh.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kComputeProgram
            auto const cBytes = fileManager.readFile("shaders/mesh_skin_compute.comp.spv");
            const auto & compModule = shaderModulesManager.registerModule("mesh_skin_compute.comp", engine::rhi::shaders::Stages::eCompute, cBytes);
            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{compModule.getView()}));
        }

        { // kMeshAfterComputeProgram
            auto const vBytes = fileManager.readFile("shaders/mesh_after_compute.vert.spv");

            const auto & vsModule = shaderModulesManager.registerModule("mesh_after_compute.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("mesh.frag", engine::rhi::shaders::Stages::eFragment, {});

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kSsaoProgram
            auto const vBytes = fileManager.readFile("shaders/ssao.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/ssao.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("ssao.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("ssao.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kEmissiveBlurProgram
            auto const vBytes = fileManager.readFile("shaders/gaussblur.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/gaussblur.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("gaussblur.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("gaussblur.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kMeshShadowProgram
            auto const vBytes = fileManager.readFile("shaders/mesh_instanced_shadow.vert.spv");
            const auto & vsModule = shaderModulesManager.registerModule("mesh_instanced_shadow.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView()}));
        }

        { // kMeshAfterComputeShadowProgram
            auto const vBytes = fileManager.readFile("shaders/mesh_after_compute_shadow.vert.spv");
            const auto & vsModule = shaderModulesManager.registerModule("mesh_after_compute_shadow.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView()}));
        }

        { // kMeshInstancedProgramNoPbr
            auto const vBytes = fileManager.readFile("shaders/mesh_instanced2.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/mesh2.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("mesh_instanced2.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("mesh2.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kMeshAfterComputeProgramNoPbr
            auto const vBytes = fileManager.readFile("shaders/mesh_after_compute2.vert.spv");

            const auto & vsModule = shaderModulesManager.registerModule("mesh_after_compute2.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("mesh2.frag", engine::rhi::shaders::Stages::eFragment, {});

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kSpritesProgram2
            auto const vBytes = fileManager.readFile("shaders/sprite.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/sprite2.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("sprite.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("sprite2.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kMapBuildingsProgram
            auto const vBytes = fileManager.readFile("shaders/building.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/building.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("building.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("building.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kMapBuildingsShadowsProgram
            auto const vBytes = fileManager.readFile("shaders/building_shadow.vert.spv");
            const auto & vsModule = shaderModulesManager.registerModule("building_shadow.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView()}));
        }

        { // kMapPolygonsProgram
            auto const vBytes = fileManager.readFile("shaders/polygons.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/polygons.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("polygons.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("polygons.frag", engine::rhi::shaders::Stages::eFragment, fBytes);

            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kMeshColorIdProgram
            auto const vBytes = fileManager.readFile("shaders/mesh_instanced_colorid.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/mesh_colorid.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("mesh_instanced_colorid.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("mesh_colorid.frag", engine::rhi::shaders::Stages::eFragment, fBytes);
            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kMeshAfterComputeColorIdProgram
            auto const vBytes = fileManager.readFile("shaders/mesh_after_compute_colorid.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/mesh_colorid.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("mesh_after_compute_colorid.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("mesh_colorid.frag", engine::rhi::shaders::Stages::eFragment, fBytes);
            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kTerrainTileProgram
            auto const vBytes = fileManager.readFile("shaders/terrain_tile.vert.spv");
            auto const fBytes = fileManager.readFile("shaders/terrain_tile.frag.spv");

            const auto & vsModule = shaderModulesManager.registerModule("terrain_tile.vert", engine::rhi::shaders::Stages::eVertex, vBytes);
            const auto & fsModule = shaderModulesManager.registerModule("terrain_tile.frag", engine::rhi::shaders::Stages::eFragment, fBytes);
            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{vsModule.getView(), fsModule.getView()}));
        }

        { // kTerrainTileComputeProgram
            auto const cBytes = fileManager.readFile("shaders/terrain_tile_compute.comp.spv");
            const auto & compModule = shaderModulesManager.registerModule("terrain_tile_compute.comp", engine::rhi::shaders::Stages::eCompute, cBytes);
            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{compModule.getView()}));
        }
        { // kTerrainTileComputeNormalsProgram
            auto const cBytes = fileManager.readFile("shaders/terrain_tile_compute_normals.comp.spv");
            const auto & compModule = shaderModulesManager.registerModule("terrain_tile_compute_normals.comp", engine::rhi::shaders::Stages::eCompute, cBytes);
            _programs.emplace_back(_api->createProgram(*_device, engine::stl::array{compModule.getView()}));
        }
    }
    
    void Example::createPipelines() {
        using namespace engine::rhi;

        //
        
        scene.emplace(*graphicsService, drawHelper, animationManager);
        //

        auto && screenRenderPass = graphicsService->getRenderPassManager().getRenderPass(gScreenRenderPass);
        auto && gbufferRenderPass = graphicsService->getRenderPassManager().getRenderPass(gGbufferRenderPass);
        auto && blurRenderPass = graphicsService->getRenderPassManager().getRenderPass(gBlurRenderPass);

        loadShaders();
        _imgui.createPipeline(*_api, *_device, _programs[kImguiProgram], screenRenderPass, 0u);
        drawHelper.createPipelines(
            *_api, *_device, 
            _programs[kDebugProgram], gbufferRenderPass, 
            5u, // attachmentsCount 
            2u, // colorAttachmentIdx
            0u, true);

        const auto bytes = fileManager.readFile("descriptors/pipelines.json");
        std::string_view input(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        engine::json::Json json{};
        const auto err = engine::json::read_json(json, input);

        // kPostEffectPipeline
        const GraphicsPipelineStatesInfo info0 = engine::parseGraphicsPipelineInfo(json["postEffect"]);
        _pipelines.emplace_back(_api->createGraphicsPipeline(*_device, screenRenderPass, _programs[kPostEffectProgram], info0, 0u));

        // kSsaoPipeline
        _pipelines.emplace_back(_api->createGraphicsPipeline(*_device, ssao.getRenderPass(), _programs[kSsaoProgram], info0, 0u));

        // kEmissiveBlurPipeline
        _pipelines.emplace_back(_api->createGraphicsPipeline(*_device, blurRenderPass, _programs[kEmissiveBlurProgram], info0, 0u));

        // kMapBuildingsPipeline
        const GraphicsPipelineStatesInfo info9 = engine::parseGraphicsPipelineInfo(json["map_buildings"]);
        g_mapGeometryCommonPipeline = _pipelines.emplace_back(_api->createGraphicsPipeline(*_device, gbufferRenderPass, _programs[kMapBuildingsProgram], info9, 0u)).get();
        // kMapAreaPipeline
        const GraphicsPipelineStatesInfo info10 = engine::parseGraphicsPipelineInfo(json["map_area"]);
        g_mapGeometryCommonAreaPipeline = _pipelines.emplace_back(_api->createGraphicsPipeline(*_device, gbufferRenderPass, _programs[kMapPolygonsProgram], info10, 0u)).get();
        
        // scene pipelines
        const GraphicsPipelineStatesInfo info2 = engine::parseGraphicsPipelineInfo(json["sprite_common"]);
        pipelinesManager->registerGraphicsPipeline(_api->createGraphicsPipeline(*_device, gbufferRenderPass, _programs[kSpritesProgram], info2, 0u));
        
        // skeletal mesh
        // const GraphicsPipelineStatesInfo info4 = engine::parseGraphicsPipelineInfo(json["mesh_skeletal"]);
        // pipelinesManager->registerGraphicsPipeline(_api->createGraphicsPipeline(*_device, gbufferRenderPass, _programs[kMeshSkeletalInstancedProgram], info4, 0u));
        
        // mesh
        const GraphicsPipelineStatesInfo info5 = engine::parseGraphicsPipelineInfo(json["mesh"]);
        pipelinesManager->registerGraphicsPipeline(_api->createGraphicsPipeline(*_device, gbufferRenderPass, _programs[kMeshInstancedProgram], info5, 0u));
        pipelinesManager->registerGraphicsPipeline(_api->createGraphicsPipeline(*_device, gbufferRenderPass, _programs[kMeshInstancedProgramNoPbr], info5, 0u));

        // compute
        // const uint32_t meshSkinComputePipeline = pipelinesManager->registerComputePipeline(_api->createComputePipeline(*_device, _programs[kComputeProgram]));
        // scene->assignCommonPipeline(meshSkinComputePipeline, engine::scene::Scene::CommonPipeline::Type::eMeshSkinCompute);

        { // mesh skin compute
            auto const cBytes = fileManager.readFile("shaders/mesh_skin_compute.comp.spv");
            pipelinesManager->createProgram("mesh_skin_compute", engine::stl::array{
                engine::graphics::ShaderModuleDescriptor{
                    .data = cBytes,
                    .name = "mesh_skin_compute.comp",
                    .stage = engine::rhi::shaders::Stages::eCompute
                }
            });
            scene->assignCommonPipeline(
                pipelinesManager->createComputePipeline("mesh_skin_compute"), 
                engine::scene::Scene::CommonPipeline::Type::eMeshSkinCompute
            );
        }

        const GraphicsPipelineStatesInfo info6 = engine::parseGraphicsPipelineInfo(json["mesh_skeletal_computed"]);
        pipelinesManager->registerGraphicsPipeline(_api->createGraphicsPipeline(*_device, gbufferRenderPass, _programs[kMeshAfterComputeProgram], info6, 0u));
        pipelinesManager->registerGraphicsPipeline(_api->createGraphicsPipeline(*_device, gbufferRenderPass, _programs[kMeshAfterComputeProgramNoPbr], info6, 0u));

        // shadow
        shadowMap = std::make_unique<engine::graphics::CascadeShadowMap>(*_api, *_device, 2048u, 2u, 16u, kNearFarPlane.x, kNearFarPlane.y);
        shadowMap->initCascadeSplits({0.95f, 0.4f, -290.0f});
        shadowMap->createRenderData();
        shadowMap->setDirection(glm::normalize(lightDir));

        // colorPicker
        colorPicker = std::make_unique<engine::graphics::ColorPicker>(
            *_api, *_device, _device->inFlightFramesCount(), 
            engine::vec2u{4u, 4u}, 
            // engine::rhi::ClearValue{
            //     engine::rhi::ClearColorValue{
            //         .uvalue = {
            //             0xff'ff'ff'ffu, 0u, 0u, 0u
            //         }
            //     }
            // },
            engine::rhi::ClearValue{0xff'ff'ff'ffu}, 
            // engine::rhi::Format::eR32_Uint
            engine::rhi::Format::eR8G8B8A8_Unorm
        );

        const auto depthFormat = _device->getSupportedDepthFormat(kDepthFormatTargetBits, false);
        colorPicker->createRenderPass2(depthFormat, engine::rhi::ImageAspectFlags::eDepth);
        // colorPicker->createRenderData();
        
        const GraphicsPipelineStatesInfo info7 = engine::parseGraphicsPipelineInfo(json["mesh_shadows"]);
        const uint32_t meshShadowPipeline = pipelinesManager->registerGraphicsPipeline(_api->createGraphicsPipeline(*_device, shadowMap->getRenderPass(), _programs[kMeshShadowProgram], info7, 0u));
        scene->assignCommonPipeline(meshShadowPipeline, engine::scene::Scene::CommonPipeline::Type::eMeshShadow);

        const GraphicsPipelineStatesInfo info8 = engine::parseGraphicsPipelineInfo(json["mesh_skin_shadows"]);
        const uint32_t meshSkinShadowPipeline = pipelinesManager->registerGraphicsPipeline(_api->createGraphicsPipeline(*_device, shadowMap->getRenderPass(), _programs[kMeshAfterComputeShadowProgram], info8, 0u));
        scene->assignCommonPipeline(meshSkinShadowPipeline, engine::scene::Scene::CommonPipeline::Type::eMeshSkinnedShadow);

        // sprite2
        pipelinesManager->registerGraphicsPipeline(_api->createGraphicsPipeline(*_device, gbufferRenderPass, _programs[kSpritesProgram2], info2, 0u));

        // kMapBuildingsShadowsPipeline
        const GraphicsPipelineStatesInfo info11 = engine::parseGraphicsPipelineInfo(json["map_buildings_shadows"]);
        g_mapGeometryShadowPipeline = _pipelines.emplace_back(_api->createGraphicsPipeline(*_device, shadowMap->getRenderPass(), _programs[kMapBuildingsShadowsProgram], info11, 0u)).get();

        // mesh colorIds
        const GraphicsPipelineStatesInfo info12 = engine::parseGraphicsPipelineInfo(json["mesh_colorId"]);
        const GraphicsPipelineStatesInfo info13 = engine::parseGraphicsPipelineInfo(json["mesh_skin_colorId"]);
        const uint32_t meshColorIdPipeline = pipelinesManager->registerGraphicsPipeline(_api->createGraphicsPipeline(*_device, colorPicker->getRenderPass(), _programs[kMeshColorIdProgram], info12, 0u));
        const uint32_t meshSkinColorIdPipeline = pipelinesManager->registerGraphicsPipeline(_api->createGraphicsPipeline(*_device, colorPicker->getRenderPass(), _programs[kMeshAfterComputeColorIdProgram], info13, 0u));
        scene->assignCommonPipeline(meshColorIdPipeline, engine::scene::Scene::CommonPipeline::Type::eMeshColorId);
        scene->assignCommonPipeline(meshSkinColorIdPipeline, engine::scene::Scene::CommonPipeline::Type::eMeshSkinColorId);

        // kTerrainTilePipeline
        const GraphicsPipelineStatesInfo info14 = engine::parseGraphicsPipelineInfo(json["terrain_tile"]);
        _pipelines.emplace_back(_api->createGraphicsPipeline(*_device, gbufferRenderPass, _programs[kTerrainTileProgram], info14, 0u));
        _pipelines.emplace_back(_api->createComputePipeline(*_device, _programs[kTerrainTileComputeProgram]));
        _pipelines.emplace_back(_api->createComputePipeline(*_device, _programs[kTerrainTileComputeNormalsProgram]));

        gTerrainPipeline = _pipelines.size() - 3u;
        gTerrainComputePipeline = _pipelines.size() - 2u;
        gTerrainComputeNormalsPipeline = _pipelines.size() - 1u;
        terrainTile.buildBuffers(*_api, *_device);

        //
        scene->addCustomDelegate(&terrainSceneDelegate);
        terrainSceneDelegate.buildBuffers(*_api, *_device, 32u, 32u);
        terrain.emplace(terrainSceneDelegate, *scene, 32u, 32u);

        { // terrainSceneDelegate drawPipeline
            { 
                auto const vBytes = fileManager.readFile("shaders/terrain.vert.spv");
                auto const fBytes = fileManager.readFile("shaders/terrain.frag.spv");
                pipelinesManager->createProgram("terrain_tiles_render", engine::stl::array{
                    engine::graphics::ShaderModuleDescriptor{
                        .data = vBytes,
                        .name = "terrain.vert",
                        .stage = engine::rhi::shaders::Stages::eVertex
                    },
                    engine::graphics::ShaderModuleDescriptor{
                        .data = fBytes,
                        .name = "terrain.frag",
                        .stage = engine::rhi::shaders::Stages::eFragment
                    }
                });

                const GraphicsPipelineStatesInfo info = engine::parseGraphicsPipelineInfo(json["terrain_tile"]);
                const uint32_t terrainDrawPipelineIdx = pipelinesManager->createGraphicsPipeline("terrain_tiles_render", gbufferRenderPass, info, 0u);
                terrainSceneDelegate.setPipeline(
                    pipelinesManager->getGraphicsPipeline(terrainDrawPipelineIdx).get(), 
                    g_map::TerrainSceneDelegate::PipelineId::eTilesDraw
                );
            }
            {
                auto const cBytes = fileManager.readFile("shaders/terrain_compute_normals.comp.spv");
                pipelinesManager->createProgram("terrain_normals_compute", engine::stl::array{
                    engine::graphics::ShaderModuleDescriptor{
                        .data = cBytes,
                        .name = "terrain_normals.comp",
                        .stage = engine::rhi::shaders::Stages::eCompute
                    }
                });
                const uint32_t terrainNormalsComputePipelineIdx = pipelinesManager->createComputePipeline("terrain_normals_compute");
                terrainSceneDelegate.setPipeline(
                    pipelinesManager->getComputePipeline(terrainNormalsComputePipelineIdx).get(), 
                    g_map::TerrainSceneDelegate::PipelineId::eNormalsCompute
                );
            }
        }
    }

    void ecs_test() {
        engine::ecs::TypeRegistry::register_types<int, double, char>(false);
        engine::ecs::TypeRegistry::register_types<uint16_t, double, uint8_t>(false);

        struct C0 {
            engine::vec3f p = {};
            C0(const engine::vec3f & p) : p(p) {}
            C0(float x, float y, float z) : p(x, y, z) {}
        };
        struct C1 {
            uint16_t health = 0u;
            C1(uint16_t h) : health(h) {}
        };
        struct C2 {
            engine::vec3f v = {};
            C2(const engine::vec3f & v) : v(v) {}
            C2(float x, float y, float z) : v(x, y, z) {}
        };

        // engine::ecs::TypeRegistry::register_types<C0, C2>(false);
        // engine::ecs::TypeRegistry::register_types<C1>(true);
        // engine::ecs::memory::ChunksArray chunks{engine::ecs::Mask::from_types<C0, C1, C2>()};
        // auto & chunk = chunks[0u];

        // LOG_I(
        //     "ecs chunk capacity: %u / %u / offsets: C0 = %u, C2 = %u", 
        //     chunk.capacity(), chunk.header().lastIndex, 
        //     chunk.offset_of<C0>(), chunk.offset_of<C2>()
        // );

        // chunk.memory_array_of<C0>()[3u] = {1.0f, 0.0f, 23.5f};
        // chunk.memory_array_of<C0>()[4u] = {4.0f, 2.0f, 777.5f};
        // chunk.memory_array_of<C0>()[5u] = {1.0f, 3.0f, 23.5f};

        // const engine::vec3f & v0 = chunk.memory_array_of<C0>()[4u].p;
        // LOG_I("v = {%f, %f, %f}", v0.x, v0.y, v0.z);

        // chunk.enlarge(2u);
        // chunk.emplace_object(0u, C1{100u});
        // chunk.emplace_object(1u, C1{128u});

        // //chunk.erase(0u);
        // // chunk.erase_object<C1>(0u);

        // LOG_I("v1 = %u", chunk.array_of<C1>()[0u].health);

        // LOG_I(
        //     "types meta test:\n%d, %d, %d\n%d, %d, %d", 
        //     engine::ecs::TypeRegistry::info(0u).size, 
        //     engine::ecs::TypeRegistry::info(1u).size, 
        //     engine::ecs::TypeRegistry::info(2u).size,
        //     engine::ecs::TypeRegistry::info<char>().size, 
        //     engine::ecs::TypeRegistry::info<double>().size, 
        //     engine::ecs::TypeRegistry::info<uint16_t>().size
        // );

        /////////////////
        // {
        //     using namespace engine::ecs;
        //     memory::ChunkPool pool;
        //     Archetype archetype{pool, engine::ecs::Mask::from_types<C0, C1, C2>()};

        //     Entity e0{
        //         .index = 0u,
        //         .generation = 0u
        //     };
        //     Entity e1{
        //         .index = 1u,
        //         .generation = 0u
        //     };
        //     Entity e2{
        //         .index = 2u,
        //         .generation = 0u
        //     };

        //     const auto eidx0 = archetype.add_entity(e0);
        //     const auto eidx1 = archetype.add_entity(e1);
        //     const auto eidx2 = archetype.add_entity(e2);

        //     auto & p0 = archetype.component<C0>(eidx0);
        //     auto & v0 = archetype.component<C2>(eidx0);
        //     const auto & h0 = archetype.component<C1>(eidx0);
        //     p0.p = {0.0f, 0.0f, 0.0f};
        //     v0.v = {10.0f, 0.0f, 0.0f};

        //     archetype.pass<C0, C2>([](auto & p, auto & v) noexcept {
        //         p.p += v.v * 0.016f;
        //     });

        //     archetype.pass<C1>([](auto & h) noexcept {
        //         h.health += 123u;
        //     });

        //     archetype.pass<C1>([](auto & h) noexcept {
        //         h.health += 123u;
        //     });

        //     archetype.mark_remove(eidx1);
        //     //archetype.flush_removals();

        //     const auto eidx3 = archetype.add_entity(e2);
        
        //     LOG_I("h1 = %u (%d ; %d)", h0.health, eidx2, eidx3);
        // }
        // /////////////////
        // const auto mask = engine::ecs::createMask<int, double, char>();
        // const auto mask2 = engine::ecs::createMask<double, char>();

        {
            using namespace engine::ecs;

            TypeRegistry::register_types<C0, C1, C2>();
            TypeRegistry::track_changes<C1>();

            World world;

            world.begin_frame();

            auto e0 = world.createEntity();
            auto e1 = world.createEntity();

            const auto & l0 = world.setComponents(e0, C0{0.0f, 0.0f, 0.0f}, C1{123u}, C2{10.0f, 0.0f, 0.0f});
            const auto & l1 = world.setComponents(e1, C0{0.0f, 0.0f, 0.0f}, C2{1.0f, 0.0f, 0.0f});

            world.end_frame();

            // const auto mask = Mask::from_types<C0, C1, C2>();
            // auto * archetype = world.archetype(mask);
            // auto * archetype = world.archetype<C0, C1, C2>();
            // archetype->pass<C0, C2>([](auto & p, auto & v) noexcept {
            //     p.p += v.v * 0.016f;
            // });

            // world.archetype<C0, C2>()->pass<C0, C2>([](auto & p, auto & v) noexcept {
            //     p.p += v.v * 1.0f;
            // });

            world.query<C0, const C2>(Without<C1>{}, [](auto & p, const auto & v) noexcept {
                p.p += v.v * 2.0f;
            });
            world.query<C0, const C2>([](auto & p, const auto & v) noexcept {
                p.p += v.v * 0.016f;
            });

            world.query<C1>([](C1 & h) noexcept {
                h.health += 77u;
            });
            world.query<const C1>([](const C1 & h) noexcept {
                LOG_I("health = %u ", h.health);
            });
            
            const auto & h0 = world.component<C1>(e0).health;
            const auto & p0 = world.component<C0>(e0).p;
            const auto & p1 = world.component<C0>(e1).p;
            LOG_I("h0 = %u ; v0 = (%f,%f,%f) ; v1 = (%f,%f,%f))", h0, p0.x, p0.y, p0.z, p1.x, p1.y, p1.z);
        }
    }

    void Example::createDefaultResources() {

        ecs_test();

        using namespace engine::rhi;
        using namespace engine::graphics;

        auto * commandPool = _device->acquireCommandPool(engine::rhi::queue_flags::transfer);
        auto tmpCommandList = _api->createCommandList(commandPool, engine::rhi::CommandBufferLevel::ePrimary);

        tmpCommandList->begin(engine::rhi::CommandBufferUsageFlags::eOne_Time_Submit);

        // first reset _queryPool, before use it
        const auto inflightFrames = _device->inFlightFramesCount();
        for (size_t i = 0u; i < inflightFrames; ++i) {
            tmpCommandList->resetQueryPool(_queryPool.get(), i * 2u, 2u);
        }

        // textureManager resources
        textureManager->createDefaultResources(tmpCommandList);

        ////
        // test cubemap
        // const auto imageBytes0 = fileManager.readFile("assets/skybox/back.jpg");
        const auto imageBytes0 = fileManager.readFile("assets/interrior2/2.jpg");
        auto textureData0 = engine::graphics::parseTextureData(imageBytes0, {
                .flags = engine::graphics::TextureFlags::eAllowSrgbColorSpace
            }
        );

        // const auto imageBytes1 = fileManager.readFile("assets/skybox/front.jpg");
        const auto imageBytes1 = fileManager.readFile("assets/interrior2/0.jpg");
        auto textureData1 = engine::graphics::parseTextureData(imageBytes1, {
                .flags = engine::graphics::TextureFlags::eAllowSrgbColorSpace
            }
        );

        // const auto imageBytes2 = fileManager.readFile("assets/skybox/right.jpg");
        const auto imageBytes2 = fileManager.readFile("assets/interrior2/6.jpg");
        auto textureData2 = engine::graphics::parseTextureData(imageBytes2, {
                .flags = engine::graphics::TextureFlags::eAllowSrgbColorSpace
            }
        );

        // const auto imageBytes3 = fileManager.readFile("assets/skybox/left.jpg");
        const auto imageBytes3 = fileManager.readFile("assets/interrior2/5.jpg");
        auto textureData3 = engine::graphics::parseTextureData(imageBytes3, {
                .flags = engine::graphics::TextureFlags::eAllowSrgbColorSpace
            }
        );

        // const auto imageBytes4 = fileManager.readFile("assets/skybox/up.jpg");
        const auto imageBytes4 = fileManager.readFile("assets/interrior2/4.jpg");
        auto textureData4 = engine::graphics::parseTextureData(imageBytes4, {
                .flags = engine::graphics::TextureFlags::eAllowSrgbColorSpace
            }
        );

        // const auto imageBytes5 = fileManager.readFile("assets/skybox/down.jpg");
        const auto imageBytes5 = fileManager.readFile("assets/interrior2/3.jpg");
        auto textureData5 = engine::graphics::parseTextureData(imageBytes5, {
                .flags = engine::graphics::TextureFlags::eAllowSrgbColorSpace
            }
        );

        engine::graphics::convertTextureDataFormat(engine::rhi::Format::eR8G8B8A8_Srgb, textureData0);
        engine::graphics::convertTextureDataFormat(engine::rhi::Format::eR8G8B8A8_Srgb, textureData1);
        engine::graphics::convertTextureDataFormat(engine::rhi::Format::eR8G8B8A8_Srgb, textureData2);
        engine::graphics::convertTextureDataFormat(engine::rhi::Format::eR8G8B8A8_Srgb, textureData3);
        engine::graphics::convertTextureDataFormat(engine::rhi::Format::eR8G8B8A8_Srgb, textureData4);
        engine::graphics::convertTextureDataFormat(engine::rhi::Format::eR8G8B8A8_Srgb, textureData5);

        engine::stl::array<engine::graphics::TextureLayerData, 6u> layers;
        layers[0u] = std::move(textureData0.data);
        layers[1u] = std::move(textureData1.data);
        layers[2u] = std::move(textureData2.data);
        layers[3u] = std::move(textureData3.data);
        layers[4u] = std::move(textureData4.data);
        layers[5u] = std::move(textureData5.data);

        interriorCubeMapImage = textureManager->generateImage(engine::rhi::Format::eR8G8B8A8_Srgb, textureData0.metaInfo.size, engine::graphics::TextureFlags::eNone, layers, 
            engine::rhi::ImageCreateFlags::eCube_Compatible, *tmpCommandList);

        const auto & [imageHandler, isNew] = textureManager->addImage("interriorCubeMapImage");
        textureManager->getImageHandler("interriorCubeMapImage")->image = interriorCubeMapImage;
        ////

        //
        {
            auto const modelIdx = loadModelAsync(
                *_api, *_device,
                _renderThread,
                fileManager,
                *modelManager,
                *textureManager,
                animationManager,
                "model", 
                "assets/models/",
                "model2.glb",
                [](uint32_t modelIndex) {
                    engine::scene::MeshPipelines pipelines = {
                        .commonPipeline = 1u, 
                        .skeletalPipeline = 3u
                    };

                    auto const animId = animationManager.getAnimationIndex("model_anim0");
                    for (size_t i = 0u; i < 500u; ++i) {
                        const auto colorId = gColorId++;
                        auto * meshRoot = engine::scene::createNodeWithSkeletalMesh(*scene, *modelManager, modelIndex, 
                            engine::scene::Bounds::Type::eCube, pipelines, 
                            {.size = {0.47f, 0.47f, 0.47f}, .type = engine::scene::ObjectSizeLayout::Type::eMin},
                            i == 5u ? -1 : 0u, colorId);
                        selectableNodes.emplace(colorId, meshRoot);
                        
                        // meshRoot->childAt(0u)->getAttachment(1u)->setHidden(true);

                        meshRoot->setRotation(engine::vec3f(engine::pi2, 0.0f, engine::common::random(-engine::pi, engine::pi)));
                        meshRoot->setPosition(engine::vec3f(-2.0f + i % 20 * 0.5f, 0.0f + i / 20 * -0.5f, 0.0f));

                        if (auto * skeleton = static_cast<engine::scene::Skeleton *>(meshRoot->getAttachment())) {
                            if (i == 5u) {
                                auto * handBone = skeleton->node(15u);
                                swordNode->removeFromParent();
                                handBone->addChild(swordNode);
                                meshRoot->setRotation(engine::vec3f(engine::pi2, 0.0f, 0.25f));
                                // meshRoot->childAt(0u)->getAttachment(1u)->setHidden(true);
                            }

                            auto * anim0 = scene->createAnimInfo<engine::scene::SkeletalAnimation>(animId, engine::common::random(0.25f, 1.7f));
                            // anim0->current.speed = i == 5u ? 1.5f: 1.0f;
                            scene->destroyAnimInfo(skeleton->setAnimation(anim0));
                        }

                        sceneWorldRoot->addChild(meshRoot);
                    }
                }
            );
        }

        {
            auto const modelIdx = loadModelAsync(
                *_api, *_device,
                _renderThread,
                fileManager,
                *modelManager,
                *textureManager,
                animationManager,
                "scene", 
                "assets/models/1/",
                "scene.gltf",
                [](uint32_t modelIndex) {
                    engine::scene::MeshPipelines pipelines = {
                        .commonPipeline = 2u, 
                        .skeletalPipeline = 4u
                    };

                    auto * meshRoot = engine::scene::createNodeWithSkeletalMesh(*scene, *modelManager, modelIndex, 
                            engine::scene::Bounds::Type::eCube, pipelines, 
                            {.size = {6.5f, 6.5f, 6.5f}, .type = engine::scene::ObjectSizeLayout::Type::eMin});

                    meshRoot->setRotation(engine::vec3f(engine::pi2, 0.0f, 0.0f));
                    meshRoot->setPosition(engine::vec3f(0.0f, 4.0f, 0.0f));
                    sceneWorldRoot->addChild(meshRoot);
                }
            );
        }

        {
            auto const modelIdx = loadModelAsync(
                *_api, *_device,
                _renderThread,
                fileManager,
                *modelManager,
                *textureManager,
                animationManager,
                "wheel", 
                "assets/models/",
                "snowball_compressed.glb",
                [](uint32_t modelIndex) {
                    engine::scene::MeshPipelines pipelines = {
                        .commonPipeline = 2u, 
                        .skeletalPipeline = 4u
                    };
                    auto * meshRoot = engine::scene::createNodeWithSkeletalMesh(*scene, *modelManager, modelIndex, 
                        engine::scene::Bounds::Type::eCube, pipelines,
                        {.size = {3.5f, 3.5f, 3.5f}, .type = engine::scene::ObjectSizeLayout::Type::eMin});

                    if (auto * skeleton = static_cast<engine::scene::Skeleton *>(meshRoot->getAttachment())) {
                        auto const animId = animationManager.getAnimationIndex("wheel_anim0");
                        auto * anim = scene->createAnimInfo<engine::scene::SkeletalAnimation>(animId, engine::common::random(0.25f, 1.7f));
                        scene->destroyAnimInfo(skeleton->setAnimation(anim));
                    }

                    meshRoot->setRotation(engine::vec3f(engine::pi2, 0.0f, engine::pi2));
                    meshRoot->setPosition(engine::vec3f(-3.0f, 2.0f, 0.0f));
                    sceneWorldRoot->addChild(meshRoot);
                }
            );
        }

        {
            auto const modelIdx = loadModelAsync(
                *_api, *_device,
                _renderThread,
                fileManager,
                *modelManager,
                *textureManager,
                animationManager,
                "buster_drone", 
                "assets/models/",
                "buster_drone_packed.glb",
                [](uint32_t modelIndex) {
                    engine::scene::MeshPipelines pipelines = {
                        .commonPipeline = 1u, 
                        .skeletalPipeline = 3u
                    };
                    auto const animId = animationManager.getAnimationIndex("buster_drone_anim0");
                    for (uint8_t i = 0u; i < 20u; ++i) {
                        const auto colorId = gColorId++;
                        auto * meshRoot = engine::scene::createNodeWithSkeletalMesh(*scene, *modelManager, modelIndex, 
                            engine::scene::Bounds::Type::eCube, pipelines, 
                            {.size = {1.5f, 1.5f, 1.5f}, .type = engine::scene::ObjectSizeLayout::Type::eMin}, 0, colorId);
                        selectableNodes.emplace(colorId, meshRoot);

                        if (auto * skeleton = static_cast<engine::scene::Skeleton *>(meshRoot->getAttachment())) {
                            auto * anim = scene->createAnimInfo<engine::scene::SkeletalAnimation>(animId, engine::common::random(0.25f, 1.7f));
                            scene->destroyAnimInfo(skeleton->setAnimation(anim));
                        }

                        meshRoot->setRotation(engine::vec3f(engine::pi2, 0.0f, engine::common::random(-3.14f, 3.14f)));
                        meshRoot->setPosition(engine::vec3f(-5.5f + i % 2 * 1.5f, 0.0f - i / 2 * 1.5f, 0.4126f));
                        sceneWorldRoot->addChild(meshRoot);
                    }
                }
            );
        }

        {
            auto const modelIdx = loadModelAsync(
                *_api, *_device,
                _renderThread,
                fileManager,
                *modelManager,
                *textureManager,
                animationManager,
                "chaman", 
                "assets/models/chaman/",
                "scene.gltf",
                [](uint32_t modelIndex) {
                    engine::scene::MeshPipelines pipelines = {
                        .commonPipeline = 1u, 
                        .skeletalPipeline = 3u
                    };
                    auto const animId = animationManager.getAnimationIndex("chaman_anim2");
                    auto const animId0 = animationManager.getAnimationIndex("chaman_anim1");

                    //printf("animIds : %d x %d\n", animId, animId0);
                    for (uint16_t i = 0u; i < 500u; ++i) {
                        const auto colorId = gColorId++;
                        auto * meshRoot = engine::scene::createNodeWithSkeletalMesh(*scene, *modelManager, modelIndex, 
                            engine::scene::Bounds::Type::eCube, pipelines,
                            {.size = {0.47f, 0.47f, 0.47f}, .type = engine::scene::ObjectSizeLayout::Type::eMin}, 0, colorId);
                        selectableNodes.emplace(colorId, meshRoot);

                        if (auto * skeleton = static_cast<engine::scene::Skeleton *>(meshRoot->getAttachment())) {
                            auto * anim = scene->createAnimInfo<engine::scene::SkeletalAnimation>(animId, engine::common::random(0.25f, 1.7f), 
                                1.0f, engine::scene::AnimSwitchType::eByTime);
                            scene->destroyAnimInfo(skeleton->setAnimation(anim));
                        }

                        meshRoot->setRotation(engine::vec3f(engine::pi2, 0.0f, engine::common::random(-engine::pi, engine::pi)));
                        meshRoot->setPosition(engine::vec3f(8.5f + i % 20 * 0.5f, 0.0f + i / 20 * -0.5f, 0.0f));
                        sceneWorldRoot->addChild(meshRoot);
                    }
                }
            );
        }

        {
            auto const modelIdx = loadModelAsync(
                *_api, *_device,
                _renderThread,
                fileManager,
                *modelManager,
                *textureManager,
                animationManager,
                "cathedral", 
                "assets/models/",
                "St_Basils_Cathedral.glb",
                [](uint32_t modelIndex) {
                    engine::scene::MeshPipelines pipelines = {
                        .commonPipeline = 2u, 
                        .skeletalPipeline = 4u
                    };
                    auto * meshRoot = engine::scene::createNodeWithSkeletalMesh(*scene, *modelManager, modelIndex, 
                        engine::scene::Bounds::Type::eCube, pipelines,
                        {.size = {4.5f, 4.5f, 4.5f}, .type = engine::scene::ObjectSizeLayout::Type::eMin});

                    meshRoot->setRotation(engine::vec3f(engine::pi2, 0.0f, engine::pi2));
                    meshRoot->setPosition(engine::vec3f(10.0f, 4.0f, 0.0f));
                    sceneWorldRoot->addChild(meshRoot);
                }
            );
        }

        {
            auto const modelIdx = loadModelAsync(
                *_api, *_device,
                _renderThread,
                fileManager,
                *modelManager,
                *textureManager,
                animationManager,
                "windmill", 
                "assets/models/windmill/",
                "scene.gltf",
                [](uint32_t modelIndex) {
                    engine::scene::MeshPipelines pipelines = {
                        .commonPipeline = 1u, 
                        .skeletalPipeline = 3u
                    };
                    auto * meshRoot = engine::scene::createNodeWithSkeletalMesh(*scene, *modelManager, modelIndex, 
                        engine::scene::Bounds::Type::eCube, pipelines,
                        {.size = {3.5f, 3.5f, 3.5f}, .type = engine::scene::ObjectSizeLayout::Type::eMin});

                    if (auto * skeleton = static_cast<engine::scene::Skeleton *>(meshRoot->getAttachment())) {
                        auto const animId = animationManager.getAnimationIndex("windmill_anim0");
                        auto * anim = scene->createAnimInfo<engine::scene::SkeletalAnimation>(animId, engine::common::random(0.25f, 1.7f));
                        scene->destroyAnimInfo(skeleton->setAnimation(anim));
                    }

                    meshRoot->setRotation(engine::vec3f(engine::pi2, 0.0f, 0.0f));
                    meshRoot->setPosition(engine::vec3f(-7.0f, 2.0f, -0.1f));
                    sceneWorldRoot->addChild(meshRoot);
                }
            );
        }

        textureManager->generateGpuData(tmpCommandList);
        //

        {
            // atlas test
            const auto imageBytes = fileManager.readFile("assets/atlases/hero-pma.png");
            const auto textureData = engine::graphics::parseTextureData(imageBytes, {
                                .flags = engine::graphics::TextureFlags::eAllowSrgbColorSpace
                            });

            using namespace engine::rhi;
            const auto imageInfo = ImageInfo{
                ImageUsageFlags::eSampled | ImageUsageFlags::eTransfer_Dst,
                textureData.metaInfo.format, {textureData.metaInfo.size.x, textureData.metaInfo.size.y, 1u}
            };

            auto image = _api->createImage(*_device, imageInfo);
            const auto stagingSize = textureData.data[0u].size();
            engine::graphics::StagingBuffer staging{*_api, *_device, stagingSize};
            
            auto * imgData = staging.map();
            std::memcpy(imgData, textureData.data[0u].data(), stagingSize);
            staging.flush();

            tmpCommandList->copyBuffer2Image(staging.getBuffer(), image, 
                {
                    .bufferOffset = 0u,
                    .bufferRowLength = 0u,
                    .bufferImageHeight = 0u,
                    .imageSubresource = {.aspectMask = engine::rhi::ImageAspectFlags::eColor},
                    .imageOffset = {0u, 0u, 0u},
                    .imageExtent = image->getExtent()
                }
            );

            auto const atlasBytes = fileManager.readFile("assets/atlases/hero-pma.atlas");
            auto frames = engine::graphics::FramesParser::loadFramesSpine(atlasBytes, {0u, 0u}, "hero_");

            textureManager->addFrames(frames, image);
        }

        if (1) {
            // atlas test2
            // auto const imageBytes = fileManager.readFile("assets/atlases/fire2.png");
            const auto imageBytes = fileManager.readFile("assets/atlases/explosion2.png");
            const auto textureData = engine::graphics::parseTextureData(imageBytes, {
                                .flags = engine::graphics::TextureFlags::eAllowSrgbColorSpace
                            }
                        );

            using namespace engine::rhi;
            const auto imageInfo = ImageInfo{
                ImageUsageFlags::eSampled | ImageUsageFlags::eTransfer_Dst,
                textureData.metaInfo.format, {textureData.metaInfo.size.x, textureData.metaInfo.size.y, 1u}
            };

            auto image = _api->createImage(*_device, imageInfo);
            const auto stagingSize = textureData.data[0u].size();
            engine::graphics::StagingBuffer staging{*_api, *_device, stagingSize};
            
            auto * imgData = staging.map();
            std::memcpy(imgData, textureData.data[0u].data(), stagingSize);
            staging.flush();

            tmpCommandList->copyBuffer2Image(staging.getBuffer(), image, 
                {
                    .bufferOffset = 0u,
                    .bufferRowLength = 0u,
                    .bufferImageHeight = 0u,
                    .imageSubresource = {.aspectMask = engine::rhi::ImageAspectFlags::eColor},
                    .imageOffset = {0u, 0u, 0u},
                    .imageExtent = image->getExtent()
                }
            );

            auto frames = engine::graphics::FramesParser::generateFrames({8u, 6u}, "explosion_");
            // auto frames = engine::graphics::FramesParser::generateFrames({6u, 6u}, "explosion_");
            textureManager->addFrames(frames, image);

            {
                engine::stl::vector<std::string> animFrames;
                animFrames.reserve(48u);
                for (size_t i = 0u; i < 48u; ++i) {
                    animFrames.emplace_back(engine::fmt_string("explosion_%d", i));
                }

                // animFrames.reserve(36u);
                // for (size_t i = 0u; i < 36u; ++i) {
                //     animFrames.emplace_back(engine::fmt_string("explosion_%d", i));
                // }

                animationManager.registerAnimation("anim0", engine::scene::FramesSequence(*textureManager, animFrames));
            }
        }

        //
        ssao.createConstResources(*_api, *_device, *tmpCommandList, 
            {
                .kernelSize = kSsaoKernelSize,
                .noiseDim = kSsaoNoiseDim
            }
        );
        //

        // create post buffers and default image
        BufferInfo bufferInfo {
            BufferUsageFlags::eVertex_Buffer | BufferUsageFlags::eTransfer_Dst,
            MemoryPropertyFlags::eDeviceLocal
        };

        _postPositions = _api->createBuffer(*_device, bufferInfo, sizeof(engine::stl::array<float, 2u>) * 4u);

        bufferInfo.usage = BufferUsageFlags::eIndex_Buffer | BufferUsageFlags::eTransfer_Dst;
        _postIndices = _api->createBuffer(*_device, bufferInfo, sizeof(uint16_t) * 6u);

        // staging buffer for vtx, idx, image;
        constexpr auto stagingSize = sizeof(engine::stl::array<float, 2u>) * 4u + sizeof(uint16_t) * 6u + sizeof(uint32_t) * 4u;
        StagingBuffer staging{*_api, *_device, stagingSize};
        
        std::byte * memory = staging.map();
        const auto vtxOffset = staging.requestBytes(sizeof(engine::stl::array<float, 2u>) * 4u);
        const auto idxOffset = staging.requestBytes(sizeof(uint16_t) * 6u);

        auto * vtxData = reinterpret_cast<engine::stl::array<float, 2u>*>(memory + vtxOffset);
        auto * idxData = reinterpret_cast<uint16_t*>(memory + idxOffset);

        vtxData[0] = {-1.0, -1.0}; vtxData[1] = {-1.0, 1.0};
        vtxData[2] = {1.0, 1.0}; vtxData[3] = {1.0, -1.0}; 
        
        idxData[0] = 0u; idxData[1] = 1u; idxData[2] = 2u;
        idxData[3] = 0u; idxData[4] = 2u; idxData[5] = 3u;

        staging.flush();
        staging.unmap();
        // staging buffer works complete

        tmpCommandList->copyBuffer2Buffer(staging.getBuffer(), _postPositions, 
            {.srcOffset = vtxOffset, .dstOffset = 0u, .size = _postPositions->sizeInBytes()});
        tmpCommandList->copyBuffer2Buffer(staging.getBuffer(), _postIndices, 
            {.srcOffset = idxOffset, .dstOffset = 0u, .size = _postIndices->sizeInBytes()});
        
        //
        terrainTile.buildGeometry(*tmpCommandList);
        terrainTile.setGraphicsPipeline(_pipelines[gTerrainPipeline].get());
        terrainTile.setComputeHeightPipeline(_pipelines[gTerrainComputePipeline].get());
        terrainTile.setComputeNormalsPipeline(_pipelines[gTerrainComputeNormalsPipeline].get());

        {
            const auto imageBytes = fileManager.readFile("assets/heightmap2.png");
            const auto textureData = engine::graphics::parseTextureData(imageBytes, {});

            terrainSceneDelegate.uploadHeightData(*tmpCommandList, textureData.metaInfo.format, 0u, 
                textureData.data[0u], {0u, 0u}, {1024u, 1024u});

        }

        tmpCommandList->end();
        tmpCommandList->record(0u);

        auto lists = engine::stl::array{tmpCommandList.get()};
        auto fence = _api->createFence(*_device, FenceCreateFlags::eUnsignaled);
        bool const submitted = _renderQueue->submit(0u, engine::stl::array{
            engine::rhi::runtime::Queue::SubmitInfo {
                .w8Semaphores = {},
                .w8DstStages = {},
                .signalSemaphores = {},
                .lists = lists
            }
        }, fence);

        _renderQueue->waitSubmit(0u, UINT64_MAX, fence);
        _api->destroyFence(*_device, fence);
        tmpCommandList = nullptr;

        // scene
        if (true) {
            using namespace engine;
            sceneWorldRoot = scene->createNode();
            scene->rootNode()->addChild(sceneWorldRoot);

            {
                auto * object = scene->createObject<engine::scene::CustomSceneObject>(gTerrainTileRenderer, terrainTile);
                const float tileSize = static_cast<float>(terrainTile.getSize());

                auto * node = scene->createNode();
                node->setScale(engine::vec3f{6.0f});
                node->setPivot({tileSize * 0.5f, tileSize * 0.5f, 0.0f}); // center of tile
                node->setPosition(engine::vec3f(16.0f, 20.0f, 4.0f));
                
                node->setBounds(
                    engine::scene::Bounds::createCube(
                        engine::vec3f{tileSize, tileSize, -0.5f}, 
                        engine::vec3f{0.0f, 0.0f, 0.5f}
                    )
                );

                engine::scene::attachObjectToNode(*object, *node);
                sceneWorldRoot->addChild(node);
            }

            auto m0 = engine::make_matrix(0.5F);
            engine::rotate_matrix_z(m0, 1.57f);
            m0[3] = {1.0f, 0.0f, 0.0f, 1.0f};

            auto m1 = engine::make_matrix(0.75F);
            m1[3] = {1.5f, 0.0f, 0.0f, 1.0f};

            engine::rotate_matrix_y(m0, -0.76f);
            m0[3] = {-1.0f, 2.0f, 0.0f, 1.0f};

            auto * node3 = scene->createNode();
            node3->setScale(engine::vec3f{0.01f});
            node3->setRotation(engine::vec3f{1.0f, 0.0f, 0.0f});
            node3->setPosition(engine::vec3f(3.5f, 1.0f, 0.0f));

            auto m2 = engine::make_matrix(0.01F);
            auto * sprite = scene->createObject<engine::scene::Sprite>(textureManager->findFrame("hero_head"), 0u);
            engine::scene::attachObjectToNode(*sprite, *node3);
            sprite->setOrder(1u);

            m2[1][1] *= -1.0f;
            m2[3] = {0.0f, -0.2f, 0.5f, 1.0f};
            auto * node4 = scene->createNode();
            node4->setRotation(engine::vec3f{1.57f, 0.2f, 3.0f});
            node4->setScale(0.015f);
            node4->setPosition(engine::vec3f(0.57f, 0.05f, -0.85f));

            auto * sprite2 = scene->createObject<engine::scene::Sprite>(textureManager->findFrame("hero_sword"), 0u);
            engine::scene::attachObjectToNode(*sprite2, *node4);
            sprite2->setOrder(1u);

            sceneWorldRoot->addChild(node3);

            swordNode = node4;
            sceneWorldRoot->addChild(node4);

            testDummyNode = scene->createNode();
            auto * dummy0 = scene->createObject<engine::scene::Dummy>();
            engine::scene::attachObjectToNode(*dummy0, *testDummyNode);

            {
                m2[0][0] *= 0.25f;
                m2[1][1] *= -0.25f;

                auto const animId = animationManager.getAnimationIndex("anim0");

                for (size_t i = 0u; i < 10u; ++i) {
                    for (size_t j = 0u; j < 10u; ++j) {
                        auto * node5 = scene->createNode();
                        node5->setScale(engine::vec3f{0.0025f});
                        node5->setPosition(engine::vec3f{-14.0f + static_cast<float>(i) * 0.75f, -1.0f - static_cast<float>(j) * 0.75f, 0.001f});

                        const auto & frame3 = textureManager->findFrame("explosion_33");
                        auto * sprite3 = scene->createObject<engine::scene::Sprite>(frame3, 0u);
                        engine::scene::attachObjectToNode(*sprite3, *node5);
                        sprite3->setOrder(1);
                        sprite3->setEmissive(0.5f);
                        auto * anim0 = scene->createAnimInfo<engine::scene::FramesSequence>(animId, engine::common::random(0.25f, 1.7f));
                        scene->destroyAnimInfo(sprite3->setAnimation(anim0));
                        
                        sceneWorldRoot->addChild(node5);
                    }
                }
            }
            
            { // floor
                auto * node = scene->createNode();
                node->setPivot({30.0f, 30.0f, 0.0f});
                node->setPosition({0.0f, 0.0f, 0.0f});

                // "assets/vulkan_11_rgba.ktx"
                // "assets/2d_bc7.ktx2"
                // "assets/asphalt-7.jpg"
                // "assets/grass3.png"
                // "assets/images.png"

                // const auto * imageHandler = loadImageAsync(*_device, fileManager, *textureManager, "asyncTest", "assets/ground0.jpg", 
                //     engine::graphics::TextureFlags::eAllowSrgbColorSpace | engine::graphics::TextureFlags::eUseMipMaps);

                // const auto imageBytes = fileManager.readFile("assets/ground0.jpg");
                // auto textureData = engine::graphics::parseTextureData(imageBytes, {
                //         .flags = engine::graphics::TextureFlags::eNone
                //     }
                // );
                
                // auto bc7Bytes = engine::graphics::compressToBC(
                //     textureData.data[0u].data(), textureData.metaInfo.bitsPerPixel / 8u, 
                //     textureData.metaInfo.size.x, textureData.metaInfo.size.y, 
                //     engine::graphics::BC_Compression::eBC7
                // );
                // fileManager.getFileSystem("common_fs0")->writeFile("assets/ground0.bc7", bc7Bytes.data(), bc7Bytes.size());

                // const auto * imageHandler = loadRawImageAsync(
                //     *_device, fileManager, *textureManager, 
                //     "asyncTest", "assets/ground0.bc7", 
                //      engine::graphics::TextureFlags::eNone, 
                //      engine::rhi::Format::eBC7_Srgb_Block,
                //      engine::vec3u{textureData.metaInfo.size.x, textureData.metaInfo.size.y, 1u});

                const auto frame = engine::graphics::ImageFrame2D{
                    textureManager->getDefaultImageHandler(), 
                    engine::graphics::Frame2D{.uvMin = {0.0f, 0.0f}, .uvMax = {60.0f, 60.0f}}
                };

                auto * sprite = scene->createObject<engine::scene::Sprite>(frame, 0u);
                sprite->setSize({60.0f, 60.0f});
                engine::scene::attachObjectToNode(*sprite, *node);
                sprite->setFilter(engine::scene::SpriteTextureFilter::eNearest);
                sprite->setOrder(0);

                sceneWorldRoot->addChild(node);

                //
                auto * terrainNode = terrain->getNode();
                terrainNode->setPosition({-150.0f, 0.0f, 0.0f});
                terrainNode->setScale(engine::vec3f{0.2f, 0.2f, 0.035f});
                testDummyNode->setScale(0.1f / terrainNode->getScale());
                terrainNode->addChild(testDummyNode);
                sceneWorldRoot->addChild(terrainNode);
            }

            { // test

                {
                    // auto * node = scene->createNode();
                    // node->setPosition(engine::vec3f{17.165f, 12.2f, 0.0f});
                    // node->setRotation(engine::vec3f{engine::pi2, 0.0f, -0.35f});

                    const auto * imageHandler = loadImageAsync(*_device, fileManager, *textureManager, "bricks", "assets/154.jpg", 
                        engine::graphics::TextureFlags::eAllowSrgbColorSpace | engine::graphics::TextureFlags::eUseMipMaps);

                    const auto * imageHandler1 = loadImageAsync(*_device, fileManager, *textureManager, "bricks_normal", "assets/154_norm.jpg", 
                        engine::graphics::TextureFlags::eUseMipMaps);

                    const auto frame = engine::graphics::ImageFrame2D{
                        imageHandler, 
                        engine::graphics::Frame2D{.uvMin = {0.0f, 0.0f}, .uvMax = {8.0f, 4.0f}}
                    };

                    // auto * sprite = scene->createObject<engine::scene::Sprite>(frame, 7u);
                    // sprite->setSubImage(imageHandler1, 0u);
                    // sprite->setSubImage(textureManager->getImageHandler("interriorCubeMapImage"), 1u, engine::rhi::ImageViewType::eType_Cube);
                    // sprite->setSubImage(textureManager->getImageHandler("interriorCubeMapImage"), 2u, engine::rhi::ImageViewType::eType_2D_Array);
                    // // sprite->setSubImage(textureManager->getDefaultCubeImageHandler(), 1u, engine::rhi::ImageViewType::eType_Cube);
                    // //sprite->setFilter(engine::scene::SpriteTextureFilter::eNearest);

                    // sprite->setSize({8.3f, 4.0f});
                    // engine::scene::attachObjectToNode(*sprite, *node);
                    // sprite->setOrder(2);

                    // sceneWorldRoot->addChild(node);
                }

                {
                    // auto * node = scene->createNode();
                    // node->setPosition(engine::vec3f{20.0f, 20.0f, 0.0f});
                    // node->setRotation(engine::vec3f{engine::pi2, 0.0f, -0.35f - 1.57f});

                    const auto * imageHandler = loadImageAsync(*_device, fileManager, *textureManager, "bricks", "assets/154.jpg", 
                        engine::graphics::TextureFlags::eAllowSrgbColorSpace | engine::graphics::TextureFlags::eUseMipMaps);

                    const auto * imageHandler1 = loadImageAsync(*_device, fileManager, *textureManager, "bricks_normal", "assets/154_norm.jpg", 
                        engine::graphics::TextureFlags::eUseMipMaps);

                    const auto frame = engine::graphics::ImageFrame2D{
                        imageHandler, 
                        engine::graphics::Frame2D{.uvMin = {0.0f, 0.0f}, .uvMax = {8.0f, 4.0f}}
                    };

                    // auto * sprite = scene->createObject<engine::scene::Sprite>(frame, 7u);
                    // sprite->setSubImage(imageHandler1, 0u);
                    // sprite->setSubImage(textureManager->getImageHandler("interriorCubeMapImage"), 1u, engine::rhi::ImageViewType::eType_Cube);
                    // sprite->setSubImage(textureManager->getImageHandler("interriorCubeMapImage"), 2u, engine::rhi::ImageViewType::eType_2D_Array);
                    // // sprite->setSubImage(textureManager->getDefaultCubeImageHandler(), 1u, engine::rhi::ImageViewType::eType_Cube);
                    // //sprite->setFilter(engine::scene::SpriteTextureFilter::eNearest);

                    // sprite->setSize({8.3f, 4.0f});
                    // engine::scene::attachObjectToNode(*sprite, *node);
                    // sprite->setOrder(2);

                    // sceneWorldRoot->addChild(node);
                }

            }
        }

        //
        shadowMap->prepare();
        const engine::rhi::BufferInfo unifromsInfo {
            engine::rhi::BufferUsageFlags::eUniform_Buffer | engine::rhi::BufferUsageFlags::eTransfer_Dst,
            engine::rhi::MemoryPropertyFlags::eDeviceLocal | engine::rhi::MemoryPropertyFlags::eHostVisible
        };
        shadowMapUniformBuffer = std::make_unique<engine::graphics::InflightBuffer>(
            *_api, *_device, unifromsInfo, sizeof(ShadowMapUniforms)
        );
        shadowMapUniformBuffer->createBuffers();
    }

    void Example::prepare() {
        const auto inflightFrames = _device->inFlightFramesCount();
        _renderQueue = _api->getQueue(*_device, engine::rhi::queue_flags::graphics | engine::rhi::queue_flags::present, 0u, inflightFrames);

        const uint32_t swapchainImagesCount = _swapchain->getImagesCount();
        _readyToPresentSemaphores.resize(swapchainImagesCount);
        for (auto & semaphore : _readyToPresentSemaphores) {
            semaphore = _api->createSemaphore(*_device);
        }

        _transfersCompleteSemaphores.resize(inflightFrames);
        for (auto & semaphore : _transfersCompleteSemaphores) {
            semaphore = _api->createSemaphore(*_device);
        }

        _frameIndex.setFramesCount(inflightFrames);

        _imgui.createFontTexture(*_api, *_device);
        _imgui.createBuffers(*_api, *_device);
        drawHelper.createBuffers(*_api, *_device);
        scene->initRenderData(*_api, *_device);

        // on render thread
        _externalCommandLists.resize(inflightFrames);

        auto * commandPool = _device->acquireCommandPool(engine::rhi::queue_flags::graphics | engine::rhi::queue_flags::present);
        _commandLists.reserve(inflightFrames);
        for (size_t i = 0u; i < inflightFrames; ++i) {
            _commandLists.emplace_back(_api->createCommandList(commandPool, engine::rhi::CommandBufferLevel::ePrimary));
        }

        _transferCommandLists.reserve(inflightFrames);
        for (size_t i = 0u; i < inflightFrames; ++i) {
            _transferCommandLists.emplace_back(_api->createCommandList(commandPool, engine::rhi::CommandBufferLevel::ePrimary));
        }

        // queryPool
        // need to reset _queryPool, before use it (see on createDefaultResources())
        _queryPool = _api->createQueryPool(*_device, {
            .queryType = engine::rhi::QueryType::eTimestamp,
            .queryCount = inflightFrames * 2u
        });

        // _queryResults[0] contains the queried timestamp
        // _queryResults[1] contains availability of the timestamp
        // and we get 2 timestamps
        _queryResults.resize(inflightFrames);
        for (auto & result : _queryResults) {
            result.resize(4u); // need 4 values for get 2 timestamps wits rhi::QueryResultFlags::eWith_Availability flag!
        }

        //
        createDefaultResources();
    }

    void Example::deviceProcess() {
        if (_renderThread) {
            const bool cameraDirty = controller.calculateTransform();
            snaphots.produce([
                transform = camera.getTransform(),
                invTransform = camera.getInvTransform(),
                view = camera.getView(), 
                projection = camera.getProjection(),
                cameraPos = controller.cameraPosition(),
                screenSize = camera.getSize(),
                cameraDirty
            ](engine::scene::GraphicsParams & params) {
                using namespace engine::scene;
                params.cameraView = view;
                params.cameraProjection = projection;
                params.cameraTransform = transform;
                params.invCameraTransform = invTransform;
                params.viewTransposeInverse = glm::transpose(glm::inverse(engine::mat3f(view)));
                params.cameraPosition = cameraPos; 
                params.nearFarPlanes = kNearFarPlane;
                params.cursorPosition = sceneEventHandler.getCursorPosition();
                params.screenSize = screenSize;
                params.dirtyFlags =  GraphicsParams::DirtyBits::eCursor;
                if (cameraDirty) {
                    params.dirtyFlags.enable(GraphicsParams::DirtyBits::eCamera);
                }
            });

            // if (controller.calculateTransform()) {
            //     _renderThread->emplaceTask(threads::WorkerTask{[
            //         transform = camera.getTransform(),
            //         invTransform = camera.getInvTransform(),
            //         view = camera.getView(), 
            //         projection = camera.getProjection(),
            //         cameraPos = controller.cameraPosition(),
            //         screenSize = camera.getSize()
            //     ](){
            //         sceneGraphicsParams.cameraView = view;
            //         sceneGraphicsParams.cameraProjection = projection;
            //         sceneGraphicsParams.cameraTransform = transform;
            //         sceneGraphicsParams.invCameraTransform = invTransform;
            //         sceneGraphicsParams.viewTransposeInverse = glm::transpose(glm::inverse(engine::mat3f(view)));
            //         sceneGraphicsParams.cameraPosition = cameraPos; 
            //         sceneGraphicsParams.nearFarPlanes = kNearFarPlane;
            //         sceneGraphicsParams.cursorPosition = sceneEventHandler.getCursorPosition();
            //         sceneGraphicsParams.screenSize = screenSize;
            //         viewParamsUpdated = true;
            //     }}, 0u);
            // } else {
            //     _renderThread->emplaceTask(threads::WorkerTask{[](){
            //         sceneGraphicsParams.cursorPosition = sceneEventHandler.getCursorPosition();
            //     }}, 0u);
            // }
        }
    }

    void Example::update(engine::time::ExecutionTimePoint now, float delta) {
        if (_mainThread) {
            // _mainThread->emplaceTasks(engine::stl::make_vector(threads::WorkerTask{[](){
            //     LOG_D("test main thread task");
            // }}));
        }

        const auto [width, height] = _swapchain->getSize();
        _imgui.beginFrame(delta, width, height);

        static bool showDemo = false;
        if (showDemo) {
            ImGui::ShowDemoWindow();
        }

        if (showTextureViewer) {
            textureViewer.show(showTextureViewer);
        }

        if (showOptions) {
            optionsWindow(_mainThread);
        }

        if (ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu("#\t")) {
                if (ImGui::MenuItem("Info")) {
                }
                if (ImGui::MenuItem("Demo")) {
                    showDemo = !showDemo;
                }
                if (ImGui::MenuItem("Texture Viewer")) {
                    showTextureViewer = !showTextureViewer;
                }
                if (ImGui::MenuItem("Options")) {
                    showOptions = !showOptions;
                }
                ImGui::EndMenu();
            }

            ImGui::Text("active threads: %d\t", gStats.activeThreads + 1u); // +1 it's main thread
            ImGui::Text("resolution: %dx%d\t", gStats.width, gStats.height);
            ImGui::Text("frames inflight: %d\t", gStats.inFlightFramesCount);
            static float gDelta = 0.0f;
            static uint16_t gFps = 0u;
            gDelta += delta;
            ++gFps;
            // auto str = engine::fmt_string("fps: %.1f\t", 1'000.0f / gStats.cpuFrameTime);
            auto str = engine::fmt_string("fps: %.1f\t", static_cast<float>(gStats.fps));
            if (ImGui::MenuItem(str)) {
                // todo: show graph
            }

            if (gDelta >= 1.0f) {
                gStats.fps = gFps;
                gDelta = 0.0f;
                gFps = 0u;
            }
            str = engine::fmt_string("cpu time: %.3f ms\t", gStats.cpuFrameTime);
            if (ImGui::MenuItem(str)) {
                // todo: show graph
            }
            str = engine::fmt_string("gpu time: %.3f ms\t", gStats.gpuFrameTime);
            if (ImGui::MenuItem(str)) {
                // todo: show graph
            }

            str = engine::fmt_string("draw calls: %d\t", gStats.drawCalls);
            if (ImGui::MenuItem(str)) {
                // todo: show graph
            }

            str = engine::fmt_string("dispatch calls: %d\t", gStats.dispatchCalls);
            if (ImGui::MenuItem(str)) {
                // todo: show graph
            }

            ImGui::EndMainMenuBar();
        }

        _imgui.endFrame();
    }

    void Example::prepareFrameDrawData(engine::rhi::runtime::CommandListPtr & commandList, uint8_t frame, float delta) {

    }

    void Example::draw(threads::ExecutionContext & executionContext, engine::time::ExecutionTimePoint now, float delta) {
        using namespace engine;
        auto frameTimer = engine::time::Timer{};

        constexpr size_t kGrabbTaskCount = 3u;

        if (!cpuTasks.empty()) {
            auto grabbTaskCount = std::min(kGrabbTaskCount, cpuTasks.size());

            auto tasks = engine::stl::vector<BackgroundWorker::CpuJob>{};
            tasks.reserve(grabbTaskCount);

            while (grabbTaskCount > 0u) {
                tasks.emplace_back(std::move(cpuTasks.front()));
                cpuTasks.pop_front();
                --grabbTaskCount;
            }

            backgroundgWorker->execute(std::move(tasks));
        }

        if (!gpuTasks.empty() && _readyToSubmitExternal) {
            _readyToSubmitExternal = false;

            auto grabbTaskCount = std::min(kGrabbTaskCount, gpuTasks.size());

            auto tasks = engine::stl::vector<BackgroundWorker::GpuJob>{};
            tasks.reserve(grabbTaskCount);

            while (grabbTaskCount > 0u) {
                tasks.emplace_back(std::move(gpuTasks.front()));
                gpuTasks.pop_front();
                --grabbTaskCount;
            }
            
            backgroundgWorker->submit(std::move(tasks), [this](
                engine::rhi::runtime::CommandList * commandList, engine::stl::vector<threads::WorkerTask> && callbacks
            ) mutable {
                _renderThread->emplaceTask(threads::WorkerTask{[
                    this,
                    commandList,
                    callbacks = std::move(callbacks)
                ]() mutable {
                    _externalCommandLists[_frameIndex()] = commandList;
                    for (auto & callback : callbacks) {
                        callback();
                    }
                    _readyToSubmitExternal = true;
                }}, 1u);
            });
        }

        if (_commandLists.empty()) {
            return;
        }

        const auto [width, height] = _swapchain->getSize();
        const auto frameId = _frameIndex();

        if (_canDraw) {
            if (auto const waitSubmitResult = _renderQueue->waitSubmit(frameId)) {
                _externalCommandLists[frameId] = nullptr;
                executionContext.performTasks(std::chrono::milliseconds(1u), 1u);
            }
        }

        const auto [imageIndex, success] = _swapchain->acquireNextImage(frameId); // https://vulkan-tutorial.com/Drawing_a_triangle/Swap_chain_recreation

        // printf("frame: %d, imageIndex: %d\n", frameId, imageIndex);

        if (!success) {
            _canDraw = false;
            return;
        }

        _canDraw = true;
        _device->resetFrameTmpData(frameId);

        // printf("color from picker = 0x%08x\n", colorPicker->getValue<uint32_t>(engine::vec2u{0u, 0u}, 0u));
        const uint32_t nodeColor = colorPicker->getValue<uint32_t>(engine::vec2u{0u, 0u}, frameId);
        if (auto it = selectableNodes.find(nodeColor); it != selectableNodes.end()) {
            if (underCursorNode != it->second) {
                underCursorNode = it->second;
            }

            if (sceneEventHandler.isLeftPressed()) {
                auto * attachment = underCursorNode->getAttachment();
                if (attachment->typeIndex == engine::ctti::typeIndex<engine::scene::AttachmentObject, engine::scene::Skeleton>()) {
                    auto * skeleton = static_cast<engine::scene::Skeleton *>(attachment);
                    const auto nowAnimTime = scene->getAnimationClock();
                    if (skeleton->getAnimMix() == 0.0f) {
                        if (skeleton->getAnimationId() == 4) {
                            skeleton->setAnimation(nowAnimTime, 5, 1.0f);
                        } else if (skeleton->getAnimationId() == 5) {
                            skeleton->setAnimation(nowAnimTime, 4, 1.0f);
                        }
                    }
                }
            }
        } else {
            underCursorNode = nullptr;
        }
        
        // render frame
        auto & transferCommandList = _transferCommandLists[frameId];
        auto & commandList = _commandLists[frameId];
        transferCommandList->begin(rhi::CommandBufferUsageFlags::eOne_Time_Submit);

        modelManager->generateGpuBuffers(*_api, *_device, *transferCommandList);
        textureManager->generateGpuData(transferCommandList);

        //
        commandList->begin(rhi::CommandBufferUsageFlags::eOne_Time_Submit);

        commandList->resetQueryPool(_queryPool.get(), frameId * 2u, 2u); // must be reset after use and after create too!
        commandList->writeTimestamp(_queryPool.get(), rhi::PipelineStageFlags::eTop_Of_Pipe, frameId * 2u);

        // prepare frame draw data (update uniforms and copy buffers memory)
        prepareFrameDrawData(commandList, frameId, delta);

        auto const [sceneGraphicsParams, viewParamsUpdated] = snaphots.consume();
        if (
            (viewParamsUpdated && sceneGraphicsParams.dirtyFlags & engine::scene::GraphicsParams::DirtyBits::eCamera)
            || lightDirty
        ) { // viewParams has been changed
            shadowMap->setDirection(glm::normalize(lightDir));

            const auto viewInverseMatrix = glm::inverse(sceneGraphicsParams.cameraView);
            const auto invMatrix = glm::inverse(sceneGraphicsParams.cameraTransform);

            //shadowMap->updateCascades(
            //    viewInverseMatrix, 
            //    engine::pi_v<float> / 3.0f, 
            //    sceneGraphicsParams.cameraTransform[0u][0u] / sceneGraphicsParams.cameraTransform[1u][1u]
            //);

            shadowMap->updateCascades(invMatrix);

            auto * shadowUniforms = shadowMapUniformBuffer->memory2<ShadowMapUniforms>();
            memcpy(shadowUniforms->cascades.data(), shadowMap->getCascadeMatrices().data(), sizeof(engine::mat4f) * shadowMap->getCascadeMatrices().size());
            shadowUniforms->invViewMatrix = viewInverseMatrix;
            memcpy(&shadowUniforms->splits, shadowMap->getCascadeSplitDepths().data(), shadowMap->getCascadeSplitDepths().size() * sizeof(float));
            memcpy(&shadowUniforms->texelSizes, shadowMap->getTexelSizes().data(), shadowMap->getTexelSizes().size() * sizeof(float));
            shadowUniforms->options = shadowsOptions;
            shadowMapUniformBuffer->modify();

            // for viewInverseMatrix variant
            //shadowUniforms->cascades[0] = shadowUniforms->cascades[0] * viewInverseMatrix;
            //shadowUniforms->cascades[1] = shadowUniforms->cascades[1] * viewInverseMatrix;

            // viewParamsUpdated = false;
            lightDirty = false;
        }

        shadowMapUniformBuffer->commit(*transferCommandList, frameId);

        engine::scene::ViewParams viewParams = scene->buildViewParams(sceneGraphicsParams);
        const vec2f ndcCursor = engine::screenToNdc(sceneGraphicsParams.cursorPosition, {width, height});
        const auto [farPoint, nearPoint] = engine::ndcToWorld(sceneGraphicsParams.invCameraTransform, ndcCursor);

        if constexpr (true) {
            const auto & terrainNode = *terrain->getNode();
            const engine::interval3f interval{
                .begin = engine::scene::worldToNode(nearPoint, terrainNode),
                .end = engine::scene::worldToNode(farPoint, terrainNode)
            };
            static engine::vec3f p{0.0f, 35.6f, 0.0f};
            p.x += 1.0f * delta * sceneAnimationSpeed;
            p.y += 1.0f * delta * sceneAnimationSpeed;
            p.z = terrainSceneDelegate.getHeight(p, 0u);// + 0.1f;
            testDummyNode->setPosition(p);
            const auto intersectionPoint = terrainSceneDelegate.getIntersection(interval, 0u);
            testDummyNode->setPosition(intersectionPoint);
        }
        // LOG_I("cursorWorldInterval: from %fx%fx%f to %fx%fx%f", nearPoint.x, nearPoint.y, nearPoint.z, farPoint.x, farPoint.y, farPoint.z);

        // render
        scene->beginFrame(now, delta);

        // scene->fillAttachmentsArray(viewParams, sceneWorldRoot, [](engine::scene::AttachmentObject* object) {
        //     if (object->typeIndex == ctti::typeIndex<engine::scene::AttachmentObject, engine::scene::Mesh>()) {
        //         auto & mesh = *static_cast<engine::scene::Mesh*>(object);
        //         return mesh.getPipeline() == 1u;
        //     }
        //      return false;
        // }, shadowObjects, engine::scene::FillAttachmentFlags::eNone);
 
        shadowObjects.clear();
        shadowObjects.reserve(1024u);

        // auto timer = engine::time::Timer{};
        scene->fillAttachmentsArray(viewParams, sceneWorldRoot, [](engine::scene::AttachmentObject* object) noexcept {
            if (object->typeIndex == ctti::typeIndex<engine::scene::AttachmentObject, engine::scene::Mesh>() ||
                object->typeIndex == ctti::typeIndex<engine::scene::AttachmentObject, engine::scene::CustomSceneObject>()
            ) {
                shadowObjects.emplace_back(object); // check visible with shadow matrix?
            }
            return true; 
        }, objects, engine::scene::FillAttachmentFlags::eCalculateQuality);
        // printf("fillAttachmentsArray time: %d\n", timer.elapsed<engine::time::microseconds>());

        engine::scene::Scene::sortObjectsForDraw(shadowObjects);

        scene->animate(now, delta, objects); // after fillAttachmentsArrays and after beginFrame for correct

        // auto o0 = engine::stl::span<engine::scene::AttachmentObject*>{objects.begin(), objects.begin() + objects.size() / 2};
        // auto o1 = engine::stl::span<engine::scene::AttachmentObject*>{objects.begin() + objects.size() / 2, objects.end()};

        //const auto offsets0 = scene->prepareDrawData(shadowObjects, frameId);
        const auto offsets1 = scene->prepareDrawData(objects, frameId);
        
        // const auto offsets0 = scene->prepareDrawData(o0, frameId);
        // auto offsets1 = scene->prepareDrawData(o1, frameId);

        //const auto result0 = scene->dispatch(commandList, frameId, shadowObjects, offsets0);
        const auto result1 = scene->dispatch(*commandList, frameId, objects, offsets1);
        //printf("computeSkinVerticesOffset %d\n", result1);
    
        // const auto result = scene->dispatch(commandList, frameId, o0, offsets0);
        // offsets1.computeSkinVerticesOffset = result.computeSkinVerticesOffset;
        // scene->dispatch(commandList, frameId, o1, offsets1);

        shadowMap->beginRenderPass(*commandList, frameId);
        // draw shadows
        // ...
        // auto sceneViewParamBufferOffset = scene->getCurrentViewParamsBufferOffset();
        const auto cascadeMatrices = shadowMap->getCascadeMatrices();
        scene->draw(engine::scene::RenderPass::eShadow, *commandList, frameId, viewParams, shadowObjects, offsets1, &cascadeMatrices);
        shadowMap->endRenderPass(*commandList);

        // draw scene
        // constexpr auto gBufferClearValues = engine::stl::array{
        const auto gBufferClearValues = engine::stl::array{
            rhi::ClearValue{0x00'00'00'00u},    // position
            rhi::ClearValue{0x00'00'00'00u},    // normal
            rhi::ClearValue{clearColor},        // albedo
            rhi::ClearValue{0x00'00'00'00u},    // emissive
            rhi::ClearValue{0x00'00'00'00u},    // metallicRoughness
            rhi::ClearValue{0.0f, 0u}           // depth
        };

        constexpr auto clearValues = engine::stl::array{
            rhi::ClearValue{0x00'00'00'ffu},
        };

        commandList->setViewport(0.0f, 0.0f, width, height);
        commandList->setScissor({{0, 0}, {width, height}});

        auto && screenRenderPass = graphicsService->getRenderPassManager().getRenderPass(gScreenRenderPass);
        auto && gbufferRenderPass = graphicsService->getRenderPassManager().getRenderPass(gGbufferRenderPass);
        auto && blurRenderPass = graphicsService->getRenderPassManager().getRenderPass(gBlurRenderPass);

        // scene pass
        commandList->beginRenderPass(gbufferRenderPass, _gBuffers[frameId], gBufferClearValues, {{0, 0}, {width, height}});
        // scene->dispatch(commandList, frameId, objects, offsets);
        // sceneViewParamBufferOffset = scene->getCurrentViewParamsBufferOffset();
        scene->draw(engine::scene::RenderPass::eCommon, *commandList, frameId, viewParams, objects, offsets1);
        // scene->draw(commandList, transferCommandList, frameId, viewParams, o1, offsets1);
        // scene->draw(commandList, transferCommandList, frameId, viewParams, o0, offsets0);   
        
        // 
        if (underCursorNode != nullptr) {
            const auto & nodePosition = underCursorNode->getPosition();
            const engine::vec3f p = {nodePosition.x, nodePosition.y, 0.01f};
            drawHelper.drawCircle(p, 0.135f, 0x22'ff'ff'ffu, 32u, viewParams.cameraTransform, engine::graphics::DrawHelper::Type::eFill);
            drawHelper.drawCircle(p, 0.135f, 0xff'00'00'00u, 32u, viewParams.cameraTransform, engine::graphics::DrawHelper::Type::eLine);
        }
        
        if (showBboxes) {
            scene->drawDebug(viewParams, objects);
        }

        drawHelper.prepare(*transferCommandList, frameId);
        struct DrawHelperGpuParams {
            engine::mat3f m;
            engine::vec2f v;
        } unform = {
            .m = viewParams.viewTransposeInverse,
            .v = viewParams.nearFarPlanes
        };
        drawHelper.draw(*commandList, frameId, now, {{reinterpret_cast<std::byte*>(&unform), 56u}, engine::rhi::shaders::Stages::eFragment});
        
        //commandList->nextSubpass(rhi::SubpassContents::ePrimaryBufferInline);
        commandList->endRenderPass();

        rhi::SamplerValue nearestSampler{};
        nearestSampler.info.minFilter = engine::rhi::FilterMode::eNearest;
        nearestSampler.info.magFilter = engine::rhi::FilterMode::eNearest;
        nearestSampler.info.addressModeU = rhi::SamplerAddressMode::eRepeat;
        nearestSampler.info.addressModeV = rhi::SamplerAddressMode::eRepeat;
        nearestSampler.info.addressModeW = rhi::SamplerAddressMode::eRepeat;
        _device->evaluateSampler(nearestSampler);

        rhi::SamplerValue linearSampler{};
        linearSampler.info.minFilter = engine::rhi::FilterMode::eLinear;
        linearSampler.info.magFilter = engine::rhi::FilterMode::eLinear;
        linearSampler.info.addressModeU = rhi::SamplerAddressMode::eClamp_To_Border;
        linearSampler.info.addressModeV = rhi::SamplerAddressMode::eClamp_To_Border;
        linearSampler.info.addressModeW = rhi::SamplerAddressMode::eClamp_To_Border;
        _device->evaluateSampler(linearSampler);

        // ssao pass
        struct SsaoParams {
            engine::mat4f projection;
            //engine::mat4f view;
            engine::vec4f options;
        };

        const SsaoParams ssaoParams {
            .projection = viewParams.cameraProjection,
            //.view = viewParams.cameraView
            .options = {ssaoRadius, ssaoBias, ssaoRangeDepth, static_cast<float>(ssaoRangeMethod)}
        };

        ssao.beginRenderPass(*commandList, frameId);

        commandList->bindPipeline(_pipelines[kSsaoPipeline]);
        commandList->bindVertexBuffer(0u, _postPositions);
        commandList->bindIndexBuffer(_postIndices, 0u, rhi::IndexType::eU16);

        commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 0u, _gBufferAttachments[frameId].positionDepth, nearestSampler);
        commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 1u, _gBufferAttachments[frameId].normal, nearestSampler);
        commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 2u, ssao.getNoiseImage(), nearestSampler);
        commandList->bindBuffer(engine::rhi::shaders::Stages::eFragment, 3u, ssao.getKernelBuffer());
        commandList->pushConstants(engine::rhi::shaders::Stages::eVertex | engine::rhi::shaders::Stages::eFragment, 0u, sizeof(SsaoParams), &ssaoParams);
        commandList->drawIndexed(6u);

        ssao.endRenderPass(*commandList);

        commandList->setViewport(0.0f, 0.0f, width, height);
        commandList->setScissor({{0, 0}, {width, height}});

        // emissive bloom: the sharp emissive stays in _gBufferAttachments[frameId].emissive,
        // the blurred halo is accumulated in emissiveBloom
        const auto bloomPassesCount = static_cast<uint8_t>(emissiveBlur && emissiveBlurSteps > 0 ? 2 * emissiveBlurSteps : 0);
        const auto imagesCount = _gBufferAttachments.size();

        if (bloomPassesCount > 0u) {
            // x - radius scale (in target texels), y - intensity (applied on the last pass only),
            // z - direction, w - bright pass threshold (first pass only)
            engine::vec4f blurUniform;

            bool horizontal = true;
            for (uint8_t i = 0u; i < bloomPassesCount; ++i) { // ping - pong between emissiveBloom2 and emissiveBloom
                const bool isFirstPass = (i == 0u);
                const bool isLastPass = (i + 1u == bloomPassesCount);
                const bool targetBloom = (i & 1u) != 0u;

                auto & target = _emissiveBluredBuffers[frameId + (targetBloom ? imagesCount : 0u)];
                const auto & source = isFirstPass
                    ? _gBufferAttachments[frameId].emissive
                    : (targetBloom ? _gBufferAttachments[frameId].emissiveBloom : _gBufferAttachments[frameId].emissiveBloom2);

                // both bloom targets are half resolution
                const auto & targetExtent = _gBufferAttachments[frameId].emissiveBloom->getExtent();
                const auto & sourceExtent = source->getExtent();

                // gaussblur computes its step from the source texture size, while the radius is
                // defined in target texels. The first pass reads the full resolution emissive and
                // writes into the half resolution bloom target, so compensate for that ratio.
                const auto sourceToTargetScale = static_cast<float>(sourceExtent.width) /
                    static_cast<float>(targetExtent.width);

                blurUniform.x = emissiveBlurScale * static_cast<float>(i / 2u + 1u) * sourceToTargetScale; // progressive radius
                blurUniform.y = isLastPass ? emissiveBlurStrength : 1.0f;
                blurUniform.z = horizontal ? 1.0f : 0.0f;
                blurUniform.w = isFirstPass ? emissiveBloomThreshold : 0.0f;

                commandList->setViewport(0.0f, 0.0f, targetExtent.width, targetExtent.height);
                commandList->setScissor({{0, 0}, {targetExtent.width, targetExtent.height}});

                commandList->beginRenderPass(blurRenderPass, target, clearValues, {{0, 0}, {targetExtent.width, targetExtent.height}});

                commandList->bindPipeline(_pipelines[kEmissiveBlurPipeline]);
                commandList->bindVertexBuffer(0u, _postPositions);
                commandList->bindIndexBuffer(_postIndices, 0u, rhi::IndexType::eU16);

                commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 0u, source, linearSampler);
                commandList->pushConstants(engine::rhi::shaders::Stages::eFragment, 0u, sizeof(engine::vec4f), &blurUniform);
                commandList->drawIndexed(6u);

                commandList->endRenderPass();
                horizontal = !horizontal;
            }
        } else {
            // no bloom this frame - clear the target so the composite does not use a stale frame
           const auto & extent = _gBufferAttachments[frameId].emissiveBloom->getExtent();
           commandList->beginRenderPass(blurRenderPass, _emissiveBluredBuffers[frameId + imagesCount], clearValues, {{0, 0}, {extent.width, extent.height}});
           commandList->endRenderPass();
        }

        commandList->setViewport(0.0f, 0.0f, width, height);
        commandList->setScissor({{0, 0}, {width, height}});

        // color picker pass
        colorPicker->beginRenderPass(*commandList, frameId, {width, height}, {sceneGraphicsParams.cursorPosition});

        //...
        scene->draw(engine::scene::RenderPass::eColorId, *commandList, frameId, viewParams, objects, offsets1, &ndcCursor);
        colorPicker->endRenderPass(*commandList);
        colorPicker->prepareResults(*commandList, frameId);
        commandList->setViewport(0.0f, 0.0f, width, height);
        commandList->setScissor({{0, 0}, {width, height}});

        // final pass
        // engine::stl::array images2Shaders{rhi::runtime::ImageTransitionInfo{_colorAttachmentImages[imageIndex].get()}};
        commandList->beginRenderPass(screenRenderPass, _mainFrameBuffers[imageIndex], clearValues, {{0, 0}, {width, height}});

        // draw with postEffect
        struct PostParams {
            engine::mat4f view;
            engine::vec4f ambient{};
            engine::vec4f directionalLight{};
            engine::vec4f light{};
            engine::vec4f options{};
        };

        // const PostParams postParams{
        //     .projection = viewParams.cameraProjection,
        //     .cameraPosition = {viewParams.cameraPosition, 0.0f},
        //     //.ambient = ambientColor,
        //     .directionalLight = directionalLightColor,
        //     .light = engine::vec4f{glm::normalize(normalMatrix * light), 0.0f},
        //     .options = {ssaoEnable, static_cast<float>(debugShow), 0.0f, vignetteExtent}
        // };

        PostParams postParams{
            .view = viewParams.cameraView,
            .ambient = ambientColor,
            .directionalLight = directionalLightColor,
            .light = engine::vec4f{glm::normalize(viewParams.viewTransposeInverse * lightDir), 0.0f},
            .options = {ssaoEnable, static_cast<float>(debugShow), saturation, vignetteExtent}
        };

        const mat4 invProjection = glm::inverse(viewParams.cameraProjection);

        postParams.view[0][3] = invProjection[0][0];
        postParams.view[1][3] = invProjection[1][1];
        postParams.view[3] = {viewParams.cameraPosition, 1.0f};

        commandList->bindPipeline(_pipelines[kPostEffectPipeline]);
        commandList->bindVertexBuffer(0u, _postPositions);
        commandList->bindIndexBuffer(_postIndices, 0u, rhi::IndexType::eU16);
        //commandList->bindImage(0u, _colorAttachmentImages[frameId], rhi::SamplerValue{});

        commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 0u, ssao.getImage(frameId), linearSampler);
        commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 1u, _gBufferAttachments[frameId].normal, nearestSampler);
        commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 2u, _gBufferAttachments[frameId].albedo, nearestSampler);
        commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 3u, _gBufferAttachments[frameId].positionDepth, nearestSampler);
        commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 4u, _gBufferAttachments[frameId].metallicRoughness, linearSampler);
        commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 
            5u, shadowMap->getDepthImage(frameId), shadowMap->getSampler(), 0u, 
            rhi::ImageAspectFlags::eDepth, rhi::ImageViewType::eType_2D_Array 
        );
        commandList->bindBuffer(engine::rhi::shaders::Stages::eFragment, 6u, (*shadowMapUniformBuffer)(frameId), 0u, 0u);

        commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 0u, _gBufferAttachments[frameId].emissive, linearSampler, 1u);
        commandList->bindImage(engine::rhi::shaders::Stages::eFragment, 1u, _gBufferAttachments[frameId].emissiveBloom2, linearSampler, 1u);

        // commandList->bindImage(
        //     0u, interriorCubeMapImage, linearSampler, 1u, 
        //     rhi::ImageAspectFlags::eColor, rhi::ImageViewType::eType_Cube 
        // );

        commandList->pushConstants(rhi::shaders::Stages::eVertex | rhi::shaders::Stages::eFragment, 0u, sizeof(PostParams), &postParams);
        commandList->drawIndexed(6u);

        // draw imgui
        _imgui.prepare(*transferCommandList, frameId, *_api, *_device);
        _imgui.draw(*commandList, frameId);

        commandList->endRenderPass();

        scene->endFrame(*commandList, *transferCommandList, frameId);

        commandList->writeTimestamp(_queryPool.get(), rhi::PipelineStageFlags::eBottom_Of_Pipe, frameId * 2u + 1u);
        commandList->end();
        transferCommandList->end();

        transferCommandList->record(frameId);
        commandList->record(frameId);
        // render frame

        // query pool results
        auto results = engine::stl::span{reinterpret_cast<std::byte*>(_queryResults[frameId].data()), 
            _queryResults[frameId].size() * sizeof(uint64_t)};

        _queryPool->getResults(frameId * 2u, 2u, results, 2u * sizeof(uint64_t), 
            rhi::QueryResultFlags::e64 | rhi::QueryResultFlags::eWith_Availability);

        if (_queryResults[frameId][3u] != 0u) {
            const float gpuFrameTime = _gpu->timestampToMilliseconds(_queryResults[frameId][2u] - _queryResults[frameId][0u]);    
            gStats.gpuFrameTime = gpuFrameTime;
            //printf("_queryResults[2] %llu\n", _queryResults[frameId][2]);
            //printf("_queryResults[0] %llu\n", _queryResults[frameId][0]);
        } else {
            printf("_queryResults no available!\n");
        }

        // submit
        // const auto waitSemaphores = engine::stl::array{_swapchain->imageAvailableSemaphore(frameId)};
        // const auto signalSemaphores = engine::stl::array{_readyToPresentSemaphores[frameId]};
        // const auto waitStages = engine::stl::array{engine::rhi::PipelineStageFlags::eColor_Attachment_Output};
        // auto lists = engine::stl::array{commandList.get()};

        // bool const submitted = _renderQueue->submit(frameId, engine::stl::array{
        //     engine::rhi::runtime::Queue::SubmitInfo {
        //         .w8Semaphores = waitSemaphores,
        //         .w8DstStages = waitStages,
        //         .signalSemaphores = signalSemaphores,
        //         .lists = lists
        //     }
        // });

        // draw after transfer variant
        // const auto transferWaitSemaphores = engine::stl::array{_swapchain->imageAvailableSemaphore(frameId)};
        // const auto transferSignalSemaphores = engine::stl::array{_transfersCompleteSemaphores[frameId]};
        // const auto transferWaitStages = engine::stl::array{engine::rhi::PipelineStageFlags::eColor_Attachment_Output};
        // auto transferLists = engine::stl::array{transferCommandList.get()};

        // const auto waitSemaphores = transferSignalSemaphores;
        // const auto signalSemaphores = engine::stl::array{_readyToPresentSemaphores[frameId]};
        // const auto waitStages = engine::stl::array{engine::rhi::PipelineStageFlags::eTransfer};
        // auto lists = engine::stl::array{commandList.get()};

        // bool const submitted = _renderQueue->submit(frameId, engine::stl::array{
        //     engine::rhi::runtime::Queue::SubmitInfo {
        //         .w8Semaphores = transferWaitSemaphores,
        //         .w8DstStages = transferWaitStages,
        //         .signalSemaphores = transferSignalSemaphores,
        //         .lists = transferLists
        //     },
        //     engine::rhi::runtime::Queue::SubmitInfo {
        //         .w8Semaphores = waitSemaphores,
        //         .w8DstStages = waitStages,
        //         .signalSemaphores = signalSemaphores,
        //         .lists = lists
        //     }
        // });

        const auto waitSemaphores = engine::stl::array{_swapchain->imageAvailableSemaphore(frameId)};
        const auto signalSemaphores = engine::stl::array{_readyToPresentSemaphores[imageIndex]};
        const auto waitStages = engine::stl::array{engine::rhi::PipelineStageFlags::eColor_Attachment_Output};

        auto transferLists = engine::stl::array{transferCommandList.get()};
        auto lists = engine::stl::array{commandList.get()};

        if (_externalCommandLists[frameId]) {
            auto extLists = engine::stl::array{_externalCommandLists[frameId]};

            bool const submitted = _renderQueue->submit(frameId, engine::stl::array{
                engine::rhi::runtime::Queue::SubmitInfo {
                    .w8Semaphores = {},
                    .w8DstStages = {},
                    .signalSemaphores = {},
                    .lists = extLists
                },
                engine::rhi::runtime::Queue::SubmitInfo {
                    .w8Semaphores = {},
                    .w8DstStages = {},
                    .signalSemaphores = {},
                    .lists = transferLists
                },
                engine::rhi::runtime::Queue::SubmitInfo { 
                    .w8Semaphores = waitSemaphores,
                    .w8DstStages = waitStages,
                    .signalSemaphores = signalSemaphores,
                    .lists = lists
                }
            });
        } else {
            bool const submitted = _renderQueue->submit(frameId, engine::stl::array{
                engine::rhi::runtime::Queue::SubmitInfo {
                    .w8Semaphores = {},
                    .w8DstStages = {},
                    .signalSemaphores = {},
                    .lists = transferLists
                },
                engine::rhi::runtime::Queue::SubmitInfo { 
                    .w8Semaphores = waitSemaphores,
                    .w8DstStages = waitStages,
                    .signalSemaphores = signalSemaphores,
                    .lists = lists
                }
            });
        }

        ++_frameIndex;

        // present
        auto const presentResult = _renderQueue->present(_swapchain.get(), imageIndex, signalSemaphores);

        gStats.drawCalls = 0u;
        gStats.dispatchCalls = 0u;
        gStats.cpuFrameTime = static_cast<float>(frameTimer.elapsed<engine::time::microseconds>()) * 0.001f;
        gStats.drawCalls = commandList->getStats().drawCalls;
        gStats.drawCalls += transferCommandList->getStats().drawCalls;
        gStats.dispatchCalls = commandList->getStats().dispatchCalls;
        gStats.dispatchCalls += transferCommandList->getStats().dispatchCalls;
    }

}