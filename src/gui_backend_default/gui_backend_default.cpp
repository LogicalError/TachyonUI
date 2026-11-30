// Registers the backends this build has, before main starts, so that an app which links
// TachyonUI::gui_backend_default gets them without setting any itself. Built as an object
// library: a static library's unreferenced object would be dropped by the linker, and with it
// this registration.

#include <gui_core/graphics/gui_default_graphics_context.h>
#include <gui_core/windows/gui_default_window_backend.h>

#if TACHYON_VULKAN
#include <gui_core/graphics/vulkan/vk_graphics_context.h>
#endif
#if TACHYON_D3D12
#include <gui_core/graphics/d3d12/d3d12_graphics_context.h>
#endif
#if TACHYON_SDLGPU
#include <gui_core/graphics/sdlgpu/sdlgpu_graphics_context.h>
#endif
#if TACHYON_METAL
#include <gui_core/graphics/metal/metal_graphics_context.h>
#endif
#if TACHYON_SDL
#include <gui_core/windows/sdl/gui_sdl_clipboard.h>
#include <gui_core/windows/sdl/gui_window_backend_sdl.h>
#endif

namespace tachyon
{
    namespace
    {
        template <class Context>
        std::unique_ptr<GraphicsContext> MakeGraphicsContext() { return std::make_unique<Context>(); }

        struct RegisterBuiltInBackends
        {
            RegisterBuiltInBackends()
            {
#if TACHYON_VULKAN
                RegisterGraphicsBackend(GraphicsAPI::Vulkan, &MakeGraphicsContext<vulkan::VulkanGraphicsContext>);
#endif
#if TACHYON_D3D12
                RegisterGraphicsBackend(GraphicsAPI::D3D12, &MakeGraphicsContext<d3d12::D3D12GraphicsContext>);
#endif
#if TACHYON_SDLGPU
                RegisterGraphicsBackend(GraphicsAPI::SDLGPU, &MakeGraphicsContext<sdlgpu::SDLGPUGraphicsContext>);
#endif
#if TACHYON_METAL
                RegisterGraphicsBackend(GraphicsAPI::Metal, &MakeGraphicsContext<metal::MetalGraphicsContext>);
#endif
#if TACHYON_SDL
                RegisterDefaultWindowBackend([](const AllocationHooks* hooks) -> std::unique_ptr<IWindowBackend>
                {
                    SDLWindowBackend::Options options;
                    options.hooks = hooks;
                    return std::make_unique<SDLWindowBackend>(options);
                });
                RegisterDefaultClipboard([]() -> std::unique_ptr<IClipboard> { return std::make_unique<SDLClipboard>(); });
#endif
            }
        };

        const RegisterBuiltInBackends g_registerBuiltInBackends;
    }
}
