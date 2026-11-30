#include <gui_core/windows/gui_default_window_backend.h>

namespace tachyon
{
    namespace
    {
        // Constant-initialized, so they're there for registrations made by other libraries'
        // static objects before main, whatever order those run in.
        WindowBackendFactory g_windowBackend = nullptr;
        ClipboardFactory     g_clipboard     = nullptr;
    }

    void RegisterDefaultWindowBackend(WindowBackendFactory factory) { g_windowBackend = factory; }
    void RegisterDefaultClipboard(ClipboardFactory factory)         { g_clipboard = factory; }

    std::unique_ptr<IWindowBackend> CreateDefaultWindowBackend(const AllocationHooks* hooks)
    {
        return g_windowBackend ? g_windowBackend(hooks) : nullptr;
    }

    std::unique_ptr<IClipboard> CreateDefaultClipboard()
    {
        if (g_clipboard)
            return g_clipboard();
        return std::make_unique<LocalClipboard>();
    }
}
