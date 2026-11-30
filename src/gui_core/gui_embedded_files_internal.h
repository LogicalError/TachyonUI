#pragma once

// Files compiled into the library, as cmake/EmbedFiles.cmake writes them.

#include <cstddef>
#include <span>
#include <string_view>

namespace tachyon::detail
{
    /// A file compiled into the library, named by a path relative to the resources
    /// ("themes/styles.css", "fonts/Inter/Inter-Regular.ttf", "box_shader.frag.spv").
    struct EmbeddedFile
    {
        std::string_view           key;
        std::span<const std::byte> data;
    };

    /// The default themes and fonts (empty with TACHYON_EMBED_RESOURCES off).
    std::span<const EmbeddedFile> EmbeddedResourceFiles();
    /// A graphics backend's compiled shaders, one pair per primitive kind, each in its own
    /// backend library and defined only where that backend is built: SPIR-V for Vulkan
    /// ("box_shader.vert.spv"), DXIL for Direct3D 12 ("box_shader.vert.dxil"), Metal source
    /// for Metal ("box_shader.vert.metal"), and SDL GPU's own (".sdl.spv", ".sdl.dxil",
    /// ".sdl.metal").
    std::span<const EmbeddedFile> VulkanShaderFiles();
    std::span<const EmbeddedFile> D3D12ShaderFiles();
    std::span<const EmbeddedFile> MetalShaderFiles();
    std::span<const EmbeddedFile> SDLGPUShaderFiles();

    /// The file whose key ends `path` at a folder boundary: "themes/styles.css" and
    /// "C:/app/resources/themes/../themes/styles.css" both find "themes/styles.css". The case
    /// must match on every platform, so a wrong case found on Windows fails there as it would on
    /// Linux. Empty when none does.
    std::span<const std::byte> FindEmbeddedFile(std::span<const EmbeddedFile> files, std::string_view path);
}
