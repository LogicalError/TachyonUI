#include <gui_dialogs/gui_dialogs_internal.h>
#include <gui_controls/gui_application_internal.h>

#include <gui_core/graphics/gui_custom_draw_context.h>
#include <gui_core/graphics/gui_renderer.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace tachyon::dialogs
{

    // ---------------------------------------------------------------------------
    // Progress bars, spinners, circular progress, skeletons and the busy button.
    // ---------------------------------------------------------------------------

    namespace
    {
        constexpr float kSlideSecs   = 1.2f;    // a sliding segment's trip along its bar
        constexpr float kSegmentPart = 0.26f;   // the segment's length, of its bar's
        constexpr float kSpinSecs    = 0.8f;    // a spinner's turn
        constexpr float kShineSecs   = 1.5f;    // a skeleton shine's trip across

        // How far through a loop of `loopSecs` an animation is at `timeSecs`: 0 to 1.
        float LoopPhase(float timeSecs, float loopSecs)
        {
            const float loops = timeSecs / loopSecs;
            return loops - std::floor(loops);
        }

        float Clamped01(float value)
        {
            return std::isnan(value) ? 0.0f : std::clamp(value, 0.0f, 1.0f);
        }

        // Whole percents, rounded down, so 100 shows only once it's done.
        int WholePercent(float value)
        {
            return int(std::floor(Clamped01(value) * 100.0f));
        }

        // What a task shows beside its name: its note, else its percent while it runs (and
        // the value is known), else "paused" while paused.
        std::string StateText(const ProgressTask& task)
        {
            if (!task.note.empty())
                return std::string(task.note);
            if (task.state == TaskState::Paused)
                return "paused";
            if (task.state == TaskState::Running && task.value >= 0.0f)
                return std::to_string(WholePercent(task.value)) + "%";
            return {};
        }

        // `rect` without `inset` pixels at either end: a bar's straight part, between its
        // round ends.
        IntRect InsetEnds(IntRect rect, int32_t inset)
        {
            inset = std::clamp(inset, 0, rect.w / 2);
            return IntRect{ rect.x + inset, rect.y, rect.w - 2 * inset, rect.h };
        }

        // A spinner's size, the radius of its ring and the ring's width, in CSS px.
        struct SpinnerMetrics
        {
            int32_t size;
            float   radius;
            float   width;
        };

        SpinnerMetrics MetricsOf(SpinnerSize size)
        {
            switch (size)
            {
                case SpinnerSize::Small: return { 12, 4.5f, 1.5f };
                case SpinnerSize::Large: return { 18, 7.5f, 2.0f };
                default:                 return { 16, 6.5f, 2.0f };
            }
        }
    }

    static void TaskBar(GUIApplication& app, Context& context, ID id, const ProgressTask& task, StyleRef trackStyle, LayoutOverride&& constraints);
    static void StepGlyph(GUIApplication& app, Context& context, ID id, TaskState state);

    void ProgressBar(GUIApplication& app, Context& context, ID id, float value, bool failed, StyleRef style, LayoutOverride&& constraints)
    {
        TaskBar(app, context, id, ProgressTask{ .value = Clamped01(value), .state = failed ? TaskState::Failed : TaskState::Running },
                style, std::move(constraints));
    }

    static void TaskBar(GUIApplication& app, Context& context, ID id, const ProgressTask& task, StyleRef trackStyle, LayoutOverride&& constraints)
    {
        Context& d = Prepare(app, context);
        // Under way with no telling how far: the sliding segment.
        if (task.state == TaskState::Running && task.value < 0.0f)
        {
            IndeterminateProgressBar(app, context, id, trackStyle, std::move(constraints));
            return;
        }
        const ElementRef track = app.RegisterElement(Element{ .id = id, .styleRef = trackStyle, .flags = ElementFlags::NoInput },
                                                 std::move(constraints));
        const float done = task.state == TaskState::Done ? 1.0f : Clamped01(task.value);
        const StyleRef fillStyle = task.state == TaskState::Failed ? d.styles.progressFillFailedStyleRef
                                 : task.state == TaskState::Paused ? d.styles.progressFillPausedStyleRef
                                                                   : d.styles.progressFillStyleRef;
        const VisualBoxStyleIndex fill = fillStyle.visualBoxStyleIndex;
        VERIFY(app.elementStorage.AddCustomDraw(track, [done, fill](CustomDrawContext& ctx)
        {
            IntRect rect = ctx.ElementRect();
            rect.w = int32_t(float(rect.w) * done + 0.5f);
            if (rect.w > 0)
                ctx.RenderBox(rect, fill);
        }));
    }

    void IndeterminateProgressBar(GUIApplication& app, Context& context, ID id, StyleRef style, LayoutOverride&& constraints)
    {
        Context& d = Prepare(app, context);
        const ElementRef track = app.RegisterElement(Element{ .id = id, .styleRef = style,
                                                          .flags = ElementFlags::NoInput | ElementFlags::Animated },
                                                 std::move(constraints));
        const float phase = LoopPhase(app.guiStateManager.Interaction().GetFrameTime(), kSlideSecs);
        const VisualBoxStyleIndex segment = d.styles.progressSegmentStyleRef.visualBoxStyleIndex;
        VERIFY(app.elementStorage.AddCustomDraw(track, [phase, segment](CustomDrawContext& ctx)
        {
            // From just before the bar's start to just past its end, drawn only over the
            // bar's straight part, so its round ends stay the track's.
            const IntRect bar    = ctx.ElementRect();
            const int32_t length = std::max(1, int32_t(float(bar.w) * kSegmentPart + 0.5f));
            const IntRect piece{ bar.x - length + int32_t(float(bar.w + length) * phase + 0.5f), bar.y, length, bar.h };
            ctx.RenderBox(piece, InsetEnds(bar, bar.h / 2), segment);
        }));
    }

    void Spinner(GUIApplication& app, Context& context, ID id, SpinnerSize size, LayoutOverride&& constraints)
    {
        Context& d = Prepare(app, context);
        const SpinnerMetrics metrics = MetricsOf(size);
        const int32_t side = app.styleManager.Px(metrics.size);
        if (!constraints.HasFixedWidth())
            constraints.Width(Pixels{ side });
        if (!constraints.HasFixedHeight())
            constraints.Height(Pixels{ side });
        const ElementRef ref = app.RegisterElement(Element{ .id = id, .styleRef = app.theme.emptyHorzStyleRef,
                                                        .flags = ElementFlags::NoInput | ElementFlags::Animated },
                                               std::move(constraints));
        // The arc's start, in turns clockwise from the right; it starts at the top.
        const float start = LoopPhase(app.guiStateManager.Interaction().GetFrameTime(), kSpinSecs) - 0.25f;
        const VisualColorStyleIndex track = d.styles.progressTrackColor, arc = d.styles.progressArcColor;
        VERIFY(app.elementStorage.AddCustomDraw(ref, [metrics, start, track, arc](CustomDrawContext& ctx)
        {
            // Scaled to the room it has, so a spinner given another size keeps its shape.
            const IntRect inner = ctx.ElementInnerRect();
            const float   scale = float(std::min(inner.w, inner.h)) / float(metrics.size);
            if (!(scale > 0.0f))
                return;
            const float2 center{ float(inner.x) + float(inner.w) * 0.5f, float(inner.y) + float(inner.h) * 0.5f };
            const float  radius = metrics.radius * scale, width = metrics.width * scale;
            ctx.RenderCircle(center, radius, LineStyle{ .colorStyleIndex = track, .lineWidth = width });
            ctx.RenderArc(center, radius, width, start, 0.25f, arc);
        }));
    }

    void CircularProgress(GUIApplication& app, Context& context, ID id, float value, StyleRef style, LayoutOverride&& constraints)
    {
        Context& d = Prepare(app, context);
        const float done = Clamped01(value);
        const std::string percent = std::to_string(WholePercent(done));
        const ElementRef ref = app.RegisterElement(Element{ .id = id, .styleRef = style, .flags = ElementFlags::NoInput },
                                               percent, std::move(constraints));
        const VisualColorStyleIndex track = d.styles.progressTrackColor, arc = d.styles.progressArcColor;
        VERIFY(app.elementStorage.AddCustomDraw(ref, [done, track, arc](CustomDrawContext& ctx)
        {
            // A 3px ring of radius 15.5 in 36px, scaled to the room it has.
            const IntRect inner = ctx.ElementInnerRect();
            const float   scale = float(std::min(inner.w, inner.h)) / 36.0f;
            if (!(scale > 0.0f))
                return;
            const float2 center{ float(inner.x) + float(inner.w) * 0.5f, float(inner.y) + float(inner.h) * 0.5f };
            const float  radius = 15.5f * scale, width = 3.0f * scale;
            ctx.RenderCircle(center, radius, LineStyle{ .colorStyleIndex = track, .lineWidth = width });
            if (done > 0.0f)
                ctx.RenderArc(center, radius, width, -0.25f, done, arc);
        }));
    }

    void Skeleton(GUIApplication& app, Context& context, ID id, StyleRef style, LayoutOverride&& constraints)
    {
        Context& d = Prepare(app, context);
        const bool shines = !app.IsReducedMotion();
        const ElementRef ref = app.RegisterElement(Element{ .id = id, .styleRef = style,
                                                        .flags = ElementFlags::NoInput | (shines ? ElementFlags::Animated : ElementFlags::None) },
                                               std::move(constraints));
        if (!shines)
            return;
        const float phase = LoopPhase(app.guiStateManager.Interaction().GetFrameTime(), kShineSecs);
        const VisualBoxStyleIndex shine = d.styles.skeletonShineStyleRef.visualBoxStyleIndex;
        VERIFY(app.elementStorage.AddCustomDraw(ref, [phase, shine](CustomDrawContext& ctx)
        {
            // A band half the bar long (a short bar's at least four times its height) crossing
            // from before its start to past its end, over its straight part only.
            const IntRect bar  = ctx.ElementRect();
            const int32_t band = std::max(bar.w / 2, bar.h * 4);
            const IntRect piece{ bar.x - band + int32_t(float(bar.w + band) * phase + 0.5f), bar.y, band, bar.h };
            ctx.RenderBox(piece, InsetEnds(bar, bar.h / 2), shine);
        }));
    }

    bool BusyButton(GUIApplication& app, Context& context, ID id, const GUIContent& content, bool busy, std::string_view busyText,
                                    std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints)
    {
        Context& d = Prepare(app, context);
        if (!busy)
        {
            const bool clicked = app.Button(id, content, std::move(onClick), style, std::move(constraints));
            // Its width, kept once it's busy.
            if (const ElementRef ref = app.elementStorage.FindElementRefByID(id); ref.IsValid())
                VERIFY(app.elementStorage.AddPostLayout(ref, [state = &context, id](PostLayoutContext& ctx) { state->busyButtonWidths[id] = ctx.ElementRect().w; }));
            return clicked;
        }

        // Exactly as wide as it was, not grown or shrunk by the room around it.
        d.busyButtonWidths.Touch(id);   // kept while it's busy
        if (const int32_t* width = d.busyButtonWidths.Find(id); width != nullptr && !constraints.HasFixedWidth())
            constraints.Width(Pixels{ *width }).FlexGrow(0).FlexShrink(0);
        const IconID           icon = app.theme.SpinnerIcon(app.guiStateManager.Interaction().GetFrameTime());
        const std::string_view text = busyText.empty() ? content.text : busyText;
        app.ShowContentTooltip(id, content);
        style = app.ButtonGroupItemStyle(style);
        // Hovered and focused as a button is, but a click does nothing.
        const ElementRef ref = app.RegisterControl(
            Element{ .id = id, .eventHandler = app.MakeButtonHandler(nullptr), .styleRef = style, .flags = ElementFlags::Animated },
            [&app, icon, text](Element& element) {
                return app.textSystem->RegisterText(element.id, icon, text, element.styleRef, element.state);
            },
            std::move(constraints));
        app.NoteButtonGroupItem(ref);
        return false;
    }

    // ---------------------------------------------------------------------------
    // Built from those: a task in full, the steps of a job, a task in a status bar, and
    // the pill and popover listing the tasks running in the background.
    // ---------------------------------------------------------------------------

    void TaskProgress(GUIApplication& app, Context& context, ID id, const ProgressTask& task, LayoutOverride&& constraints)
    {
        Context& d = Prepare(app, context);
        app.BeginVertical(id, d.styles.taskProgressStyleRef, std::move(constraints));
        [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);

        app.BeginHorizontal(app.idManager.AllocateDynamicID("header"), d.styles.taskProgressHeaderStyleRef);
        const ID nameID = app.idManager.AllocateDynamicID("name");
        const bool failed = task.state == TaskState::Failed, done = task.state == TaskState::Done;
        if (failed || done)
        {
            const StyleRef nameStyle = failed ? d.styles.taskProgressFailedStyleRef : d.styles.taskProgressDoneStyleRef;
            const IconID   icon      = failed ? app.theme.invalidIcon : app.theme.menuCheckIcon;
            app.RegisterElement(Element{ .id = nameID,
                                     .textID = app.textSystem->RegisterText(nameID, icon, task.name, nameStyle, ElementState::None),
                                     .styleRef = nameStyle, .flags = ElementFlags::NoInput },
                            LayoutOverride{});
        }
        else
            app.Text(nameID, task.name, d.styles.taskProgressNameStyleRef);
        if (failed)
        {
            if (task.onRetry)
                app.Button(app.idManager.AllocateDynamicID("retry"), GUIContent{ app.theme.retryIcon, "Retry" }, task.onRetry, d.styles.taskProgressRetryStyleRef);
        }
        else if (const std::string state = StateText(task); !state.empty())
            app.Text(app.idManager.AllocateDynamicID("state"), state,
                 task.note.empty() ? d.styles.taskProgressPercentStyleRef : d.styles.taskProgressNoteStyleRef);
        if (task.onCancel && !failed && !done)
        {
            app.Button(app.idManager.AllocateDynamicID("cancel"), app.theme.tabCloseIcon, task.onCancel, d.styles.taskProgressCancelStyleRef);
            app.SetTooltip("Cancel");
        }
        app.EndHorizontal();

        // Done, it's one line: the check, the name and how long it took.
        if (!done)
        {
            TaskBar(app, context, app.idManager.AllocateDynamicID("bar"), task, d.styles.progressBarStyleRef, LayoutOverride{});
            if (!task.detail.empty())
                app.Text(app.idManager.AllocateDynamicID("detail"), task.detail,
                     failed ? d.styles.taskProgressErrorStyleRef : d.styles.taskProgressDetailStyleRef);
        }

        if (pushed)
            (void)app.idManager.PopParent();
        app.EndVertical();
    }

    static void StepGlyph(GUIApplication& app, Context& context, ID id, TaskState state)
    {
        Context& d = Prepare(app, context);
        if (state == TaskState::Running)
        {
            Spinner(app, context, id, SpinnerSize::Large);
            return;
        }
        const StyleRef style = state == TaskState::Done   ? d.styles.progressStepDoneStyleRef
                             : state == TaskState::Failed ? d.styles.progressStepFailedStyleRef
                             : state == TaskState::Paused ? d.styles.progressStepPausedStyleRef
                                                          : d.styles.progressStepWaitingStyleRef;
        const IconID icon = state == TaskState::Done   ? app.theme.boldCheckIcon
                          : state == TaskState::Failed ? app.theme.boldCrossIcon
                                                       : IconID::Invalid;
        app.RegisterElement(Element{ .id = id, .iconID = icon, .styleRef = style, .flags = ElementFlags::NoInput }, LayoutOverride{});
    }

    void ProgressSteps(GUIApplication& app, Context& context, ID id, std::span<const ProgressTask> steps, LayoutOverride&& constraints)
    {
        Context& d = Prepare(app, context);
        app.BeginVertical(id, d.styles.progressStepsStyleRef, std::move(constraints));
        [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);
        const ID rowsID = steps.empty() ? ID::Invalid() : app.idManager.AllocateRangedID(uint32_t(steps.size()), "steps");
        for (size_t i = 0; i < steps.size(); ++i)
        {
            const ProgressTask& step = steps[i];
            const ID rowID = app.idManager.GetSubID(rowsID, uint32_t(i));
            app.BeginVertical(rowID, d.styles.progressStepStyleRef);
            [[maybe_unused]] const bool inRow = app.idManager.PushParent(rowID);

            // One line: the glyph, the name, and its note or percent at the end.
            app.BeginHorizontal(app.idManager.AllocateDynamicID("header"), d.styles.progressStepHeaderStyleRef);
            StepGlyph(app, context, app.idManager.AllocateDynamicID("glyph"), step.state);
            app.Text(app.idManager.AllocateDynamicID("name"), step.name,
                 step.state == TaskState::Pending ? d.styles.progressStepPendingStyleRef : d.styles.progressStepNameStyleRef);
            if (step.state == TaskState::Failed && step.note.empty())
                app.Text(app.idManager.AllocateDynamicID("state"), "failed", d.styles.progressStepErrorStyleRef);
            else if (const std::string state = StateText(step); !state.empty())
                app.Text(app.idManager.AllocateDynamicID("state"), state, d.styles.taskProgressNoteStyleRef);
            app.EndHorizontal();

            // Under the step under way, in line with the names: a small bar and what it's doing.
            if (step.state == TaskState::Running)
            {
                app.BeginVertical(app.idManager.AllocateDynamicID("body"), d.styles.progressStepBodyStyleRef);
                TaskBar(app, context, app.idManager.AllocateDynamicID("bar"), step, d.styles.progressBarSmallStyleRef, LayoutOverride{});
                if (!step.detail.empty())
                    app.Text(app.idManager.AllocateDynamicID("detail"), step.detail, d.styles.taskProgressDetailStyleRef);
                app.EndVertical();
            }

            if (inRow)
                (void)app.idManager.PopParent();
            app.EndHorizontal();
        }
        if (pushed)
            (void)app.idManager.PopParent();
        app.EndVertical();
    }

    void StatusProgress(GUIApplication& app, Context& context, ID id, const ProgressTask& task, LayoutOverride&& constraints)
    {
        Context& d = Prepare(app, context);
        app.BeginHorizontal(id, d.styles.statusProgressStyleRef, std::move(constraints));
        [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);
        if (task.state == TaskState::Running)
            Spinner(app, context, app.idManager.AllocateDynamicID("spinner"), SpinnerSize::Small);
        // Short of room, the bar gives way and the name is read in full.
        app.StatusText(app.idManager.AllocateDynamicID("name"), task.name, app.theme.statusTextStyleRef, LayoutOverride{}.NoShrink());
        TaskBar(app, context, app.idManager.AllocateDynamicID("bar"), task, d.styles.progressBarSmallStyleRef,
                LayoutOverride{}.FlexBasis(Pixels{ app.styleManager.Px(120) }).NoGrow().FlexShrink(1).MinWidth(Pixels{ app.styleManager.Px(32) }));
        if (const std::string state = StateText(task); !state.empty())
            app.StatusText(app.idManager.AllocateDynamicID("state"), state, app.theme.statusTextMonoStyleRef);
        if (pushed)
            (void)app.idManager.PopParent();
        app.EndHorizontal();
    }

    bool BackgroundTasks(GUIApplication& app, Context& context, ID id, std::span<const ProgressTask> tasks, LayoutOverride&& constraints)
    {
        Context& d = Prepare(app, context);
        Context::TasksPopover& popover = d.tasksPopovers[id];
        if (tasks.empty())
        {
            popover.open = false;
            return false;
        }
        if (popover.windowID == ID::Invalid())
            popover.windowID = app.idManager.CreateStaticID();

        // Escape, with the keyboard on the pill, closes it.
        if (popover.open && app.TakeEscapeFor(popover.windowID, id))
            popover.open = false;

        const std::string label = tasks.size() == 1 ? "1 task" : std::to_string(tasks.size()) + " tasks";
        // Its chevron points where the list opens, and back while it's open.
        app.Button(id, GUIContent{ popover.open ? app.theme.dropdownArrowIcon : app.theme.dropdownArrowUpIcon, label },
               [state = &context, id] { state->tasksPopovers[id].open = !state->tasksPopovers[id].open; }, d.styles.tasksPillStyleRef,
               std::move(constraints));
        if (!popover.open)
            return false;
        // A press anywhere but on it or the pill closes it; the pill toggles it itself.
        app.CloseOnPressOutside(popover.windowID, id, [state = &context, id] { state->tasksPopovers[id].open = false; });

        // Above the pill, its right edge on the pill's: a status bar is at the bottom. It
        // takes no focus, so the keyboard stays where it was.
        auto place = LayoutOverride{}.Anchored(id, AnchorPlacement::OutsideTop | AnchorPlacement::InsideRight,
                                               { 0, int16_t(-app.styleManager.Px(4)) }, AutoFlipMode::FlipAvoidTarget);
        const ElementFlags flags = ElementFlags::WindowNoCaption | ElementFlags::WindowIsPopup
                                 | ElementFlags::Shadows | ElementFlags::WindowNotFocusable;
        if (app.BeginWindow(popover.windowID, d.styles.tasksPopoverStyleRef, std::move(place), flags))
        {
            [[maybe_unused]] const bool pushed = app.idManager.PushParent(popover.windowID);
            const auto running = std::count_if(tasks.begin(), tasks.end(),
                                               [](const ProgressTask& t) { return t.state == TaskState::Running; });
            const ID headerID = app.idManager.AllocateDynamicID("header");
            app.BeginHorizontal(headerID, d.styles.tasksPopoverHeaderStyleRef);
            app.Text(app.idManager.AllocateDynamicID("title"), "Background tasks", d.styles.tasksPopoverTitleStyleRef);
            app.Text(app.idManager.AllocateDynamicID("running"), std::to_string(running) + " running", d.styles.tasksPopoverCountStyleRef);
            app.EndHorizontal();

            const ID rowsID = app.idManager.AllocateRangedID(uint32_t(tasks.size()), "tasks");
            for (size_t i = 0; i < tasks.size(); ++i)
            {
                const ProgressTask& task = tasks[i];
                const ID rowID = app.idManager.GetSubID(rowsID, uint32_t(i));
                app.BeginHorizontal(rowID, d.styles.tasksRowStyleRef);
                [[maybe_unused]] const bool inRow = app.idManager.PushParent(rowID);
                app.BeginVertical(app.idManager.AllocateDynamicID("body"), d.styles.tasksRowBodyStyleRef);
                app.Text(app.idManager.AllocateDynamicID("name"), task.name, d.styles.taskProgressNameStyleRef);
                TaskBar(app, context, app.idManager.AllocateDynamicID("bar"), task, d.styles.progressBarSmallStyleRef, LayoutOverride{});
                app.EndVertical();
                std::string state = StateText(task);
                if (state.empty())
                    state = task.state == TaskState::Failed ? "failed" : task.state == TaskState::Done ? "done" : "";
                app.Text(app.idManager.AllocateDynamicID("state"), state, d.styles.tasksRowStateStyleRef);
                if (task.onPause && (task.state == TaskState::Running || task.state == TaskState::Paused))
                {
                    const bool isPaused = task.state == TaskState::Paused;
                    app.Button(app.idManager.AllocateDynamicID("pause"), isPaused ? app.theme.timelinePlayIcon : app.theme.timelinePauseIcon,
                           task.onPause, d.styles.taskProgressPauseStyleRef);
                    app.SetTooltip((isPaused ? "Resume " : "Pause ") + std::string(task.name));
                }
                if (task.onCancel && (task.state == TaskState::Running || task.state == TaskState::Paused || task.state == TaskState::Pending))
                {
                    app.Button(app.idManager.AllocateDynamicID("cancel"), app.theme.tabCloseIcon, task.onCancel, d.styles.taskProgressCancelStyleRef);
                    app.SetTooltip("Cancel " + std::string(task.name));
                }
                if (inRow)
                    (void)app.idManager.PopParent();
                app.EndHorizontal();
            }
            if (pushed)
                (void)app.idManager.PopParent();
        }
        else
        {
            // Closed by the OS: that window is gone for good, so the next open makes another.
            popover.open = false;
            app.idManager.ReleaseStaticID(std::exchange(popover.windowID, ID::Invalid()));
        }
        app.EndWindow();
        return popover.open;
    }

} // namespace tachyon
