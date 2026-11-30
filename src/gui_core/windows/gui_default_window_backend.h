#pragma once

// The window backend and clipboard an app gets when it doesn't set its own. Linking
// TachyonUI::gui_backend_default registers the built-in ones (SDL) before main starts.

#include <gui_core/memory/gui_allocation_hooks.h>
#include <gui_core/text/gui_clipboard.h>
#include <gui_core/windows/gui_window_backend.h>

#include <memory>

namespace tachyon
{
    /// Makes a window backend. `hooks`, when not null, are the app's allocation hooks, for a
    /// backend whose own library can take them; they outlive the backend.
    using WindowBackendFactory = std::unique_ptr<IWindowBackend> (*)(const AllocationHooks* hooks);

    /// Makes a clipboard.
    using ClipboardFactory = std::unique_ptr<IClipboard> (*)();

    /// The window backend CreateDefaultWindowBackend makes from now on; null removes it. Call
    /// it before any app starts: the registry isn't locked.
    void RegisterDefaultWindowBackend(WindowBackendFactory factory);

    /// The clipboard CreateDefaultClipboard makes from now on; null goes back to a
    /// LocalClipboard. Call it before any app starts.
    void RegisterDefaultClipboard(ClipboardFactory factory);

    /// The registered window backend, or null when none is registered.
    std::unique_ptr<IWindowBackend> CreateDefaultWindowBackend(const AllocationHooks* hooks = nullptr);

    /// The registered clipboard, or a LocalClipboard, which only this process can read, when
    /// none is registered.
    std::unique_ptr<IClipboard> CreateDefaultClipboard();
}
