// A view's own state as text, for a panel to keep with its layout (docking::Panel::saveState): a node
// view's pan and zoom, the part of a curve plot in view, the settings page open. Each comes back as it was; text that can't be read changes nothing.

#include <gtest/gtest.h>

#include <gui_controls/gui_application.h>
#include <gui_curves/gui_curves.h>
#include <gui_views/gui_views.h>
#include <gui_nodes/gui_nodes.h>
#include <gui_docking/gui_docking.h>

namespace tachyon
{
    namespace
    {
        TEST(ViewState, ANodeViewsPanAndZoomComeBack)
        {
            nodes::NodeView view;
            view.transform.r0 = float3{ 1.5f, 0.0f, 120.0f };
            view.transform.r1 = float3{ 0.0f, 1.5f, -40.0f };
            const std::string saved = SaveViewState(view);

            nodes::NodeView again;
            ASSERT_TRUE(RestoreViewState(again, saved));
            EXPECT_EQ(again.transform, view.transform);
        }

        // A damaged state: numbers that would leave the view unusable are refused.
        TEST(ViewState, AnUnusableViewIsRefused)
        {
            nodes::NodeView view;
            view.transform.r0 = float3{ 2.0f, 0.0f, 5.0f };
            EXPECT_FALSE(RestoreViewState(view, R"({"transform":[0,0,10,0,0,20]})")) << "no scale: can't be inverted";
            EXPECT_EQ(view.transform.r0.x, 2.0f);

        }

        TEST(ViewState, ACurvePlotsShownPartComesBack)
        {
            curves::CurveView view;
            view.shown    = curves::CurveRange{ 0.25f, 0.75f, -1.0f, 2.0f };
            view.shownSet = true;
            curves::CurveView again;
            ASSERT_TRUE(RestoreViewState(again, SaveViewState(view)));
            EXPECT_TRUE(again.shownSet);
            EXPECT_EQ(again.shown, view.shown);

            curves::CurveView never;   // never opened: nothing in view yet, and nothing to keep
            EXPECT_EQ(SaveViewState(never), "");
        }

        TEST(ViewState, TheSettingsPageOpenComesBackByName)
        {
            views::SettingsPanelState settings;
            const ID general  { .value{ .integer = 11 } };
            const ID advanced { .value{ .integer = 12 } };
            settings.AddPage(general, "General", [] {});
            settings.AddPage(advanced, "Advanced", [] {});
            settings.selectedID = advanced;
            const std::string saved = SaveViewState(settings);

            views::SettingsPanelState again;
            const ID generalAgain  { .value{ .integer = 21 } };
            const ID advancedAgain { .value{ .integer = 22 } };
            again.AddPage(generalAgain, "General", [] {});
            again.AddPage(advancedAgain, "Advanced", [] {});
            ASSERT_TRUE(RestoreViewState(again, saved));
            EXPECT_EQ(again.selectedID, advancedAgain);

            views::SettingsPanelState fewer;
            fewer.AddPage(generalAgain, "General", [] {});
            EXPECT_FALSE(RestoreViewState(fewer, saved));
            EXPECT_EQ(fewer.selectedID, generalAgain);
        }

        TEST(ViewState, TextItCantReadChangesNothing)
        {
            nodes::NodeView view;
            view.transform.r0 = float3{ 2.0f, 0.0f, 5.0f };
            const float3x2 before = view.transform;
            for (std::string_view text : { "", "not json", "{}", R"({"transform":[1,2]})", R"({"transform":"x"})" })
            {
                EXPECT_FALSE(RestoreViewState(view, text)) << text;
                EXPECT_EQ(view.transform, before) << text;
            }
        }
    }
}
