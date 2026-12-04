#include <gui_dialogs/gui_dialogs_internal.h>
#include <gui_controls/gui_application_internal.h>

#include <gui_core/graphics/gui_custom_draw_context.h>
#include <gui_core/gui_easing.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace tachyon::dialogs
{

    // ---------------------------------------------------------------------------
    // Toasts in a window's corner, and banners across the top of a panel.
    // ---------------------------------------------------------------------------

    namespace
    {
        constexpr float kToastHideSecs = 6.0f;
        constexpr float kToastInSecs   = 0.18f;
        constexpr float kToastOutSecs  = 0.14f;
        constexpr int   kToastsShown   = 4;      // the rest fold into "+N earlier"
        constexpr int   kToastWidth    = 380;    // CSS px, as .toast sets: how far it slides
        constexpr int   kToastInset    = 16;     // from the window's edges, CSS px

        IconID SeverityIcon(const GUITheme& theme, Severity severity)
        {
            switch (severity)
            {
                case Severity::Success: return theme.menuCheckIcon;
                case Severity::Warning: return theme.alertIcon;
                case Severity::Error:   return theme.errorIcon;
                default:                return theme.infoIcon;
            }
        }

        // How long ago, as a toast says it: "now", "4 min", "2 h".
        std::string Ago(float secs)
        {
            if (secs < 60.0f)
                return "now";
            if (secs < 3600.0f)
                return std::to_string(int(secs / 60.0f)) + " min";
            return std::to_string(int(secs / 3600.0f)) + " h";
        }

        // Seconds until Ago(secs) says something else: the next minute, or hour.
        float UntilAgoChanges(float secs)
        {
            const float unit = secs < 3600.0f ? 60.0f : 3600.0f;
            return unit - std::fmod(std::max(0.0f, secs), unit);
        }

        // It goes by itself: not an error, and no progress bar short of the end.
        bool HidesItself(const ToastDesc& desc)
        {
            return desc.severity != Severity::Error && (!desc.progress || *desc.progress >= 1.0f);
        }
    }

    ToastID ShowToast(GUIApplication& app, Context& context, ToastDesc desc)
    {
        Context& d = Prepare(app, context);
        Context::ShownToast toast;
        toast.handle  = ++d.nextToast;
        toast.desc    = std::move(desc);
        toast.id      = app.idManager.CreateStaticID();
        toast.shownAt = app.guiStateManager.Interaction().GetFrameTime();
        d.toasts.push_back(std::move(toast));
        app.RequestRedraw();   // shown from a handler or outside a frame: drawn without waiting for input
        return d.toasts.back().handle;
    }

    ToastDesc* FindToast(GUIApplication& app, Context& context, ToastID toast)
    {
        Context& d = Prepare(app, context);
        for (Context::ShownToast& shown : d.toasts)
            if (shown.handle == toast && shown.leftAt < 0.0f)
                return &shown.desc;
        return nullptr;
    }

    void DismissToast(GUIApplication& app, Context& context, ToastID toast)
    {
        Context& d = Prepare(app, context);
        for (Context::ShownToast& shown : d.toasts)
            if (shown.handle == toast && shown.leftAt < 0.0f)
            {
                shown.leftAt = app.guiStateManager.Interaction().GetFrameTime();
                app.RequestRedraw();   // its slide out
            }
    }

    void Toasts(GUIApplication& app, Context& context)
    {
        Context& d = Prepare(app, context);
        const float now = app.guiStateManager.Interaction().GetFrameTime();
        const float dt  = d.toastsTime < 0.0f ? 0.0f : std::max(0.0f, now - d.toastsTime);
        const float lastToasts = d.toastsTime;
        d.toastsTime = now;
        const bool reduced = app.IsReducedMotion();

        if (d.toastStackID == ID::Invalid())
            d.toastStackID = app.idManager.CreateStaticID();
        const bool hovered = (app.guiStateManager.GetCurrentState(d.toastStackID) & ElementState::Hover) != ElementState::None;

        // Gone once slid out; the ones that go by themselves count down while not hovered.
        for (size_t i = d.toasts.size(); i-- > 0; )
        {
            Context::ShownToast& toast = d.toasts[i];
            if (toast.leftAt >= 0.0f && (reduced || now - toast.leftAt >= kToastOutSecs))
            {
                app.idManager.ReleaseStaticID(toast.id);
                d.toasts.erase(d.toasts.begin() + ptrdiff_t(i));
                continue;
            }
            if (toast.leftAt < 0.0f && HidesItself(toast.desc))
            {
                if (!hovered)
                    toast.shownFor += dt;
                if (toast.shownFor >= kToastHideSecs)
                    toast.leftAt = now;
                else if (!hovered)
                    app.ScheduleFrameAt(now + (kToastHideSecs - toast.shownFor));   // time to go
            }
            // Its age, by the minute.
            if (toast.leftAt < 0.0f)
                app.ScheduleFrameAt(now + UntilAgoChanges(now - toast.shownAt + std::max(0.0f, toast.desc.age)));
        }
        if (d.toasts.empty())
        {
            d.toastsExpanded = false;
            return;
        }

        // The newest nearest the corner: the stack is oldest first, from the bottom up.
        const int count = int(d.toasts.size());
        const int folded = d.toastsExpanded ? 0 : std::max(0, count - kToastsShown);
        if (folded == 0 && count <= kToastsShown)
            d.toastsExpanded = false;

        // In the window's bottom-right corner, or just above its status bar: one built this
        // frame, or the last one if this window builds it after the toasts.
        const ID windowID = app.windowRegistry.GetCurrentWindowID();
        const int32_t inset = app.styleManager.Px(kToastInset);
        LayoutOverride corner = LayoutOverride{}.Anchored(windowID, AnchorPlacement::InsideRight | AnchorPlacement::InsideBottom, -inset, -inset);
        if (const GUIApplication::StatusBarSeen bar = app.LastStatusBar(windowID); bar.id != ID::Invalid() && bar.builtAt >= lastToasts)
            corner = LayoutOverride{}.Anchored(bar.id, AnchorPlacement::InsideRight | AnchorPlacement::OutsideTop, -inset, -inset);
        const ElementRef stackRef = app.RegisterElement(
            tachyon::Element{ .id = d.toastStackID, .styleRef = d.styles.toastStackStyleRef,
                              .flags = ElementFlags::PropagatesDescendantState,
                              .state = app.guiStateManager.GetCurrentState(d.toastStackID) },
            std::move(corner));
        VERIFY(app.elementStorage.BeginChildren());
        [[maybe_unused]] const bool pushed = app.idManager.PushParent(d.toastStackID);

        if (folded > 0)
            app.Button(app.idManager.AllocateDynamicID("earlier"), "+" + std::to_string(folded) + " earlier",
                   [state = &context] { state->toastsExpanded = true; }, d.styles.toastEarlierStyleRef, LayoutOverride{}.NoGrow().NoShrink());

        for (int i = folded; i < count; ++i)
        {
            Context::ShownToast& toast = d.toasts[size_t(i)];
            const ToastDesc& desc = toast.desc;
            const ToastID handle = toast.handle;

            // It slides in from the right, and out again when it goes.
            float shown = 1.0f;
            if (!reduced)
            {
                shown = std::clamp((now - toast.shownAt) / kToastInSecs, 0.0f, 1.0f);
                if (toast.leftAt >= 0.0f)
                    shown = std::min(shown, 1.0f - std::clamp((now - toast.leftAt) / kToastOutSecs, 0.0f, 1.0f));
            }
            const float eased = Easing::EaseOut(shown);
            const int32_t width = app.styleManager.Px(kToastWidth);   // .toast's
            LayoutOverride place = LayoutOverride{}.NoGrow().NoShrink();
            place.x = LayoutOverride{}.Relative(static_cast<int16_t>((1.0f - eased) * float(width + inset)), 0).x;

            app.RegisterElement(tachyon::Element{ .id = toast.id, .styleRef = d.styles.toastStyleRef,
                                              .state = app.guiStateManager.GetCurrentState(toast.id) }, std::move(place));
            VERIFY(app.elementStorage.BeginChildren());
            [[maybe_unused]] const bool inToast = app.idManager.PushParent(toast.id);

            const int severity = std::clamp(int(desc.severity), 0, 3);
            const IconID icon = desc.icon != IconID::Invalid ? desc.icon : SeverityIcon(app.theme, desc.severity);
            app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID("circle"), .iconID = icon,
                                              .styleRef = d.styles.toastCircleStyleRefs[severity], .flags = ElementFlags::NoInput },
                            LayoutOverride{});

            app.BeginVertical(app.idManager.AllocateDynamicID("content"), d.styles.toastContentStyleRef, LayoutOverride{}.FlexGrow(1));
            app.BeginHorizontal(app.idManager.AllocateDynamicID("header"), d.styles.toastHeaderStyleRef);
            const ID titleID = app.idManager.AllocateDynamicID("title");
            app.Text(titleID, desc.title, d.styles.toastTitleStyleRef, LayoutOverride{}.FlexGrow(1));
            app.Text(app.idManager.AllocateDynamicID("time"), Ago(now - toast.shownAt + std::max(0.0f, desc.age)), d.styles.toastTimeStyleRef);
            app.EndHorizontal();
            // The title on one line, all of it in its tooltip; the body on as many as it takes.
            app.SetTooltip(titleID, desc.title);
            if (!desc.body.empty())
                app.Text(app.idManager.AllocateDynamicID("body"), desc.body,
                     desc.monospaceBody ? d.styles.toastBodyMonoStyleRef : d.styles.toastBodyStyleRef);
            if (desc.progress)
            {
                const ElementRef track = app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID("progress"),
                                                                           .styleRef = d.styles.toastProgressStyleRef,
                                                                           .flags = ElementFlags::NoInput }, LayoutOverride{});
                const float done = std::clamp(*desc.progress, 0.0f, 1.0f);
                const VisualBoxStyleIndex fill = d.styles.toastProgressFillStyleRef.visualBoxStyleIndex;
                VERIFY(app.elementStorage.AddCustomDrawAfter(track, [done, fill](CustomDrawContext& ctx)
                {
                    IntRect rect = ctx.ElementRect();
                    rect.w = int32_t(float(rect.w) * done + 0.5f);
                    if (rect.w > 0)
                        ctx.RenderBox(rect, fill);
                }));
            }
            if (!desc.actions.empty())
            {
                app.BeginHorizontal(app.idManager.AllocateDynamicID("actions"), d.styles.toastActionsStyleRef);
                for (size_t a = 0; a < desc.actions.size(); ++a)
                {
                    // An action does its thing, and the toast goes.
                    auto onClick = desc.actions[a].onClick;
                    app.Button(app.idManager.AllocateDynamicID("action"), desc.actions[a].label,
                           [&app, state = &context, handle, onClick] { if (onClick) onClick(); DismissToast(app, *state, handle); },
                           a == 0 ? d.styles.toastActionStyleRef : d.styles.toastActionSecondaryStyleRef);
                }
                app.EndHorizontal();
            }
            app.EndVertical();

            app.Button(app.idManager.AllocateDynamicID("dismiss"), app.theme.tabCloseIcon, [&app, state = &context, handle] { DismissToast(app, *state, handle); },
                   d.styles.toastDismissStyleRef);
            app.SetTooltip("Dismiss");

            if (inToast)
                (void)app.idManager.PopParent();
            VERIFY(app.elementStorage.EndChildren());
        }

        if (pushed)
            (void)app.idManager.PopParent();
        VERIFY(app.elementStorage.EndChildren());
        // Over everything else in the window, once it's all built.
        d.toastsBuilt = app.elementStorage.IsValidRef(stackRef);
    }

    void Banner(GUIApplication& app, Context& context, ID id, Severity severity, const GUIContent& message, std::span<const BannerAction> actions,
                                LayoutOverride&& constraints)
    {
        Context& d = Prepare(app, context);
        const int s = std::clamp(int(severity), 0, 3);
        app.BeginHorizontal(id, d.styles.bannerStyleRefs[s], std::move(constraints));
        [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);
        const IconID icon = message.icon != IconID::Invalid ? message.icon : SeverityIcon(app.theme, severity);
        const ID messageID = app.idManager.AllocateDynamicID("message");
        const StyleRef messageStyle = d.styles.bannerMessageStyleRefs[s];
        app.RegisterElement(tachyon::Element{ .id = messageID,
                                          .textID = app.textSystem->RegisterText(messageID, icon, message.text, messageStyle, ElementState::None),
                                          .styleRef = messageStyle, .flags = ElementFlags::NoInput },
                        LayoutOverride{}.FlexGrow(1));
        for (const BannerAction& action : actions)
        {
            const StyleRef style = action.kind == BannerActionKind::Primary ? d.styles.bannerPrimaryStyleRef
                                 : action.kind == BannerActionKind::Link    ? d.styles.bannerLinkStyleRef
                                                                            : d.styles.bannerSecondaryStyleRef;
            app.Button(app.idManager.AllocateDynamicID("action"), action.label, action.onClick, style);
        }
        if (pushed)
            (void)app.idManager.PopParent();
        app.EndHorizontal();
    }

}
