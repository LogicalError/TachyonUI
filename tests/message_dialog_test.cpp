// MessageDialog: a modal question with verb buttons. The default button has the keyboard;
// a click, Esc (the cancel button) or Alt + a button's first letter chooses, reported once
// on the next call.

#include <gtest/gtest.h>
#include <gui_dialogs/gui_dialogs.h>

#include "headless_gui_app.h"

namespace
{
    using namespace tachyon;
    using GUITest::HeadlessGUIApp;

    class MessageDialogTest : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            ASSERT_TRUE(app.Initialize());
            dialogID = app.idManager.CreateStaticID();
            aboveID  = app.idManager.CreateStaticID();
            belowID  = app.idManager.CreateStaticID();
        }

        // One frame asking (or not); returns what MessageDialog returned.
        int Emit(bool asking = true)
        {
            static constexpr dialogs::MessageButton kButtons[] = {
                { .label = "Cancel" },
                { .label = "Quit", .kind = dialogs::MessageButtonKind::Danger },
            };
            int choice = -1;
            app.Frame([&] {
                app.BeginRootWindow({ 1200, 800 });
                app.Button(aboveID, "Above", [] {});
                if (asking)
                choice = dialogs::MessageDialog(app, dialogContext, dialogID, dialogs::MessageDialogDesc{
                    .icon = dialogs::MessageIcon::Quit, .title = "Quit Test?", .message = "Running tasks will be stopped.",
                    .buttons = kButtons, .defaultButton = 0, .cancelButton = 0 });
                app.Button(belowID, "Below", [] {});
                app.EndRootWindow();
                dialogs::EndGUI(app, dialogContext);
            });
            return choice;
        }

        ID FindByStyle(StyleRef style)
        {
            const auto& storage = app.elementStorage;
            for (auto it = storage.TopDownDepthScanBegin(); it != storage.TopDownDepthScanEnd(); ++it)
                for (const Element& e : it->GetChildren(storage))
                    if (e.styleRef.layoutStyleIndex == style.layoutStyleIndex
                        && e.styleRef.visualBoxStyleIndex == style.visualBoxStyleIndex)
                        return e.id;
            return ID::Invalid();
        }

        HeadlessGUIApp app;
        dialogs::Context dialogContext;
        ID             dialogID = ID::Invalid();
        ID             aboveID  = ID::Invalid();
        ID             belowID  = ID::Invalid();
    };

    TEST_F(MessageDialogTest, TheDefaultButtonHasTheKeyboard)
    {
        Emit();
        Emit();
        const ID cancel = FindByStyle(app.theme.dialogButtonStyleRef);
        ASSERT_NE(cancel, ID::Invalid());
        EXPECT_EQ(app.guiStateManager.Interaction().GetFocusedID(), cancel);
    }

    TEST_F(MessageDialogTest, AClickedButtonIsReportedOnce)
    {
        Emit();
        const ID quit = FindByStyle(app.theme.dialogDangerButtonStyleRef);
        ASSERT_NE(quit, ID::Invalid());
        app.ClickAt(app.CenterOf(quit));
        int choice = Emit();
        if (choice < 0) choice = Emit();
        EXPECT_EQ(choice, 1);
        EXPECT_EQ(Emit(), -1) << "reported once";
    }

    // The close button, top right, chooses the cancel button too: it's on top of the dialog's
    // body, so the pointer reaches it.
    TEST_F(MessageDialogTest, TheCloseButtonChoosesTheCancelButton)
    {
        Emit();
        Emit();
        const ID close = FindByStyle(dialogs::GetStyles(app, dialogContext).messageBoxCloseStyleRef);
        ASSERT_NE(close, ID::Invalid());
        app.mouseWindow = dialogID;   // the dialog is a window of its own
        app.InjectMouseMove(app.CenterOf(close));
        Emit();
        EXPECT_EQ(app.guiStateManager.Interaction().GetHoveredID(), close) << "nothing over it";
        app.ClickAt(app.CenterOf(close));
        int choice = Emit();
        if (choice < 0) choice = Emit();
        app.mouseWindow = ID::Invalid();
        EXPECT_EQ(choice, 0);
    }

    TEST_F(MessageDialogTest, EscChoosesTheCancelButton)
    {
        Emit();
        Emit();
        app.InjectKey(KeyCode::Escape);
        int choice = Emit();
        if (choice < 0) choice = Emit();
        EXPECT_EQ(choice, 0);
    }

    TEST_F(MessageDialogTest, AltAndAButtonsFirstLetterChoosesIt)
    {
        Emit();
        Emit();
        app.InjectKey(KeyCode::KeyQ, KeyAction::KeyDown, KeyModifier::Alt);
        int choice = Emit();
        if (choice < 0) choice = Emit();
        EXPECT_EQ(choice, 1);
    }

    // Tab goes through every control in the dialog, and the focus stays where Tab put it;
    // Esc cancels wherever the focus is in the dialog.
    TEST_F(MessageDialogTest, TabReachesTheDialogsOtherControls)
    {
        static constexpr dialogs::MessageButton kButtons[] = { { .label = "Cancel" }, { .label = "Quit" } };
        bool dontAsk = false;
        int choice = -1;
        auto emit = [&] {
            app.Frame([&] {
                app.BeginRootWindow({ 1200, 800 });
                choice = dialogs::MessageDialog(app, dialogContext, dialogID, dialogs::MessageDialogDesc{
                    .title = "Quit Test?", .message = "Running tasks will be stopped.",
                    .buttons = kButtons, .defaultButton = 0, .cancelButton = 0, .dontAskAgain = &dontAsk, .details = "Task 3 of 5" });
                app.EndRootWindow();
                dialogs::EndGUI(app, dialogContext);
            });
        };
        app.activeWindow = dialogID;   // the modal dialog has the keyboard
        emit();
        emit();
        const ID cancel = FindByStyle(app.theme.dialogButtonStyleRef);
        ASSERT_EQ(app.guiStateManager.Interaction().GetFocusedID(), cancel);

        // Round the dialog: every control reached once, none of them pulled back.
        std::vector<ID> reached;
        for (int i = 0; i < 8; ++i)
        {
            app.InjectKey(KeyCode::Tab);
            emit();
            emit();
            const ID now = app.guiStateManager.Interaction().GetFocusedID();
            if (std::find(reached.begin(), reached.end(), now) == reached.end())
                reached.push_back(now);
        }
        EXPECT_GE(reached.size(), 5u) << "close, don't ask again, details and both buttons";

        // Focus on the checkbox: Esc still cancels.
        const ID dontAskID = app.FindByText("Don't ask again");
        ASSERT_NE(dontAskID, ID::Invalid());
        for (int i = 0; i < 8 && (app.guiStateManager.GetCurrentState(dontAskID) & ElementState::Focused) == ElementState::None; ++i)
        {
            app.InjectKey(KeyCode::Tab);
            emit();
            emit();
        }
        app.InjectKey(KeyCode::Escape);
        emit();
        if (choice < 0) emit();
        EXPECT_EQ(choice, 0);
        EXPECT_FALSE(dontAsk) << "Esc didn't reach the checkbox";
    }

    // With a text field, the keyboard starts in it: what's typed goes into the string, and
    // Enter chooses the default button.
    TEST_F(MessageDialogTest, ItsTextFieldTakesTypingAndEnterChooses)
    {
        static constexpr dialogs::MessageButton kButtons[] = { { .label = "Cancel" }, { .label = "Save", .kind = dialogs::MessageButtonKind::Primary } };
        std::string name = "My";
        int choice = -1;
        auto emit = [&] {
            app.Frame([&] {
                app.BeginRootWindow({ 1200, 800 });
                choice = dialogs::MessageDialog(app, dialogContext, dialogID, dialogs::MessageDialogDesc{
                    .title = "Save this layout as?", .message = "Saved layouts can be picked for any document.",
                    .buttons = kButtons, .defaultButton = 1, .cancelButton = 0, .input = &name });
                app.EndRootWindow();
                dialogs::EndGUI(app, dialogContext);
            });
        };
        app.activeWindow = dialogID;
        emit();
        emit();
        const ID save = FindByStyle(app.theme.dialogPrimaryButtonStyleRef);
        ASSERT_NE(save, ID::Invalid());
        EXPECT_NE(app.guiStateManager.Interaction().GetFocusedID(), save) << "the field has it, not the default button";

        app.InjectKey(KeyCode::End);
        emit();
        app.InjectText(" layout");
        emit();
        emit();
        EXPECT_EQ(name, "My layout");
        EXPECT_EQ(choice, -1);

        app.InjectKey(KeyCode::Return);
        emit();
        if (choice < 0) emit();
        EXPECT_EQ(choice, 1) << "Save";
        EXPECT_EQ(name, "My layout");
    }

    // The dialog is its own window over the one it's asked from: it takes no room in that
    // window's layout, and dims it (the window's scrim draw) only while asking.
    TEST_F(MessageDialogTest, TheDialogTakesNoRoomAndDimsItsWindow)
    {
        Emit(false);
        const IntRect alone = app.GetElementRect(belowID);
        const ElementRef root = app.elementStorage.FindElementRefByID(app.RootWindowID());
        EXPECT_EQ(app.elementStorage.GetCustomDraw(root), nullptr);

        Emit();
        app.AdvanceTime(60);
        Emit();
        EXPECT_EQ(app.GetElementRect(belowID).position, alone.position) << "the window's content stays put";
        EXPECT_NE(app.elementStorage.GetCustomDraw(app.elementStorage.FindElementRefByID(app.RootWindowID())), nullptr)
            << "the scrim";
    }

    // A message of two lines and a list of items: all of it inside the dialog, which grows to
    // hold them.
    TEST_F(MessageDialogTest, ItsMessageAndItemsFitInIt)
    {
        static constexpr dialogs::MessageButton kButtons[] = { { .label = "Discard", .alignLeft = true }, { .label = "Cancel" }, { .label = "Save All" } };
        const std::string names[] = { "Desert.level", "Forest.level" };
        const dialogs::MessageDialogItem items[] = { { .name = names[0] }, { .name = names[1] } };
        auto emit = [&] {
            app.Frame([&] {
                app.BeginRootWindow({ 1200, 800 });
                (void)dialogs::MessageDialog(app, dialogContext, dialogID, dialogs::MessageDialogDesc{
                    .icon = dialogs::MessageIcon::Quit, .title = "Quit Test?",
                    .message = "These documents have unsaved changes. Quitting without saving discards them.",
                    .buttons = kButtons, .defaultButton = 2, .cancelButton = 1, .items = items });
                app.EndRootWindow();
                dialogs::EndGUI(app, dialogContext);
            });
        };
        for (int i = 0; i < 4; ++i) emit();

        const IntRect dialog = app.GetElementRect(dialogID);
        ASSERT_GT(dialog.h, 0);
        for (const char* text : { "These documents have unsaved changes. Quitting without saving discards them.", "Desert.level", "Forest.level", "Save All" })
        {
            const ID id = app.FindByText(text);
            ASSERT_NE(id, ID::Invalid()) << text;
            const IntRect r = app.GetElementRect(id);
            EXPECT_GT(r.w, 0) << text;
            EXPECT_GT(r.h, 0) << text;
            EXPECT_GE(r.y, dialog.y) << text;
            EXPECT_LE(r.y + r.h, dialog.y + dialog.h) << text << " is cut off";
        }
    }

    // The scrim fades in over 120 ms while asking, and out again after the dialog closes.
    TEST_F(MessageDialogTest, TheScrimFadesInAndOut)
    {
        auto scrimDrawn = [&] { return app.elementStorage.GetCustomDraw(app.elementStorage.FindElementRefByID(app.RootWindowID())) != nullptr; };
        Emit();
        app.AdvanceTime(60);
        Emit();
        EXPECT_TRUE(scrimDrawn()) << "fading in";

        app.AdvanceTime(30);
        Emit(false);
        EXPECT_TRUE(scrimDrawn()) << "still fading out after the dialog closed";
        for (int i = 0; i < 4; ++i)
        {
            app.AdvanceTime(40);
            Emit(false);
        }
        EXPECT_FALSE(scrimDrawn()) << "gone 120 ms later";
    }
}
