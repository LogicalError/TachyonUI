// Keyboard focus in the timeline and its editor: Tab reaches their parts, and each part it
// reaches shows it has the focus (its style changes when focused, or that of a box around it
// that takes its state).

#include <gtest/gtest.h>

#include "app_controls_test.h"

#include <gui_core/style/gui_style.h>

#include <algorithm>
#include <vector>

namespace tachyon::app_controls
{
    using GUITest::HeadlessGUIApp;

    namespace
    {
        class TimelineFocusTest : public ::testing::Test
        {
        protected:
            void SetUp() override
            {
                app.SetStyleFiles(kStyleFiles);
                ASSERT_TRUE(app.Initialize());
                timelineID = app.idManager.CreateStaticID();
                editorID   = app.idManager.CreateStaticID();
            }
            void TearDown() override { app.Cleanup(); }

            void Frame()
            {
                app.Frame([&] {
                    app.BeginRootWindow();
                    Timeline(app, controlsContext, timelineID, playback, TimelineOptions{ .duration = 4.0f });
                    TimelineEditor(app, controlsContext, editorID, animation, LayoutOverride{}.Height(240));
                    app.EndRootWindow();
                });
            }

            // Whether `id` is `control` or inside it.
            bool PartOf(ID id, ID control) const
            {
                const auto& storage = app.elementStorage;
                for (ElementRef ref = storage.FindElementRefByID(id); ref.IsValid(); ref = storage.GetParentRef(ref))
                    if (storage.GetElementUnsafe(ref).id == control)
                        return true;
                return false;
            }

            // Whether `id`'s element, or a box around it that takes its state, looks different
            // when focused.
            bool ShowsFocus(ID id) const
            {
                const auto& storage = app.elementStorage;
                auto looksFocused = [&](const Element& e) {
                    const VisualBoxStyle* normal  = app.styleManager.GetVisualBoxStyle(e.styleRef.visualBoxStyleIndex, ElementState::None);
                    const VisualBoxStyle* focused = app.styleManager.GetVisualBoxStyle(e.styleRef.visualBoxStyleIndex, ElementState::Focused);
                    return normal && focused && !(*normal == *focused);
                };
                const ElementRef self = storage.FindElementRefByID(id);
                for (ElementRef ref = self; ref.IsValid(); ref = storage.GetParentRef(ref))
                {
                    const Element& e = storage.GetElementUnsafe(ref);
                    if (e.id != id && (e.flags & ElementFlags::PropagatesDescendantState) == ElementFlags::None)
                        continue;
                    if (looksFocused(e))
                        return true;
                }
                if (self.IsValid())
                    for (const Element& part : storage.GetChildrenSpan(self))
                        if ((part.state & ElementState::Focused) != ElementState::None && looksFocused(part))
                            return true;
                return false;
            }

            HeadlessGUIApp app;
            Context        controlsContext;
            ID             timelineID, editorID;
            TimelineState  playback;
            TimelineView   animation;
        };

        TEST_F(TimelineFocusTest, TabReachesTheirPartsAndEachShowsTheFocus)
        {
            Frame();
            Frame();
            std::vector<ID> visited;
            for (int i = 0; i < 80; ++i)
            {
                app.InjectKey(KeyCode::Tab, KeyAction::KeyDown);
                Frame();
                app.InjectKey(KeyCode::Tab, KeyAction::KeyUp);
                Frame();
                const ID focused = app.guiStateManager.Interaction().GetFocusedID();
                if (focused == ID::Invalid() || (!visited.empty() && focused == visited.front()))
                    break;
                visited.push_back(focused);
            }
            // The Timeline's buttons and scrubber: its six buttons and the scrubber.
            EXPECT_EQ(std::count_if(visited.begin(), visited.end(), [&](ID id) { return PartOf(id, timelineID); }), 7);
            // The editor's: its toolbar, its filter and its lanes at least.
            EXPECT_GE(std::count_if(visited.begin(), visited.end(), [&](ID id) { return PartOf(id, editorID); }), 10);
            for (const ID id : visited)
            {
                app.guiStateManager.Interaction().SetFocusID(id);
                Frame();
                EXPECT_TRUE(ShowsFocus(id)) << "a Tab stop shows no focus";
            }
        }
    }
}
