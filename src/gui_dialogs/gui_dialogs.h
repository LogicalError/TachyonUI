#pragma once

// Dialogs: message boxes, toasts and banners, and progress (bars, spinners, tasks). A library
// of its own on gui_controls, in namespace tachyon::dialogs: each control is a free function
// that takes the application, and keeps what it needs from frame to frame in the app.
//
//     if (int choice = dialogs::MessageDialog(app, context, desc); choice >= 0)
//         ...
//     dialogs::ShowToast(app, context, dialogs::ToastDesc{ .severity = dialogs::Severity::Success, .title = "Saved" });

#include <gui_controls/gui_application.h>
#include <gui_dialogs/gui_message_dialog_types.h>
#include <gui_dialogs/gui_notification_types.h>
#include <gui_dialogs/gui_progress_types.h>

#include <gui_core/gui_recent_id_map.h>

#include <cstdint>
#include <functional>
#include <source_location>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace tachyon::dialogs
{
    /// @addtogroup controls
    /// @{

    /// The dialogs' styles, looked up by their CSS classes each time the styles load.
    struct Styles
    {
        StyleRef messageBoxStyleRef {};   ///< MessageDialog: the window
        StyleRef messageBoxCloseStyleRef {};   ///< MessageDialog: the close button, top right
        StyleRef messageBoxBodyStyleRef {};   ///< MessageDialog: the icon and text row
        StyleRef messageBoxWarningStyleRef {};   ///< MessageDialog: severity circle, warning / quit
        StyleRef messageBoxQuestionStyleRef {};   ///< MessageDialog: severity circle, question / info
        StyleRef messageBoxErrorStyleRef {};   ///< MessageDialog: severity circle, error
        StyleRef messageBoxTextStyleRef {};   ///< MessageDialog: title, message and extras
        StyleRef messageBoxTitleStyleRef {};   ///< MessageDialog: the title
        StyleRef messageBoxMessageStyleRef {};   ///< MessageDialog: the message
        StyleRef messageBoxWellStyleRef {};   ///< MessageDialog: the affected items
        StyleRef messageBoxItemStyleRef {};   ///< MessageDialog: an affected item's row
        StyleRef messageBoxItemDotStyleRef {};   ///< MessageDialog: an affected item's dot
        StyleRef messageBoxItemNameStyleRef {};   ///< MessageDialog: an affected item's name
        StyleRef messageBoxItemMetaStyleRef {};   ///< MessageDialog: an affected item's extra info
        StyleRef messageBoxDetailsToggleStyleRef {};   ///< MessageDialog: "Details" with its chevron
        StyleRef messageBoxDetailsStyleRef {};   ///< MessageDialog: the details, monospace in a well
        StyleRef progressBarStyleRef {};   ///< ProgressBar's track, 6px high
        StyleRef progressBarSmallStyleRef {};   ///< the 4px track, for lists and the status bar
        StyleRef progressFillStyleRef {};   ///< the part done
        StyleRef progressFillFailedStyleRef {};   ///< the part done of a failed one, in the error color
        StyleRef progressSegmentStyleRef {};   ///< the segment sliding along a bar of unknown length
        StyleRef circularProgressStyleRef {};   ///< CircularProgress: its size and its percentage's text
        StyleRef skeletonStyleRef {};   ///< Skeleton: a placeholder bar
        StyleRef skeletonShineStyleRef {};   ///< the shine sweeping across it
        VisualColorStyleIndex progressTrackColor {};   ///< --line-subtle: a spinner's ring
        VisualColorStyleIndex progressArcColor {};   ///< --accent: a spinner's arc
        StyleRef progressFillPausedStyleRef {};   ///< the part done of a paused one, in the warning color
        StyleRef taskProgressStyleRef {};   ///< TaskProgress: name row, bar, detail
        StyleRef taskProgressHeaderStyleRef {};   ///< its name row
        StyleRef taskProgressNameStyleRef {};   ///< the name
        StyleRef taskProgressFailedStyleRef {};   ///< the name with the error icon
        StyleRef taskProgressDoneStyleRef {};   ///< the name with the check
        StyleRef taskProgressPercentStyleRef {};   ///< the percent, monospace
        StyleRef taskProgressNoteStyleRef {};   ///< a note such as the time taken, monospace
        StyleRef taskProgressCancelStyleRef {};   ///< the cancel button
        StyleRef taskProgressRetryStyleRef {};   ///< the Retry button
        StyleRef taskProgressPauseStyleRef {};   ///< a background task's pause / resume button
        StyleRef taskProgressDetailStyleRef {};   ///< the line under the bar
        StyleRef taskProgressErrorStyleRef {};   ///< the line under the bar once failed: why
        StyleRef progressStepsStyleRef {};   ///< ProgressSteps: the rows
        StyleRef progressStepStyleRef {};   ///< a step's row
        StyleRef progressStepDoneStyleRef {};   ///< a done step's glyph: a check on an --ok disc
        StyleRef progressStepFailedStyleRef {};   ///< a failed step's: a cross on an --error disc
        StyleRef progressStepWaitingStyleRef {};   ///< a pending step's: a dashed ring
        StyleRef progressStepPausedStyleRef {};   ///< a paused step's: a dashed ring in --warn
        StyleRef progressStepBodyStyleRef {};   ///< its name and bar
        StyleRef progressStepNameStyleRef {};   ///< the name of a step started or done
        StyleRef progressStepPendingStyleRef {};   ///< the name of a step to come
        StyleRef progressStepHeaderStyleRef {};   ///< a step's line: glyph, name and note
        StyleRef progressStepErrorStyleRef {};   ///< "failed", at the end of a failed step's line
        StyleRef statusProgressStyleRef {};   ///< StatusProgress: spinner, name, bar, count
        StyleRef tasksPillStyleRef {};   ///< BackgroundTasks' "3 tasks" pill
        StyleRef tasksPopoverStyleRef {};   ///< its popover
        StyleRef tasksPopoverHeaderStyleRef {};   ///< "Background tasks" and the count running
        StyleRef tasksPopoverTitleStyleRef {};   ///< "Background tasks"
        StyleRef tasksPopoverCountStyleRef {};   ///< the count running
        StyleRef tasksRowStyleRef {};   ///< a task's row
        StyleRef tasksRowBodyStyleRef {};   ///< its name and bar
        StyleRef tasksRowStateStyleRef {};   ///< its percent or state, monospace
        StyleRef toastStackStyleRef {};   ///< the toasts, a column in the window's corner
        StyleRef toastStyleRef {};   ///< one toast, on the popup surface
        StyleRef toastCircleStyleRefs[4] {};   ///< .toast-circle-info, -success, -warning, -error
        StyleRef toastContentStyleRef {};   ///< title row, body, progress and actions
        StyleRef toastHeaderStyleRef {};   ///< the title and its time
        StyleRef toastTitleStyleRef {};
        StyleRef toastTimeStyleRef {};   ///< "now", "4 min"
        StyleRef toastBodyStyleRef {};
        StyleRef toastBodyMonoStyleRef {};   ///< a body of code or file locations
        StyleRef toastProgressStyleRef {};   ///< the progress bar's track
        StyleRef toastProgressFillStyleRef {};
        StyleRef toastActionsStyleRef {};   ///< the row of actions
        StyleRef toastActionStyleRef {};   ///< the first action, in the link color
        StyleRef toastActionSecondaryStyleRef {};
        StyleRef toastDismissStyleRef {};
        StyleRef toastEarlierStyleRef {};   ///< "+N earlier"
        StyleRef bannerStyleRefs[4] {};   ///< .banner-info, -success, -warning, -error
        StyleRef bannerMessageStyleRefs[4] {};   ///< .banner-message-info, ...: the icon in the severity's color
        StyleRef bannerPrimaryStyleRef {};   ///< BannerActionKind::Primary
        StyleRef bannerSecondaryStyleRef {};
        StyleRef bannerLinkStyleRef {};

        /// Looks them all up in `theme`, after it loads.
        void Load(GUITheme& theme, StyleManager& styleManager);
    };

    /// What the dialogs keep from frame to frame, the app's to own (a member of its app class,
    /// say) and pass to each of them. It holds no pointer to the app.
    struct Context
    {
        Styles   styles;
        uint32_t stylesGeneration = 0;   ///< the app's StylesGeneration the styles were looked up at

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
    };

    /// The dialogs' styles in `app`'s theme, looked up again after each theme load.
    const Styles& GetStyles(GUIApplication& app, Context& context);

    /// After everything the frame builds: brings the toasts over the rest of their window,
    /// draws the scrims that dim windows under a message dialog, and drops the state of
    /// dialogs no longer built. Call it last in OnGUI, every frame.
    void EndGUI(GUIApplication& app, Context& context);

    /// Gives back what the dialogs hold (static IDs, popover windows). Call it before
    /// GUIApplication::Cleanup, while the app's windows are still there.
    void Cleanup(GUIApplication& app, Context& context);

    /// A button at work: a spinner in place of its icon and `busyText` ("Saving...") in
    /// place of its text, as wide as it was before, and clicks ignored. While `busy` is
    /// false it's an ordinary Button; empty `busyText` keeps the text.
    bool        BusyButton(GUIApplication& app, Context& context, ID id, const GUIContent& content, bool busy, std::string_view busyText,
                           std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, in the theme's button style.
    inline bool BusyButton(GUIApplication& app, Context& context, ID id, const GUIContent& content, bool busy, std::string_view busyText,
                           std::function<void()> onClick, LayoutOverride&& constraints = {}) { return BusyButton(app, context, id, content, busy, busyText, std::move(onClick), app.theme.controls->button, std::move(constraints)); }


    /// @name Progress and loading
    /// Spinners, the sliding segment and the skeleton's shine move every frame; a
    /// BeginCached scope holding one is rebuilt every frame (ElementFlags::Animated).
    ///@{

    /// A bar `value` (0 to 1, clamped) of the way full; `failed` fills it in the error
    /// color, for work that stopped. The theme's bar is 6px high; progressBarSmallStyleRef's
    /// is 4px, for lists and the status bar.
    void        ProgressBar(GUIApplication& app, Context& context, ID id, float value, bool failed, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, not failed, in the theme's bar style.
    inline void ProgressBar(GUIApplication& app, Context& context, ID id, float value, LayoutOverride&& constraints = {}) { ProgressBar(app, context, id, value, false, GetStyles(app, context).progressBarStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline void ProgressBar(GUIApplication& app, Context& context, float value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { ProgressBar(app, context, app.idManager.AllocateDynamicID(site), value, false, GetStyles(app, context).progressBarStyleRef, std::move(constraints)); }

    /// A bar for work of unknown length: a segment with soft ends slides along it, from
    /// start to end every 1.2 s.
    void        IndeterminateProgressBar(GUIApplication& app, Context& context, ID id, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, in the theme's bar style.
    inline void IndeterminateProgressBar(GUIApplication& app, Context& context, ID id, LayoutOverride&& constraints = {}) { IndeterminateProgressBar(app, context, id, GetStyles(app, context).progressBarStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline void IndeterminateProgressBar(GUIApplication& app, Context& context, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { IndeterminateProgressBar(app, context, app.idManager.AllocateDynamicID(site), GetStyles(app, context).progressBarStyleRef, std::move(constraints)); }

    /// A ring with an arc going round it, a turn every 0.8 s, in the theme's track and
    /// accent colors: work under way. 12, 16 or 18px across unless `constraints` say.
    void        Spinner(GUIApplication& app, Context& context, ID id, SpinnerSize size = SpinnerSize::Medium, LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline void Spinner(GUIApplication& app, Context& context, SpinnerSize size = SpinnerSize::Medium, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Spinner(app, context, app.idManager.AllocateDynamicID(site), size, std::move(constraints)); }

    /// A ring filled `value` (0 to 1, clamped) of the way round, clockwise from the top,
    /// the percentage in its middle. The theme's is 36px across.
    void        CircularProgress(GUIApplication& app, Context& context, ID id, float value, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, in the theme's style.
    inline void CircularProgress(GUIApplication& app, Context& context, ID id, float value, LayoutOverride&& constraints = {}) { CircularProgress(app, context, id, value, GetStyles(app, context).circularProgressStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline void CircularProgress(GUIApplication& app, Context& context, float value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { CircularProgress(app, context, app.idManager.AllocateDynamicID(site), value, GetStyles(app, context).circularProgressStyleRef, std::move(constraints)); }

    /// A placeholder bar where content is still loading, sized as the content it stands
    /// for (give it a width), with a shine sweeping across it every 1.5 s; still with
    /// reduced motion.
    void        Skeleton(GUIApplication& app, Context& context, ID id, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, in the theme's style.
    inline void Skeleton(GUIApplication& app, Context& context, ID id, LayoutOverride&& constraints = {}) { Skeleton(app, context, id, GetStyles(app, context).skeletonStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline void Skeleton(GUIApplication& app, Context& context, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Skeleton(app, context, app.idManager.AllocateDynamicID(site), GetStyles(app, context).skeletonStyleRef, std::move(constraints)); }

    /// A piece of work in full: its name and percent (or `note`) over its bar, a cancel
    /// button when `onCancel` is set, and `detail` under it. Failed: the error icon, the bar
    /// in the error color, the reason in error text and a Retry button when `onRetry` is
    /// set, with a turning arrow. Done: a check, the name and `note` (how long it took) on one line.
    void        TaskProgress(GUIApplication& app, Context& context, ID id, const ProgressTask& task, LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline void TaskProgress(GUIApplication& app, Context& context, const ProgressTask& task, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { TaskProgress(app, context, app.idManager.AllocateDynamicID(site), task, std::move(constraints)); }

    /// The steps of a longer job, one a row: a glyph for its state (a check once done, a
    /// spinner while running, a dashed ring while pending, a cross and "failed" once failed),
    /// its name, and its `note` (or percent) at the end of the line; under the running one, a
    /// small bar and its `detail`, in line with the names.
    void        ProgressSteps(GUIApplication& app, Context& context, ID id, std::span<const ProgressTask> steps, LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline void ProgressSteps(GUIApplication& app, Context& context, std::span<const ProgressTask> steps, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { ProgressSteps(app, context, app.idManager.AllocateDynamicID(site), steps, std::move(constraints)); }

    /// A piece of work in a status bar: a small spinner, its name, a 120px bar and its
    /// `note` ("1,240 / 3,800") or percent.
    void        StatusProgress(GUIApplication& app, Context& context, ID id, const ProgressTask& task, LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline void StatusProgress(GUIApplication& app, Context& context, const ProgressTask& task, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { StatusProgress(app, context, app.idManager.AllocateDynamicID(site), task, std::move(constraints)); }

    /// A "3 tasks" pill with a chevron, for a status bar, that opens a popover listing `tasks`: each with its
    /// name, a small bar, its percent or state and a cancel button when `onCancel` is set.
    /// Shows nothing while `tasks` is empty. Returns whether the popover is open.
    bool        BackgroundTasks(GUIApplication& app, Context& context, ID id, std::span<const ProgressTask> tasks, LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline bool BackgroundTasks(GUIApplication& app, Context& context, std::span<const ProgressTask> tasks, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BackgroundTasks(app, context, app.idManager.AllocateDynamicID(site), tasks, std::move(constraints)); }

    ///@}


    /// A modal question with verb buttons, centered. Call it every frame while asking; it
    /// returns the index of the button chosen (once, on the frame after), else -1. Esc and
    /// the close button choose desc.cancelButton; Alt + a button's first letter chooses it.
    int         MessageDialog(GUIApplication& app, Context& context, ID id, const MessageDialogDesc& desc, StyleRef style);
    /// As above, in the theme's message box style.
    inline int  MessageDialog(GUIApplication& app, Context& context, ID id, const MessageDialogDesc& desc) { return MessageDialog(app, context, id, desc, GetStyles(app, context).messageBoxStyleRef); }
    /// As above, with the call site as the ID.
    inline int  MessageDialog(GUIApplication& app, Context& context, const MessageDialogDesc& desc, StyleRef style, std::source_location site = std::source_location::current()) { return MessageDialog(app, context, app.idManager.AllocateDynamicID(site), desc, style); }
    /// As above, with the call site as the ID, in the theme's message box style.
    inline int  MessageDialog(GUIApplication& app, Context& context, const MessageDialogDesc& desc, std::source_location site = std::source_location::current()) { return MessageDialog(app, context, app.idManager.AllocateDynamicID(site), desc, GetStyles(app, context).messageBoxStyleRef); }

    /// Shows a toast in the corner of the window that builds Toasts. Errors stay until
    /// dismissed; the rest go after about 6 s (not while the pointer is over the toasts, nor
    /// while a progress bar is short of 1).
    ToastID     ShowToast(GUIApplication& app, Context& context, ToastDesc desc);
    /// A shown toast's description, to change (its progress, its body); null once it's gone.
    /// A change outside a frame shows at the next one: call RequestRedraw after it.
    ToastDesc*  FindToast(GUIApplication& app, Context& context, ToastID toast);
    /// Takes a toast away, as its close button does.
    void        DismissToast(GUIApplication& app, Context& context, ToastID toast);
    /// The toasts, in the current window's bottom-right corner over what's built before;
    /// call it last in the window. The newest is nearest the corner; ones past the fourth
    /// fold into a "+N earlier" pill, which shows them all.
    void        Toasts(GUIApplication& app, Context& context);
    /// A banner across the top of a panel: the message (`message.icon`, else the
    /// severity's) on the severity's tint, then `actions`, right-aligned.
    void        Banner(GUIApplication& app, Context& context, ID id, Severity severity, const GUIContent& message, std::span<const BannerAction> actions = {},
                       LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline void Banner(GUIApplication& app, Context& context, Severity severity, const GUIContent& message, std::span<const BannerAction> actions = {},
                       LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { Banner(app, context, app.idManager.AllocateDynamicID(site), severity, message, actions, std::move(constraints)); }

    /// @}
}
