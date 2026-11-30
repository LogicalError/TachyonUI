#pragma once

// Extensions: what a library of controls outside GUIApplication keeps per application. A
// control there is a free function that takes the app; its state and its theme parts live in
// an AppExtension the app makes on first use (GUIApplication::Extension<T>) and keeps until
// Cleanup, running its hooks along with the app's frames and theme loads.
//
//     class Dialogs : public AppExtension
//     {
//     public:
//         explicit Dialogs(GUIApplication& app) : AppExtension(app) {}
//         void OnStylesLoaded() override { toastStyle = app.theme.GetStyle("toast"); }
//         StyleRef toastStyle{};
//         std::vector<Toast> toasts;
//     };
//
//     void ShowToast(GUIApplication& app, ToastDesc desc)
//     {
//         app.Extension<Dialogs>().toasts.push_back(...);
//     }

#include <cstddef>

namespace tachyon
{
    class GUIApplication;

    /// The per-application part of a library of controls: derive from it, with a constructor
    /// that takes the GUIApplication&, and get it with GUIApplication::Extension<T>(). Its hooks
    /// run in the order the extensions were made.
    class AppExtension
    {
    public:
        explicit AppExtension(GUIApplication& owner) : app(owner) {}
        virtual ~AppExtension() = default;
        AppExtension(const AppExtension&) = delete;
        AppExtension& operator=(const AppExtension&) = delete;

        /// The styles have loaded: at the theme's first load, after every reload (which
        /// clears every StyleRef and color style), and when the extension is made after
        /// either. Look up the extension's styles here (theme.GetStyle with its CSS classes).
        virtual void OnStylesLoaded() {}
        /// Every element of the frame is declared, before layout: for moving or drawing over
        /// what the frame built. `frameTimeSecs` is the frame's time.
        virtual void OnPostConstruct(float frameTimeSecs) { (void)frameTimeSecs; }
        /// The frame is over: for dropping the state of controls no longer built.
        virtual void OnEndFrame() {}
        /// The app is cleaning up, with its windows and ID manager still there: for giving
        /// back static IDs and closing windows. The extension is destroyed after.
        virtual void OnCleanup() {}

        GUIApplication& app;   ///< the application this belongs to
    };

    namespace detail
    {
        /// A number for each extension type, the same in every application of the process.
        size_t NextAppExtensionSlot();
        template<class T>
        size_t AppExtensionSlot()
        {
            static const size_t slot = NextAppExtensionSlot();
            return slot;
        }
    }
}
