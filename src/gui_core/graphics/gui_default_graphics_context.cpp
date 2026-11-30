#include <gui_core/graphics/gui_default_graphics_context.h>
#include <gui_core/graphics/gui_default_graphics_context_internal.h>

#include <gui_core/graphics/null/gui_null_graphics_context.h>

namespace tachyon
{
    namespace
    {
        constexpr size_t kGraphicsAPICount = size_t(GraphicsAPI::Metal) + 1;

        // Constant-initialized, so it's there for registrations made by other libraries'
        // static objects before main, whatever order those run in.
        GraphicsContextFactory g_factories[kGraphicsAPICount] = {};

        std::optional<GraphicsAPI> g_defaultOverride;

        bool IsKnown(GraphicsAPI api) { return size_t(api) < kGraphicsAPICount; }
    }

    void RegisterGraphicsBackend(GraphicsAPI api, GraphicsContextFactory factory)
    {
        if (api != GraphicsAPI::None && IsKnown(api))
            g_factories[size_t(api)] = factory;
    }

    bool IsGraphicsBackendRegistered(GraphicsAPI api)
    {
        return api == GraphicsAPI::None || (IsKnown(api) && g_factories[size_t(api)] != nullptr);
    }

    std::unique_ptr<GraphicsContext> CreateGraphicsContext(GraphicsAPI api)
    {
        if (api == GraphicsAPI::None)
            return std::make_unique<NullGraphicsContext>();
        if (!IsGraphicsBackendRegistered(api))
            return nullptr;
        return g_factories[size_t(api)]();
    }

    std::unique_ptr<GraphicsContext> CreateDefaultGraphicsContext()
    {
        if (g_defaultOverride)
            return CreateGraphicsContext(*g_defaultOverride);
        // Metal where it's there (macOS), then Vulkan.
        for (const GraphicsAPI api : { GraphicsAPI::Metal, GraphicsAPI::Vulkan })
            if (IsGraphicsBackendRegistered(api))
                return CreateGraphicsContext(api);
        return CreateGraphicsContext(GraphicsAPI::None);
    }

    bool SetDefaultGraphicsAPIOverride(std::optional<GraphicsAPI> api)
    {
        if (api && !IsGraphicsBackendRegistered(*api))
            return false;
        g_defaultOverride = api;
        return true;
    }

    std::string_view GraphicsAPIBuildOption(GraphicsAPI api)
    {
        switch (api)
        {
        case GraphicsAPI::Vulkan: return "TACHYON_VULKAN";
        case GraphicsAPI::D3D12:  return "TACHYON_D3D12";
        case GraphicsAPI::SDLGPU: return "TACHYON_SDLGPU";
        case GraphicsAPI::Metal:  return "TACHYON_METAL";
        default:                  return {};
        }
    }

    std::string_view GraphicsAPIBackendLibrary(GraphicsAPI api)
    {
        switch (api)
        {
        case GraphicsAPI::Vulkan: return "TachyonUI::gui_backend_vulkan";
        case GraphicsAPI::D3D12:  return "TachyonUI::gui_backend_d3d12";
        case GraphicsAPI::SDLGPU: return "TachyonUI::gui_backend_sdlgpu";
        case GraphicsAPI::Metal:  return "TachyonUI::gui_backend_metal";
        default:                  return {};
        }
    }
}
