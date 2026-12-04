#include <gui_dialogs/gui_dialogs_internal.h>
#include <gui_controls/controls_color_internal.h>   // SetColorStyle

#include <gui_core/graphics/gui_custom_draw_context.h>

#include <algorithm>
#include <string>
#include <utility>

namespace tachyon::dialogs
{
    void Styles::Load(GUITheme& theme, StyleManager& styleManager)
    {
        messageBoxStyleRef = theme.GetStyle("message-box");
        messageBoxCloseStyleRef = theme.GetStyle("message-box-close");
        messageBoxBodyStyleRef = theme.GetStyle("message-box-body");
        messageBoxWarningStyleRef = theme.GetStyle("message-box-warning");
        messageBoxQuestionStyleRef = theme.GetStyle("message-box-question");
        messageBoxErrorStyleRef = theme.GetStyle("message-box-error");
        messageBoxTextStyleRef = theme.GetStyle("message-box-text");
        messageBoxTitleStyleRef = theme.GetStyle("message-box-title");
        messageBoxMessageStyleRef = theme.GetStyle("message-box-message");
        messageBoxWellStyleRef = theme.GetStyle("message-box-well");
        messageBoxItemStyleRef = theme.GetStyle("message-box-item");
        messageBoxItemDotStyleRef = theme.GetStyle("message-box-item-dot");
        messageBoxItemNameStyleRef = theme.GetStyle("message-box-item-name");
        messageBoxItemMetaStyleRef = theme.GetStyle("message-box-item-meta");
        messageBoxDetailsToggleStyleRef = theme.GetStyle("message-box-details-toggle");
        messageBoxDetailsStyleRef = theme.GetStyle("message-box-details");
        progressBarStyleRef = theme.GetStyle("progress-bar");
        progressBarSmallStyleRef = theme.GetStyle("progress-bar-small");
        progressFillStyleRef = theme.GetStyle("progress-fill");
        progressFillFailedStyleRef = theme.GetStyle("progress-fill-failed");
        progressSegmentStyleRef = theme.GetStyle("progress-segment");
        circularProgressStyleRef = theme.GetStyle("circular-progress");
        skeletonStyleRef = theme.GetStyle("skeleton");
        skeletonShineStyleRef = theme.GetStyle("skeleton-shine");
        progressTrackColor = theme.VariableColor(styleManager, "--line-subtle", color4f{ 0.14f, 0.15f, 0.18f, 1.0f });
        progressArcColor = theme.VariableColor(styleManager, "--accent", color4f{ 0.42f, 0.61f, 1.0f, 1.0f });
        progressFillPausedStyleRef = theme.GetStyle("progress-fill-paused");
        taskProgressStyleRef = theme.GetStyle("task-progress");
        taskProgressHeaderStyleRef = theme.GetStyle("task-progress-header");
        taskProgressNameStyleRef = theme.GetStyle("task-progress-name");
        taskProgressFailedStyleRef = theme.GetStyle("task-progress-failed");
        taskProgressDoneStyleRef = theme.GetStyle("task-progress-done");
        taskProgressPercentStyleRef = theme.GetStyle("task-progress-percent");
        taskProgressNoteStyleRef = theme.GetStyle("task-progress-note");
        taskProgressCancelStyleRef = theme.GetStyle("task-progress-cancel");
        taskProgressRetryStyleRef = theme.GetStyle("task-progress-retry");
        taskProgressPauseStyleRef = theme.GetStyle("task-progress-pause");
        taskProgressDetailStyleRef = theme.GetStyle("task-progress-detail");
        taskProgressErrorStyleRef = theme.GetStyle("task-progress-error");
        progressStepsStyleRef = theme.GetStyle("progress-steps");
        progressStepStyleRef = theme.GetStyle("progress-step");
        progressStepDoneStyleRef = theme.GetStyle("progress-step-done");
        progressStepFailedStyleRef = theme.GetStyle("progress-step-failed");
        progressStepWaitingStyleRef = theme.GetStyle("progress-step-waiting");
        progressStepPausedStyleRef = theme.GetStyle("progress-step-paused");
        progressStepBodyStyleRef = theme.GetStyle("progress-step-body");
        progressStepNameStyleRef = theme.GetStyle("progress-step-name");
        progressStepPendingStyleRef = theme.GetStyle("progress-step-pending");
        progressStepHeaderStyleRef = theme.GetStyle("progress-step-header");
        progressStepErrorStyleRef = theme.GetStyle("progress-step-error");
        statusProgressStyleRef = theme.GetStyle("status-progress");
        tasksPillStyleRef = theme.GetStyle("tasks-pill");
        tasksPopoverStyleRef = theme.GetStyle("tasks-popover");
        tasksPopoverHeaderStyleRef = theme.GetStyle("tasks-popover-header");
        tasksPopoverTitleStyleRef = theme.GetStyle("tasks-popover-title");
        tasksPopoverCountStyleRef = theme.GetStyle("tasks-popover-count");
        tasksRowStyleRef = theme.GetStyle("tasks-row");
        tasksRowBodyStyleRef = theme.GetStyle("tasks-row-body");
        tasksRowStateStyleRef = theme.GetStyle("tasks-row-state");
        toastStackStyleRef = theme.GetStyle("toast-stack");
        toastStyleRef = theme.GetStyle("toast");
        toastContentStyleRef = theme.GetStyle("toast-content");
        toastHeaderStyleRef = theme.GetStyle("toast-header");
        toastTitleStyleRef = theme.GetStyle("toast-title");
        toastTimeStyleRef = theme.GetStyle("toast-time");
        toastBodyStyleRef = theme.GetStyle("toast-body");
        toastBodyMonoStyleRef = theme.GetStyle("toast-body-mono");
        toastProgressStyleRef = theme.GetStyle("toast-progress");
        toastProgressFillStyleRef = theme.GetStyle("toast-progress-fill");
        toastActionsStyleRef = theme.GetStyle("toast-actions");
        toastActionStyleRef = theme.GetStyle("toast-action");
        toastActionSecondaryStyleRef = theme.GetStyle("toast-action-secondary");
        toastDismissStyleRef = theme.GetStyle("toast-dismiss");
        toastEarlierStyleRef = theme.GetStyle("toast-earlier");
        bannerPrimaryStyleRef = theme.GetStyle("banner-primary");
        bannerSecondaryStyleRef = theme.GetStyle("banner-secondary");
        bannerLinkStyleRef = theme.GetStyle("banner-link");
        static constexpr const char* kSeverities[] = { "info", "success", "warning", "error" };
        for (int s = 0; s < 4; ++s)
        {
            toastCircleStyleRefs[s]   = theme.GetStyle(std::string("toast-circle-") + kSeverities[s]);
            bannerStyleRefs[s]        = theme.GetStyle(std::string("banner-") + kSeverities[s]);
            bannerMessageStyleRefs[s] = theme.GetStyle(std::string("banner-message-") + kSeverities[s]);
        }
    }

    namespace
    {
        // The toasts over everything their window built, wherever in it Toasts was called; a
        // modal's scrim, after them, still dims them.
        void BringToastsToFront(GUIApplication& app, Context& context)
        {
            if (!std::exchange(context.toastsBuilt, false))
                return;
            ElementRef stack = app.elementStorage.FindElementRefByID(context.toastStackID);
            if (!app.elementStorage.IsValidRef(stack))
                return;
            // Its window's last child, so the pointer finds it first; then drawn last.
            const IndexRange siblings = app.elementStorage.GetChildRange(app.elementStorage.GetParentRef(stack));
            if (!siblings.Empty() && stack.index + 1 < siblings.end)
            {
                if (app.elementStorage.MoveChild(stack.depth, siblings.begin, stack.index - siblings.begin,
                                             siblings.end - 1 - siblings.begin) == ElementStorageResult::Success)
                {
                    app.windowRegistry.ApplyElementMove(app.elementStorage.LastMove());
                    stack = app.elementStorage.FindElementRefByID(context.toastStackID);
                }
            }
            if (app.elementStorage.IsValidRef(stack))
                app.windowRegistry.MoveSubtreeToEnd(stack);
        }

        void DrawScrims(GUIApplication& app, Context& context, float now)
        {
            // Each dimmed window's scrim fades in (or out, after its dialog closed) over 120 ms,
            // eased out, drawn over everything in the window.
            constexpr float kFadeSecs = 0.12f;
            const float step = context.scrimTime < 0.0f ? 0.0f : std::max(0.0f, now - context.scrimTime) / kFadeSecs;
            context.scrimTime = now;
            for (auto it = context.scrims.begin(); it != context.scrims.end(); )
            {
                Context::ScrimFade& scrim = it->second;
                const bool wanted = std::exchange(scrim.wanted, false);
                scrim.amount = std::clamp(scrim.amount + (wanted ? step : -step), 0.0f, 1.0f);
                const ElementRef owner = app.windowRegistry.GetWindowRef(it->first);
                if ((scrim.amount <= 0.0f && !wanted) || !app.elementStorage.IsValidRef(owner))
                {
                    if (scrim.color != VisualColorStyleIndex::Invalid)
                        app.styleManager.DestroyColorStyle(scrim.color);
                    it = context.scrims.erase(it);
                    continue;
                }
                const float eased = 1.0f - (1.0f - scrim.amount) * (1.0f - scrim.amount) * (1.0f - scrim.amount);
                if (eased > 0.0f)
                {
                    SetColorStyle(app.styleManager, scrim.color, color4f{ app.theme.scrim.r / 255.0f, app.theme.scrim.g / 255.0f,
                                                                      app.theme.scrim.b / 255.0f, app.theme.scrim.a / 255.0f * eased });
                    VERIFY(app.elementStorage.AddCustomDrawAfter(owner, [color = scrim.color](CustomDrawContext& ctx)
                        { ctx.RenderQuad(ctx.ElementRect(), color); }));
                }
                ++it;
            }
        }
    }

    Context& Prepare(GUIApplication& app, Context& context)
    {
        if (context.stylesGeneration != app.StylesGeneration())
        {
            context.styles.Load(app.theme, app.styleManager);
            context.stylesGeneration = app.StylesGeneration();
            // The load cleared every color style, the scrims' with them.
            for (auto& [window, scrim] : context.scrims)
                scrim.color = VisualColorStyleIndex::Invalid;
        }
        return context;
    }

    const Styles& GetStyles(GUIApplication& app, Context& context) { return Prepare(app, context).styles; }

    void EndGUI(GUIApplication& app, Context& context)
    {
        Prepare(app, context);
        BringToastsToFront(app, context);
        // Scrims go over windows once everything in them is declared.
        DrawScrims(app, context, app.guiStateManager.Interaction().GetFrameTime());
        context.busyButtonWidths.EndFrame();
        context.tasksPopovers.EndFrame([&app](ID, Context::TasksPopover& popover) { app.RetireWindow(popover.windowID); return true; });
    }

    void Cleanup(GUIApplication& app, Context& context)
    {
        auto release = [&app](ID& id) {
            if (id != ID::Invalid() && id.GetMode() == IDMode::Static)
                app.idManager.ReleaseStaticID(id);
            id = ID::Invalid();
        };
        for (Context::ShownToast& toast : context.toasts)
            release(toast.id);
        context.toasts.clear();
        release(context.toastStackID);
        context.tasksPopovers.ForEach([&](ID, Context::TasksPopover& popover) { release(popover.windowID); });
        context.tasksPopovers.Clear();
    }
}
