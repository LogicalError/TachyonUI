#pragma once

// Not installed: the dialogs' state in each application, for the dialogs' own code and tests.

#include <gui_dialogs/gui_dialogs.h>

#include <gui_core/gui_recent_id_map.h>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace tachyon
{
    class DialogsExtension : public AppExtension
    {
    public:
        explicit DialogsExtension(GUIApplication& owner) : AppExtension(owner) {}

        void OnStylesLoaded() override;
        void OnPostConstruct(float frameTimeSecs) override;
        void OnEndFrame() override;
        void OnCleanup() override;

        DialogStyles styles;

        /// A BusyButton's width while it wasn't busy, kept while it is.
        RecentIDMap<int32_t> busyButtonWidths;

        /// BackgroundTasks' popover, per pill.
        struct TasksPopover
        {
            ID   windowID = ID::Invalid();
            bool open     = false;
        };
        RecentIDMap<TasksPopover> tasksPopovers;

        /// A toast shown: what it says, when it came and went, and its elements' parent ID.
        struct ShownToast
        {
            ToastID   handle = 0;
            ToastDesc desc;
            ID        id = ID::Invalid();   ///< static, released when it's gone
            float     shownAt = 0.0f;       ///< frame time, seconds
            float     leftAt  = -1.0f;      ///< when it started going; negative while it stays
            float     shownFor = 0.0f;      ///< seconds it has been shown without the pointer over the stack
        };
        std::vector<ShownToast> toasts;
        ToastID nextToast      = 0;
        float   toastsTime     = -1.0f;   ///< the frame time Toasts last ran at
        bool    toastsExpanded = false;   ///< "+N earlier" clicked: every toast shown
        ID      toastStackID   = ID::Invalid();
        bool    toastsBuilt    = false;   ///< built this frame: moved over its window after construction

        std::vector<TextStyle> mnemonicStyles;   ///< this frame's underlined mnemonic letters (MessageDialog)

        /// Windows dimmed under a modal dialog, by window ID: fading in while wanted, out after.
        struct ScrimFade { float amount = 0.0f; bool wanted = false; VisualColorStyleIndex color = VisualColorStyleIndex::Invalid; };
        std::unordered_map<ID, ScrimFade> scrims;
        float scrimTime = -1.0f;
        void DrawScrims(float now);

    private:
        void BringToastsToFront();
    };

    /// `app`'s dialogs, made on first use.
    inline DialogsExtension& Dialogs(GUIApplication& app) { return app.Extension<DialogsExtension>(); }
}
