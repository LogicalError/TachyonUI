#include <gui_dialogs/gui_dialogs_internal.h>

#include <algorithm>
#include <cctype>
#include <utility>

// MessageDialog: a modal question with verb buttons (see MessageDialogDesc).

namespace tachyon
{
    namespace
    {
        struct MessageDialogState
        {
            int  choice      = -1;      // set by a button (or Esc / the close button), returned next frame
            bool detailsOpen = false;
            std::vector<ID> controls;   // last frame's: focus on one of them stays where it is
        };

        // The letter of a key, for Alt mnemonics; 0 for other keys.
        char KeyLetter(KeyCode key)
        {
            const int k = int(key) - int(KeyCode::KeyA);
            return (k >= 0 && k <= int(KeyCode::KeyZ) - int(KeyCode::KeyA)) ? char('a' + k) : 0;
        }
    }

    int MessageDialog(GUIApplication& app, ID id, const MessageDialogDesc& desc, StyleRef style)
    {
        DialogsExtension& d = Dialogs(app);
        auto& store = app.guiStateManager.GetElementDataStore();
        auto& state = store.GetOrCreate<MessageDialogState>(id);
        if (state.choice >= 0)
        {
            const int choice = state.choice;
            state.choice = -1;
            return choice;
        }

        const int count = int(desc.buttons.size());
        if (count == 0)
            return -1;
        const int defaultButton = std::clamp(desc.defaultButton, 0, count - 1);
        const int cancelButton  = desc.cancelButton >= 0 && desc.cancelButton < count ? desc.cancelButton : defaultButton;
        auto choose = [&app, id](int index) { app.guiStateManager.GetElementDataStore().GetOrCreate<MessageDialogState>(id).choice = index; };

        // A modal dialog dims the window it's asked from (DrawScrims), and sits centered over
        // it (out of its layout), by its size last frame.
        const ID ownerID = app.windowRegistry.GetCurrentWindowID();
        d.scrims[ownerID].wanted = true;
        const IntRect ownerRect = app.windowManager->GetWindowRect(ownerID);
        IntRect self = app.windowManager->GetWindowRect(id);
        if (self.w <= 0 || self.h <= 0) self.size = { app.styleManager.Px(456), app.styleManager.Px(160) };
        const int2 at = ownerRect.position + int2{ (ownerRect.w - self.w) / 2, (ownerRect.h - self.h) / 2 };

        if (!app.BeginWindow(id, desc.title, style, LayoutOverride{}.Position(at),
                         ElementFlags::WindowNoCaption | ElementFlags::WindowIsModal | ElementFlags::Shadows))
        {
            app.EndWindow();
            return cancelButton;   // closed from outside: as cancelled
        }

        [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);
        const ID buttonRange = app.idManager.AllocateRangedID(uint32_t(count), "message_box_button");
        auto buttonID = [&](int i) { return app.idManager.GetSubID(buttonRange, uint32_t(i)); };

        // The keyboard starts on the default button, which shows the focus ring, and stays in
        // the dialog: Tab goes through all its controls, and focus anywhere else (still on
        // what asked, say) moves back to that button.
        // With a text field, the keyboard starts in it instead.
        const ID inputID = app.idManager.AllocateDynamicID("message_box_input");
        const ID focused = app.guiStateManager.Interaction().GetFocusedID();
        bool inside = std::find(state.controls.begin(), state.controls.end(), focused) != state.controls.end();
        for (int i = 0; i < count; ++i) inside |= focused == buttonID(i);
        if (!inside)
        {
            app.guiStateManager.Interaction().SetFocusID(desc.input ? inputID : buttonID(defaultButton));
            app.guiStateManager.Interaction().SetFocusVisible(true);
        }
        std::vector<ID> controls;

        // Esc chooses the cancel button and Alt + a button's first letter that button, from
        // anywhere in the dialog while it's the one on top.
        const ID topModal = app.windowManager->GetTopModalWindow();
        if (app.inputManager && (topModal == id || topModal == ID::Invalid()))
        {
            const auto& events = app.inputManager->GetRecordedEvents();
            for (size_t e = 0; e < events.size(); ++e)
            {
                const auto& event = events[e];
                if (event.type != EventType::KeyDown)
                    continue;
                const KeyCode key = event.state.lastKey;
                const bool enter = key == KeyCode::Return || key == KeyCode::Return2 || key == KeyCode::KeyPadEnter;
                // Enter in the text field, which takes it to commit its text.
                if (enter && desc.input && focused == inputID)
                {
                    choose(defaultButton);
                    break;
                }
                if (event.consumed)
                    continue;
                int chosen = -1;
                if (event.state.lastKey == KeyCode::Escape)
                    chosen = cancelButton;
                else if ((event.state.modifiers & KeyModifier::Alt) != KeyModifier::None)
                    if (const char letter = KeyLetter(event.state.lastKey))
                        for (int m = 0; m < count && chosen < 0; ++m)
                            if (!desc.buttons[size_t(m)].label.empty() &&
                                char(std::tolower(static_cast<unsigned char>(desc.buttons[size_t(m)].label[0]))) == letter)
                                chosen = m;
                if (chosen >= 0)
                {
                    choose(chosen);
                    app.inputManager->ConsumeEvent(e);
                    break;
                }
            }
        }

        // Severity icon | title, message and extras.
        app.BeginHorizontal(app.idManager.AllocateDynamicID("message_box_body"), d.styles.messageBoxBodyStyleRef, LayoutOverride{}.NoShrink());
        {
            static constexpr struct { StyleRef DialogStyles::* style; IconID GUITheme::* icon; } kIcons[] = {
                { &DialogStyles::messageBoxWarningStyleRef,  &GUITheme::alertIcon    },   // Warning
                { &DialogStyles::messageBoxWarningStyleRef,  &GUITheme::powerIcon    },   // Quit
                { &DialogStyles::messageBoxQuestionStyleRef, &GUITheme::questionIcon },   // Question
                { &DialogStyles::messageBoxQuestionStyleRef, &GUITheme::infoIcon     },   // Info
                { &DialogStyles::messageBoxErrorStyleRef,    &GUITheme::errorIcon    },   // Error
            };
            const auto& kind = kIcons[std::min<size_t>(size_t(desc.icon), std::size(kIcons) - 1)];
            app.RegisterElement(Element{ .id = app.idManager.AllocateDynamicID("message_box_icon"), .iconID = app.theme.*kind.icon,
                                     .styleRef = d.styles.*kind.style, .flags = ElementFlags::NoInput }, LayoutOverride{});

            // Shrinks to the room beside the icon, so a long message wraps there.
            app.BeginVertical(app.idManager.AllocateDynamicID("message_box_text"), d.styles.messageBoxTextStyleRef, LayoutOverride{}.FlexGrow(1).FlexShrink(1));
            app.Text(app.idManager.AllocateDynamicID("message_box_title"), desc.title, d.styles.messageBoxTitleStyleRef);
            app.Text(app.idManager.AllocateDynamicID("message_box_message"), desc.message, d.styles.messageBoxMessageStyleRef);

            if (desc.input)
            {
                controls.push_back(inputID);
                app.Field(inputID, *desc.input, TextEditBehavior::ContinuousUpdate, LayoutOverride{}.NoShrink());
            }

            // Affected items, each to tick or untick.
            if (!desc.items.empty())
            {
                app.BeginVertical(app.idManager.AllocateDynamicID("message_box_items"), d.styles.messageBoxWellStyleRef, LayoutOverride{}.NoShrink());
                const ID itemRange = app.idManager.AllocateRangedID(uint32_t(desc.items.size()), "message_box_item");
                for (size_t i = 0; i < desc.items.size(); ++i)
                {
                    const MessageDialogItem& item = desc.items[i];
                    [[maybe_unused]] const bool itemScope = app.idManager.PushParent(app.idManager.GetSubID(itemRange, uint32_t(i)));
                    app.BeginHorizontal(app.idManager.AllocateDynamicID("row"), d.styles.messageBoxItemStyleRef, LayoutOverride{}.NoShrink());
                    if (item.checked)
                    {
                        const ID checkID = app.idManager.AllocateDynamicID("check");
                        controls.push_back(checkID);
                        app.Checkbox(checkID, *item.checked, {}, [checked = item.checked](bool on) { *checked = on; });
                    }
                    if (item.color.a > 0.0f)
                    {
                        const ElementRef dot = app.RegisterElement(Element{ .id = app.idManager.AllocateDynamicID("dot"), .styleRef = d.styles.messageBoxItemDotStyleRef,
                                                                        .flags = ElementFlags::NoInput }, LayoutOverride{});
                        const VisualColorStyleIndex dotStyle = app.AppColorStyle(app.idManager.GetSubID(itemRange, uint32_t(i)), item.color);
                        VERIFY(app.elementStorage.AddCustomDraw(dot, [color = dotStyle, radius = float(app.styleManager.Px(2))](CustomDrawContext& ctx)
                            { ctx.RenderQuad(ctx.ElementRect(), color, radius); }));
                    }
                    app.Text(app.idManager.AllocateDynamicID("name"), item.name, d.styles.messageBoxItemNameStyleRef, LayoutOverride{}.FlexGrow(1));
                    if (!item.meta.empty())
                        app.Text(app.idManager.AllocateDynamicID("meta"), item.meta, d.styles.messageBoxItemMetaStyleRef);
                    app.EndHorizontal();
                    if (itemScope) (void)app.idManager.PopParent();
                }
                app.EndVertical();
            }

            if (desc.dontAskAgain)
            {
                const ID dontAskID = app.idManager.AllocateDynamicID("message_box_dont_ask");
                controls.push_back(dontAskID);
                app.Checkbox(dontAskID, *desc.dontAskAgain, "Don't ask again",
                         [flag = desc.dontAskAgain](bool on) { *flag = on; }, LayoutOverride{}.NoGrow());
            }

            // Collapsible technical details.
            if (!desc.details.empty())
            {
                const ID toggleID = app.idManager.AllocateDynamicID("message_box_details_toggle");
                controls.push_back(toggleID);
                app.Button(toggleID,
                       { state.detailsOpen ? app.theme.dropdownArrowIcon : app.theme.chevronRightIcon, "Details" },
                       [&app, id] { auto& s = app.guiStateManager.GetElementDataStore().GetOrCreate<MessageDialogState>(id); s.detailsOpen = !s.detailsOpen; },
                       d.styles.messageBoxDetailsToggleStyleRef, LayoutOverride{}.NoGrow());
                if (state.detailsOpen)
                    app.Text(app.idManager.AllocateDynamicID("message_box_details"), desc.details, d.styles.messageBoxDetailsStyleRef);
            }
            app.EndVertical();
        }
        app.EndHorizontal();

        // Footer: left-aligned buttons, then the rest on the right. Each button's first letter is
        // its Alt mnemonic, underlined (the keys are handled above).
        d.mnemonicStyles.clear();
        d.mnemonicStyles.reserve(size_t(count));
        app.BeginHorizontal(app.idManager.AllocateDynamicID("message_box_footer"), app.theme.dialogFooterStyleRef, LayoutOverride{}.NoShrink());
        auto emitButton = [&](int i)
        {
            const MessageButton& button = desc.buttons[size_t(i)];
            const StyleRef style = button.kind == MessageButtonKind::Primary ? app.theme.dialogPrimaryButtonStyleRef
                                 : button.kind == MessageButtonKind::Danger  ? app.theme.dialogDangerButtonStyleRef
                                                                             : app.theme.dialogButtonStyleRef;
            const ID bid = buttonID(i);
            const ElementState bstate = app.guiStateManager.GetCurrentState(bid);
            const VisualTextStyle* text = app.styleManager.GetVisualTextStyle(style.visualTextStyleIndex, bstate);
            TextStyle& underlined = d.mnemonicStyles.emplace_back(text ? text->textStyle : TextStyle{});
            underlined.underLine.thickness = uint16_t(app.styleManager.Px(1));
            const std::string_view label = button.label;
            ContentRun runs[2] = {
                { .type = ContentRun::Text, .text = label.substr(0, label.empty() ? 0 : 1), .textStyleOverride = &underlined },
                { .type = ContentRun::Text, .text = label.empty() ? label : label.substr(1) },
            };
            app.RegisterControl(Element{ .id = bid,
                .eventHandler = tachyon::MakeButtonHandler(app.guiStateManager, [choose, i] { choose(i); }),
                .styleRef = style },
                [&app, runs](Element& e) mutable { return app.textSystem->RegisterRichText(e.id, std::span<ContentRun>(runs), e.styleRef, e.state); },
                LayoutOverride{});
        };
        for (int i = 0; i < count; ++i)
            if (desc.buttons[size_t(i)].alignLeft) emitButton(i);
        app.Text(app.idManager.AllocateDynamicID("message_box_spacer"), {}, app.theme.dialogStatusStyleRef, LayoutOverride{}.FlexGrow(1));
        for (int i = 0; i < count; ++i)
            if (!desc.buttons[size_t(i)].alignLeft) emitButton(i);
        app.EndHorizontal();

        // The close button, top right: as Cancel. Last, so it's over the body for the pointer.
        const ID closeID = app.idManager.AllocateDynamicID("message_box_close");
        controls.push_back(closeID);
        app.Button(closeID, app.theme.tabCloseIcon, [choose, cancelButton] { choose(cancelButton); },
               d.styles.messageBoxCloseStyleRef,
               LayoutOverride{}.Absolute(app.styleManager.Px(8), app.styleManager.Px(8), PositionConstraintAxis::kAuto, PositionConstraintAxis::kAuto));

        store.GetOrCreate<MessageDialogState>(id).controls = std::move(controls);
        if (pushed) (void)app.idManager.PopParent();
        app.EndWindow();
        return -1;
    }
}
