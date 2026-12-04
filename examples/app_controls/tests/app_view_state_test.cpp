// A timeline's and a viewport's own state as text, for a panel to keep with its layout: the
// part of a timeline in view, a viewport's camera. Each comes back as it was; text that can't
// be read changes nothing.

#include <gtest/gtest.h>

#include <app_controls/gui_app_controls.h>

namespace tachyon::app_controls
{
    namespace
    {
        TEST(ViewState, ATimelinesViewComesBack)
        {
            TimelineView view;
            view.viewStart  = 2.5f;
            view.viewLength = 4.0f;
            view.zoom       = 60;
            TimelineView again;
            ASSERT_TRUE(RestoreViewState(again, SaveViewState(view)));
            EXPECT_EQ(again.viewStart, 2.5f);
            EXPECT_EQ(again.viewLength, 4.0f);
            EXPECT_EQ(again.zoom, 60);
        }

        // A damaged state: numbers that would leave the view unusable are refused.
        TEST(ViewState, AnUnusableTimelineViewIsRefused)
        {
            TimelineView timeline;
            timeline.viewLength = 3.0f;
            EXPECT_FALSE(RestoreViewState(timeline, R"({"start":0,"length":-2,"zoom":10})"));
            EXPECT_EQ(timeline.viewLength, 3.0f);
            EXPECT_TRUE(RestoreViewState(timeline, R"({"start":0,"length":0,"zoom":10})")) << "0: the whole duration";
        }

        TEST(ViewState, AViewportsCameraComesBack)
        {
            ViewportCamera camera;
            camera.target       = float3{ 1.0f, 2.0f, 3.0f };
            camera.distance     = 12.0f;
            camera.yaw          = -0.3f;
            camera.pitch        = -0.8f;
            camera.fovY         = 1.0f;
            camera.orthographic = true;
            ViewportCamera again;
            ASSERT_TRUE(RestoreViewState(again, SaveViewState(camera)));
            EXPECT_EQ(again.target, camera.target);
            EXPECT_EQ(again.distance, 12.0f);
            EXPECT_EQ(again.yaw, -0.3f);
            EXPECT_EQ(again.pitch, -0.8f);
            EXPECT_EQ(again.fovY, 1.0f);
            EXPECT_TRUE(again.orthographic);
        }

        // The page open, by its name: IDs change between runs, names don't. A page that's
        // gone keeps the one open.

        TEST(ViewState, TextACameraCantReadChangesNothing)
        {
            ViewportCamera camera;
            EXPECT_FALSE(RestoreViewState(camera, R"({"distance":-5})")) << "a camera behind its target";
            EXPECT_EQ(camera.distance, ViewportCamera{}.distance);
        }
    }
}
