#include "engine/src/utils/profile/leaks.h"

/////////
#include "example.h"
#include "engine/src/threads/executor.h"
#include "engine/src/device/glfw/device.h"
#include "engine/src/log/log.h"
#include "engine/src/utils/json.h"

int main() {
    engine::GLFWModule glfwModule;
    #ifdef DEBUG
    auto & window0 = glfwModule.createWindow("vulkan_debug", 1024u, 768u);
    #else
    auto & window0 = glfwModule.createWindow("vulkan_release", 1024u, 768u);
    #endif
    window0.setVisible(false);

    {
        example::Example example;
        example.createApi();
        if (example.createSurface(window0.getSurfaceCreateInfo())) {
            example.createDevice();
            example.createSwapchain();

            example.createRenderPasses();
            example.createPipelines();

            constexpr float inputCheckTime = 1.0f / 60.0f;
            constexpr float redrawTime = 1.0f / 60.0f;

            threads::Executor renderThread([&](auto & executionContext, engine::time::ExecutionTimePoint now, float delta) {
                executionContext.performTasks(std::chrono::milliseconds(1u), 0u);
                example.update(now, delta);
                example.draw(executionContext, now, delta);
            }, redrawTime);

            example.setRenderThread(&renderThread);

            auto const [width, height] = window0.getSize();
            renderThread.emplaceTask(threads::WorkerTask{[&](){
                example.resize(width, height);
                example.prepare();
            }});

            threads::ExecutionContext mainThreadContext;
            mainThreadContext.identifyThreadId();

            example.setMainThread(&mainThreadContext);

            renderThread.run();

            window0.setVisible(true);

            window0.setOnPointer([&](engine::PointerEvent && event) {
                example.onPointerEvent(std::move(event));
            });

            window0.setOnWheel([&](float dx, float dy) {
                example.onWheelEvent(dx, dy);
            });

            window0.setOnKey([&](engine::KeyEvent && event, uint8_t mask) {
                if (event.key == engine::KeyboardKey::eEscape) {
                    window0.close();
                    return;
                }
                example.onKeyEvent(std::move(event), mask);
            });

            window0.setOnResize([&](uint16_t w, uint16_t h) {
                renderThread.emplaceTask(threads::WorkerTask{[&example, w, h]() mutable {
                    example.resize(w, h);
                }}, 0u);
                // renderThread.pause();
                // example.resize(w, h);
                // renderThread.resume();
            });

            window0.setOnClose([&]() {
                renderThread.stop();
                example.destroy();
            });

            // uint32_t counter = 0u;
            while (glfwModule.process()) {
                // LOG_I("%d", counter);
                // if (++counter == 100) {
                //     window0.close();
                //     continue;
                // }
                mainThreadContext.performTasks(std::chrono::milliseconds(3u), 0u);
                example.deviceProcess();
                std::this_thread::sleep_for(std::chrono::duration<float>(inputCheckTime));
            }    
        }
    }

    LOG_I("application finished!");

    return 0; // no errors
}
