#pragma once

// The graphics backends an app can make by the API they render with: the ones registered,
// plus the null backend, which is always there. Linking TachyonUI::gui_backend_default
// registers every backend the library was built with before main starts.

#include <gui_core/graphics/gui_graphics_context.h>

#include <memory>
#include <string_view>

namespace tachyon
{
    /// Makes a graphics backend, not yet initialized.
    using GraphicsContextFactory = std::unique_ptr<GraphicsContext> (*)();

    /// Makes `api`'s backend available to CreateGraphicsContext from now on; a later call for
    /// the same API replaces the factory, and null removes it. GraphicsAPI::None can't be
    /// replaced. Call it before any app starts: the registry isn't locked.
    void RegisterGraphicsBackend(GraphicsAPI api, GraphicsContextFactory factory);

    /// Whether CreateGraphicsContext can make `api`'s backend. Always true for None.
    bool IsGraphicsBackendRegistered(GraphicsAPI api);

    /// A graphics backend for `api`, not yet initialized: GraphicsAPI::None is the null
    /// backend, which draws nothing. Null when no backend is registered for that API.
    std::unique_ptr<GraphicsContext> CreateGraphicsContext(GraphicsAPI api);

    /// The default graphics backend, not yet initialized: Metal when it's registered (macOS),
    /// else Vulkan when it is, else the null backend.
    std::unique_ptr<GraphicsContext> CreateDefaultGraphicsContext();

    /// The build option that builds `api`'s backend: "TACHYON_VULKAN", "TACHYON_D3D12",
    /// "TACHYON_METAL", "TACHYON_SDLGPU".
    /// Empty for None, which is always there.
    std::string_view GraphicsAPIBuildOption(GraphicsAPI api);

    /// The library that holds `api`'s backend: "TachyonUI::gui_backend_vulkan" and so on.
    /// Empty for None, which is in gui_core.
    std::string_view GraphicsAPIBackendLibrary(GraphicsAPI api);
}
