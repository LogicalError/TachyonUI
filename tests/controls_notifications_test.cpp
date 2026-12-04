// Toasts and banners (controls_notifications.cpp): where toasts go, how long they stay, the
// "+N earlier" pill, their actions, sliding in and out; a banner's look and actions.

#include <gtest/gtest.h>
#include <gui_dialogs/gui_dialogs.h>

#include "headless_gui_app.h"

#include <gui_core/elements/gui_element_storage.h>

#include <string>
#include <vector>

namespace tachyon
{
    using GUITest::HeadlessGUIApp;

    namespace
    {
        class NotificationsTest : public ::testing::Test
        {
        protected:
            HeadlessGUIApp app;
            dialogs::Context dialogContext;
            const int2 windowSize{ 1200, 800 };
            std::function<void()> content;   // built before the toasts

            void SetUp() override { ASSERT_TRUE(app.Initialize()); }
            void TearDown() override { dialogs::Cleanup(app, dialogContext); app.Cleanup(); }

            void Frame()
            {
                app.Frame([&] {
                    app.BeginRootWindow(windowSize, ElementFlags::None, app.theme.mainWindowStyleRef);
                    if (content)
                        content();
                    tachyon::dialogs::Toasts(app, dialogContext);
                    app.EndRootWindow();
                    dialogs::EndGUI(app, dialogContext);
                });
            }
            // Time passes, a frame at a time.
            void Wait(uint32_t ms, uint32_t step = 50)
            {
                for (uint32_t t = 0; t < ms; t += step)
                {
                    app.AdvanceTime(step);
                    Frame();
                }
            }

            std::vector<ID> FindAllByStyle(StyleRef style) const
            {
                std::vector<ID> found;
                const auto& storage = app.elementStorage;
                for (auto it = storage.TopDownDepthScanBegin(); it != storage.TopDownDepthScanEnd(); ++it)
                    for (const Element& e : it->GetChildren(storage))
                        if (e.styleRef == style)
                            found.push_back(e.id);
                return found;
            }
            // The toasts on screen, top to bottom.
            std::vector<IntRect> Toasts()
            {
                std::vector<IntRect> rects;
                for (const ID id : FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastStyleRef))
                    rects.push_back(app.GetElementRect(id));
                return rects;
            }
            bool Shown(std::string_view title) const { return app.FindByText(title) != ID::Invalid(); }

            dialogs::ToastID Show(std::string title, dialogs::Severity severity = dialogs::Severity::Info)
            {
                return dialogs::ShowToast(app, dialogContext, dialogs::ToastDesc{ .severity = severity, .title = std::move(title) });
            }
        };

        TEST_F(NotificationsTest, AToastSitsInTheWindowsCorner)
        {
            Show("Build succeeded");
            Wait(300);
            const std::vector<IntRect> toasts = Toasts();
            ASSERT_EQ(toasts.size(), 1u);
            EXPECT_EQ(toasts[0].w, app.styleManager.Px(380));
            EXPECT_EQ(toasts[0].x + toasts[0].w, windowSize.x - app.styleManager.Px(16));
            EXPECT_EQ(toasts[0].y + toasts[0].h, windowSize.y - app.styleManager.Px(16));
            EXPECT_TRUE(Shown("now"));
        }

        // With a status bar along the window's bottom, the toasts sit above it, not over it;
        // built before or after the toasts.
        TEST_F(NotificationsTest, AToastSitsAboveTheStatusBar)
        {
            const ID bar = app.idManager.CreateStaticID();
            content = [&] {
                app.BeginVertical(app.idManager.AllocateDynamicID("above"), app.theme.emptyVertStyleRef, LayoutOverride{}.FlexGrow(1));
                app.EndVertical();
                app.BeginStatusBar(bar);
                app.StatusText("Ready");
                app.EndStatusBar();
            };
            Show("Build succeeded");
            Wait(300);
            const IntRect status = app.GetElementRect(bar);
            ASSERT_GT(status.h, 0);
            ASSERT_EQ(status.y + status.h, windowSize.y) << "test setup: the bar along the bottom";
            std::vector<IntRect> toasts = Toasts();
            ASSERT_EQ(toasts.size(), 1u);
            EXPECT_EQ(toasts[0].y + toasts[0].h, status.y - app.styleManager.Px(16));
            EXPECT_EQ(toasts[0].x + toasts[0].w, windowSize.x - app.styleManager.Px(16));

            // A window without one: the corner again.
            content = {};
            Wait(100);
            toasts = Toasts();
            ASSERT_EQ(toasts.size(), 1u);
            EXPECT_EQ(toasts[0].y + toasts[0].h, windowSize.y - app.styleManager.Px(16));
        }

        // Its own icon in place of its severity's; the circle keeps the severity's color.
        TEST_F(NotificationsTest, AToastCanHaveItsOwnIcon)
        {
            dialogs::ShowToast(app, dialogContext, dialogs::ToastDesc{ .severity = dialogs::Severity::Info, .title = "Uploading build", .icon = app.theme.addIcon });
            Show("Plain");
            Wait(300);
            const std::vector<ID> circles = FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastCircleStyleRefs[int(dialogs::Severity::Info)]);
            ASSERT_EQ(circles.size(), 2u);
            const auto iconOf = [&](ID id) { return app.elementStorage.GetElementUnsafe(app.elementStorage.FindElementRefByID(id)).iconID; };
            EXPECT_EQ(iconOf(circles[0]), app.theme.addIcon);
            EXPECT_EQ(iconOf(circles[1]), app.theme.infoIcon);
        }

        TEST_F(NotificationsTest, TheNewestIsNearestTheCorner)
        {
            Show("First");
            Show("Second");
            Wait(300);
            const IntRect first = app.GetElementRect(app.FindByText("First"));
            const IntRect second = app.GetElementRect(app.FindByText("Second"));
            EXPECT_LT(first.y, second.y);
            const std::vector<IntRect> toasts = Toasts();
            ASSERT_EQ(toasts.size(), 2u);
            EXPECT_EQ(toasts[1].y - (toasts[0].y + toasts[0].h), app.styleManager.Px(8)) << "8 px apart";
        }

        TEST_F(NotificationsTest, AToastIsOverWhatTheWindowBuildsBeforeIt)
        {
            // A button filling the window under it: the click goes to the toast.
            int under = 0;
            content = [&] { app.Button("Under", [&] { ++under; }, LayoutOverride{}.FlexGrow(1)); };
            Show("On top", dialogs::Severity::Error);
            Wait(300);
            const std::vector<ID> dismiss = FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastDismissStyleRef);
            ASSERT_EQ(dismiss.size(), 1u);
            app.ClickAt(app.CenterOf(dismiss[0]));
            Wait(300);
            EXPECT_FALSE(Shown("On top"));
            EXPECT_EQ(under, 0);

            // Built before the window's content, the toasts are still over it.
            Show("Before", dialogs::Severity::Error);
            auto frameToastsFirst = [&] {
                app.Frame([&] {
                    app.BeginRootWindow(windowSize, ElementFlags::None, app.theme.mainWindowStyleRef);
                    tachyon::dialogs::Toasts(app, dialogContext);
                    content();
                    app.EndRootWindow();
                    dialogs::EndGUI(app, dialogContext);
                });
            };
            for (int i = 0; i < 6; ++i) { app.AdvanceTime(50); frameToastsFirst(); }
            const std::vector<ID> again = FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastDismissStyleRef);
            ASSERT_EQ(again.size(), 1u);
            app.ClickAt(app.CenterOf(again[0]));
            for (int i = 0; i < 6; ++i) { app.AdvanceTime(50); frameToastsFirst(); }
            EXPECT_FALSE(Shown("Before"));
            EXPECT_EQ(under, 0);
        }

        TEST_F(NotificationsTest, OnlyErrorsStay)
        {
            Show("Info", dialogs::Severity::Info);
            Show("Done", dialogs::Severity::Success);
            Show("Careful", dialogs::Severity::Warning);
            Show("Failed", dialogs::Severity::Error);
            Wait(5800);
            EXPECT_TRUE(Shown("Info")) << "still there before 6 s";
            Wait(600);
            EXPECT_FALSE(Shown("Info"));
            EXPECT_FALSE(Shown("Done"));
            EXPECT_FALSE(Shown("Careful"));
            EXPECT_TRUE(Shown("Failed")) << "an error stays until dismissed";
            Wait(60000, 1000);
            EXPECT_TRUE(Shown("Failed"));
            EXPECT_TRUE(Shown("1 min"));
        }

        // A toast about something earlier says when it happened, and still stays its 6 s.
        TEST_F(NotificationsTest, AnEarlierToastSaysWhenItHappened)
        {
            dialogs::ShowToast(app, dialogContext, dialogs::ToastDesc{ .title = "Built", .age = 4.0f * 60.0f + 10.0f });
            dialogs::ShowToast(app, dialogContext, dialogs::ToastDesc{ .title = "Old", .age = 2.0f * 3600.0f });
            Wait(300);
            EXPECT_TRUE(Shown("4 min"));
            EXPECT_TRUE(Shown("2 h"));
            Wait(5000);
            EXPECT_TRUE(Shown("Built"));
            Wait(1200);
            EXPECT_FALSE(Shown("Built"));
        }

        TEST_F(NotificationsTest, ThePointerOverTheToastsKeepsThem)
        {
            Show("Info");
            Wait(300);
            app.InjectMouseMove(app.CenterOf(app.FindByText("Info")));
            Wait(8000, 200);
            EXPECT_TRUE(Shown("Info")) << "not while it's pointed at";
            app.InjectMouseMove({ 10, 10 });
            Wait(5000, 200);
            EXPECT_TRUE(Shown("Info")) << "the time it was pointed at didn't count";
            Wait(1500, 100);
            EXPECT_FALSE(Shown("Info"));
        }

        TEST_F(NotificationsTest, AProgressBarKeepsItUntilDone)
        {
            const dialogs::ToastID upload = dialogs::ShowToast(app, dialogContext, dialogs::ToastDesc{ .title = "Uploading", .body = "build.zip", .progress = 0.48f });
            Wait(7000, 200);
            ASSERT_TRUE(Shown("Uploading"));
            dialogs::ToastDesc* desc = dialogs::FindToast(app, dialogContext, upload);
            ASSERT_NE(desc, nullptr);
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastProgressStyleRef).size(), 1u);
            desc->progress = 1.0f;
            Wait(7000, 200);
            EXPECT_FALSE(Shown("Uploading"));
            EXPECT_EQ(dialogs::FindToast(app, dialogContext, upload), nullptr) << "gone";
        }

        TEST_F(NotificationsTest, ItsCloseButtonAndDismissToastTakeItAway)
        {
            Show("Failed", dialogs::Severity::Error);
            const dialogs::ToastID other = Show("Also failed", dialogs::Severity::Error);
            Wait(300);
            const std::vector<ID> dismiss = FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastDismissStyleRef);
            ASSERT_EQ(dismiss.size(), 2u);
            app.ClickAt(app.CenterOf(dismiss[0]));
            Wait(300);
            EXPECT_FALSE(Shown("Failed"));
            EXPECT_TRUE(Shown("Also failed"));
            dialogs::DismissToast(app, dialogContext, other);
            EXPECT_EQ(dialogs::FindToast(app, dialogContext, other), nullptr) << "going: no longer to change";
            Wait(300);
            EXPECT_TRUE(Toasts().empty());
        }

        TEST_F(NotificationsTest, AnActionRunsAndTheToastGoes)
        {
            int opened = 0, ran = 0;
            dialogs::ShowToast(app, dialogContext, dialogs::ToastDesc{ .severity = dialogs::Severity::Success, .title = "Build succeeded", .body = "Windows x64",
                                     .actions = { { "Open folder", [&] { ++opened; } }, { "Run", [&] { ++ran; } } } });
            Wait(300);
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastActionStyleRef).size(), 1u) << "the first in the link color";
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastActionSecondaryStyleRef).size(), 1u);
            app.ClickAt(app.CenterOf(app.FindByText("Run")));
            Wait(300);
            EXPECT_EQ(ran, 1);
            EXPECT_EQ(opened, 0);
            EXPECT_FALSE(Shown("Build succeeded"));
        }

        TEST_F(NotificationsTest, MoreThanFourFoldIntoAPill)
        {
            for (int i = 0; i < 6; ++i)
                Show("Toast " + std::to_string(i), dialogs::Severity::Error);
            Wait(300);
            EXPECT_EQ(Toasts().size(), 4u);
            EXPECT_FALSE(Shown("Toast 0"));
            EXPECT_FALSE(Shown("Toast 1"));
            EXPECT_TRUE(Shown("Toast 5"));
            const ID pill = app.FindByText("+2 earlier");
            ASSERT_NE(pill, ID::Invalid());
            EXPECT_LT(app.GetElementRect(pill).y, Toasts().front().y) << "above the toasts";

            app.ClickAt(app.CenterOf(pill));
            Wait(100);
            EXPECT_EQ(Toasts().size(), 6u) << "the pill shows them all";
            EXPECT_EQ(app.FindByText("+2 earlier"), ID::Invalid());

            // Down to four, it folds again when more come.
            for (const ID id : FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastDismissStyleRef))
                if (id != ID::Invalid()) { app.ClickAt(app.CenterOf(id)); Wait(300); break; }
            for (const ID id : FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastDismissStyleRef))
                if (id != ID::Invalid()) { app.ClickAt(app.CenterOf(id)); Wait(300); break; }
            ASSERT_EQ(Toasts().size(), 4u);
            Show("Toast 6", dialogs::Severity::Error);
            Wait(300);
            EXPECT_EQ(Toasts().size(), 4u);
            EXPECT_NE(app.FindByText("+1 earlier"), ID::Invalid());
        }

        TEST_F(NotificationsTest, ItSlidesInFromTheRightAndOut)
        {
            const dialogs::ToastID toast = Show("Sliding", dialogs::Severity::Error);
            app.AdvanceTime(20);
            Frame();
            const int32_t settledX = windowSize.x - app.styleManager.Px(16) - app.styleManager.Px(380);
            const int32_t early = Toasts().at(0).x;
            EXPECT_GT(early, settledX) << "still coming in from the right";
            Wait(300);
            EXPECT_EQ(Toasts().at(0).x, settledX);

            dialogs::DismissToast(app, dialogContext, toast);
            app.AdvanceTime(40);
            Frame();
            ASSERT_EQ(Toasts().size(), 1u) << "going, not gone";
            EXPECT_GT(Toasts().at(0).x, settledX);
            Wait(200);
            EXPECT_TRUE(Toasts().empty());
        }

        TEST_F(NotificationsTest, WithReducedMotionItDoesntSlide)
        {
            app.SetReducedMotion(true);
            const dialogs::ToastID toast = Show("Still", dialogs::Severity::Error);
            app.AdvanceTime(20);
            Frame();
            EXPECT_EQ(Toasts().at(0).x, windowSize.x - app.styleManager.Px(16) - app.styleManager.Px(380));
            dialogs::DismissToast(app, dialogContext, toast);
            Frame();
            EXPECT_TRUE(Toasts().empty());
        }

        TEST_F(NotificationsTest, AMonospaceBodyForCode)
        {
            dialogs::ShowToast(app, dialogContext, dialogs::ToastDesc{ .severity = dialogs::Severity::Error, .title = "Shader compile failed",
                                     .body = "Terrain.shader:118", .monospaceBody = true });
            dialogs::ShowToast(app, dialogContext, dialogs::ToastDesc{ .severity = dialogs::Severity::Warning, .title = "3 textures exceed 4K", .body = "Downscaled on import." });
            Wait(300);
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastBodyMonoStyleRef).size(), 1u);
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastBodyStyleRef).size(), 1u);
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastCircleStyleRefs[int(dialogs::Severity::Error)]).size(), 1u);
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastCircleStyleRefs[int(dialogs::Severity::Warning)]).size(), 1u);
        }

        // A long body wraps onto as many lines as it takes, inside the toast; a long title
        // stays on one line, all of it in its tooltip.
        TEST_F(NotificationsTest, ALongBodyWrapsAndALongTitleIsCutShort)
        {
            const std::string longBody  = "Terrain.shader:118 - undeclared identifier uv2 in the vertex stage of the terrain pass";
            const std::string longTitle = "Shader compile failed in every one of the twelve terrain material variants";
            dialogs::ShowToast(app, dialogContext, dialogs::ToastDesc{ .severity = dialogs::Severity::Error, .title = longTitle, .body = longBody, .monospaceBody = true });
            dialogs::ShowToast(app, dialogContext, dialogs::ToastDesc{ .severity = dialogs::Severity::Error, .title = "Short", .body = "One line." });
            Wait(300);
            const std::vector<IntRect> toasts = Toasts();
            ASSERT_EQ(toasts.size(), 2u);
            const IntRect body = app.GetElementRect(FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastBodyMonoStyleRef).at(0));
            const IntRect shortBody = app.GetElementRect(FindAllByStyle(dialogs::GetStyles(app, dialogContext).toastBodyStyleRef).at(0));
            EXPECT_LE(body.x + body.w, toasts[0].x + toasts[0].w - app.styleManager.Px(12)) << "inside the toast";
            EXPECT_GE(body.h, 2 * shortBody.h) << "on more than one line";
            EXPECT_GT(toasts[0].h, toasts[1].h) << "the toast grows with it";
            EXPECT_EQ(toasts[1].y - (toasts[0].y + toasts[0].h), app.styleManager.Px(8)) << "the next one below it";

            const ID title = app.FindByText(longTitle);
            EXPECT_EQ(app.GetElementRect(title).h, app.GetElementRect(app.FindByText("Short")).h) << "one line";
            app.InjectMouseMove(app.CenterOf(title));
            Wait(1500, 100);
            EXPECT_EQ(app.CountByText(longTitle), 2) << "its tooltip has all of it";
        }

        // ---- Banners ----

        TEST_F(NotificationsTest, ABannerRunsAcrossWithItsActionsOnTheRight)
        {
            int saved = 0, discarded = 0, editable = 0;
            const ID warning = app.idManager.CreateStaticID();
            const ID info    = app.idManager.CreateStaticID();
            const dialogs::BannerAction actions[] = {
                { "Discard", [&] { ++discarded; } },
                { "Save", [&] { ++saved; }, dialogs::BannerActionKind::Primary },
            };
            const dialogs::BannerAction link[] = { { "Make editable", [&] { ++editable; }, dialogs::BannerActionKind::Link } };
            content = [&] {
                app.BeginVertical(LayoutOverride{}.Width(480));
                dialogs::Banner(app, dialogContext, warning, dialogs::Severity::Warning, "Scene has unsaved changes", actions);
                dialogs::Banner(app, dialogContext, info, dialogs::Severity::Info, "Read-only", link);
                app.EndVertical();
            };
            Frame();
            Frame();

            const IntRect banner = app.GetElementRect(warning);
            EXPECT_EQ(banner.w, 480) << "full width";
            const IntRect save = app.GetElementRect(app.FindByText("Save"));
            EXPECT_EQ(save.x + save.w, banner.x + banner.w - app.styleManager.Px(12)) << "right-aligned, inside the padding";
            EXPECT_LT(app.GetElementRect(app.FindByText("Discard")).x, save.x);
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).bannerStyleRefs[int(dialogs::Severity::Warning)]).size(), 1u);
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).bannerMessageStyleRefs[int(dialogs::Severity::Info)]).size(), 1u);
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).bannerPrimaryStyleRef).size(), 1u);
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).bannerSecondaryStyleRef).size(), 1u);
            EXPECT_EQ(FindAllByStyle(dialogs::GetStyles(app, dialogContext).bannerLinkStyleRef).size(), 1u);

            app.ClickAt(app.CenterOf(app.FindByText("Save")));
            Frame();
            app.ClickAt(app.CenterOf(app.FindByText("Make editable")));
            Frame();
            EXPECT_EQ(saved, 1);
            EXPECT_EQ(editable, 1);
            EXPECT_EQ(discarded, 0);
        }
    }
}
