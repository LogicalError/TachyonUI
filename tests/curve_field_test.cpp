// CurveField and its editor: opening and closing it, picking, dragging and adding keys, the
// tangent handles, the keys, the wheel, the channels, the presets and the menu.

#include <gtest/gtest.h>
#include <gui_curves/gui_curves.h>

#include "gpu/allocation_count.h"
#include "headless_gui_app.h"

#include <cmath>
#include <string>

namespace tachyon
{
    using GUITest::HeadlessGUIApp;

    namespace
    {
        class CurveFieldTest : public ::testing::Test
        {
        protected:
            HeadlessGUIApp app;
            curves::Context curvesContext;
            curves::CurveView view;
            ID fieldID {};
            std::vector<curves::CurveEdit> edits;
            bool returned = false;

            void SetUp() override
            {
                ASSERT_TRUE(app.Initialize());
                app.runPostLayoutCallbacks = true;   // the editor keeps where its plot is
                fieldID = app.idManager.CreateStaticID();
                const float2 points[] = { { 0.0f, 0.0f }, { 0.5f, 0.5f }, { 1.0f, 1.0f } };
                view.channels = { curves::CurveChannel{ .name = "Value", .curve = curves::MakeCurve(points) } };
                for (curves::CurveKey& k : view.channels[0].curve.keys)
                    k.stableID = app.idManager.CreateStaticID();
                view.onEdit = [this](const curves::CurveEdit& edit) { edits.push_back(edit); };
            }
            void TearDown() override { app.Cleanup(); }

            void Frame()
            {
                app.Frame([&] {
                    app.BeginRootWindow({ 1000, 800 });
                    returned = curves::CurveField(app, curvesContext, fieldID, view, LayoutOverride::FixedWidth(200));
                    app.EndRootWindow();
                });
            }

            void Open()
            {
                Frame();
                app.ClickAt(app.CenterOf(fieldID));
                Frame();
                Frame();
                ASSERT_TRUE(view.popupOpen);
                ASSERT_GT(view.plotRect.w, 0);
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

            std::vector<ID> AllWithStyle(StyleRef style)
            {
                std::vector<ID> ids;
                const auto& storage = app.elementStorage;
                for (auto it = storage.TopDownDepthScanBegin(); it != storage.TopDownDepthScanEnd(); ++it)
                    for (const Element& e : it->GetChildren(storage))
                        if (e.styleRef.layoutStyleIndex == style.layoutStyleIndex
                            && e.styleRef.visualBoxStyleIndex == style.visualBoxStyleIndex)
                            ids.push_back(e.id);
                return ids;
            }

            curves::CurveRange Shown() const { return view.shownSet ? view.shown : view.range; }

            // Where a time and value are on the plot, in pixels.
            int2 At(float time, float value) const
            {
                const curves::CurveRange s = Shown();
                const IntRect r = view.plotRect;
                return { int32_t(std::lround(float(r.x) + (time - s.timeMin) / (s.timeMax - s.timeMin) * float(r.w))),
                         int32_t(std::lround(float(r.y + r.h) - (value - s.valueMin) / (s.valueMax - s.valueMin) * float(r.h))) };
            }
            int2 KeyAt(int k, int channel = 0) const
            {
                const curves::CurveKey& key = view.channels[size_t(channel)].curve.keys[size_t(k)];
                return At(key.time, key.value);
            }
            float TimeAt(int x) const
            {
                const curves::CurveRange s = Shown();
                return s.timeMin + float(x - view.plotRect.x) / float(view.plotRect.w) * (s.timeMax - s.timeMin);
            }
            // The end of a key's handle on a side.
            int2 HandleAt(int k, bool out)
            {
                const curves::CurveKey& key = view.channels[0].curve.keys[size_t(k)];
                const curves::CurveRange s = Shown();
                const float sx = float(view.plotRect.w) / (s.timeMax - s.timeMin), sy = float(view.plotRect.h) / (s.valueMax - s.valueMin);
                const float slope = out ? key.outSlope : key.inSlope;
                float dx = 1.0f, dy = -slope * sy / sx;
                const float len = std::hypot(dx, dy);
                const float length = float(app.styleManager.Px(40)) * (out ? 1.0f : -1.0f);
                const int2 p = KeyAt(k);
                return { p.x + int32_t(std::lround(dx / len * length)), p.y + int32_t(std::lround(dy / len * length)) };
            }

            void Drag(int2 from, int2 to, MouseButtons button = MouseButtons::Left, KeyModifier mods = KeyModifier::None)
            {
                app.InjectMouseMove(from, MouseButtons::None, mods);
                app.InjectMouseDown(from, button, mods);
                Frame();
                app.InjectMouseMove({ (from.x + to.x) / 2, (from.y + to.y) / 2 }, button, mods);
                Frame();
                app.InjectMouseMove(to, button, mods);
                Frame();
                app.InjectMouseUp(to, button, mods);
                Frame();
            }

            void RightClick(int2 at)
            {
                app.InjectMouseMove(at);
                Frame();
                app.ClickAt(at, MouseButtons::Right);
                Frame();
                Frame();
            }

            // A menu item: the menu is a window of its own, over the editor's.
            void ClickMenuItem(std::string_view text)
            {
                const ID item = app.FindByText(text);
                ASSERT_NE(item, ID::Invalid()) << text;
                app.mouseWindow = app.menuManager.levels[0].windowID;
                app.InjectMouseMove(app.CenterOf(item));
                Frame();
                app.ClickAt(app.CenterOf(item));
                Frame();
                app.mouseWindow = ID::Invalid();
                Frame();
            }

            ID KeyID(int k, int channel = 0) const { return view.channels[size_t(channel)].curve.keys[size_t(k)].stableID; }
        };

        // ---------------------------------------------------------------------
        // The field and its window
        // ---------------------------------------------------------------------

        // Channels taken away by the app: the active one becomes one still there.
        TEST_F(CurveFieldTest, AnActiveChannelThatIsGoneBecomesOneThatIsThere)
        {
            view.activeChannel = 3;
            Frame();
            EXPECT_EQ(view.activeChannel, int(view.channels.size()) - 1);
            view.activeChannel = -2;
            Frame();
            EXPECT_EQ(view.activeChannel, 0);
        }

        TEST_F(CurveFieldTest, AClickOpensTheEditorAndAnotherClosesIt)
        {
            Frame();
            EXPECT_EQ(FindByStyle(curves::GetStyles(app, curvesContext).curvePlotStyleRef), ID::Invalid());
            app.ClickAt(app.CenterOf(fieldID));
            Frame();
            Frame();
            EXPECT_TRUE(view.popupOpen);
            EXPECT_NE(FindByStyle(curves::GetStyles(app, curvesContext).curvePlotStyleRef), ID::Invalid());
            app.ClickAt(app.CenterOf(fieldID));
            Frame();
            Frame();
            EXPECT_FALSE(view.popupOpen);
            EXPECT_EQ(FindByStyle(curves::GetStyles(app, curvesContext).curvePlotStyleRef), ID::Invalid());
        }

        TEST_F(CurveFieldTest, EscapeClosesTheEditor)
        {
            Open();
            app.InjectKey(KeyCode::Escape);
            Frame();
            Frame();
            EXPECT_FALSE(view.popupOpen);
            EXPECT_EQ(app.guiStateManager.Interaction().GetFocusedID(), fieldID) << "the keyboard back on the field";
        }

        // The field says so on the frame after a change, once.
        TEST_F(CurveFieldTest, TheFieldReportsAChange)
        {
            Frame();
            EXPECT_FALSE(returned);
            curves::CommitCurveEdit(view, curves::SetCurveWrapEdit(view, 0, curves::CurveWrapMode::Loop, curves::CurveWrapMode::Loop));
            Frame();
            EXPECT_TRUE(returned);
            Frame();
            EXPECT_FALSE(returned);
        }

        TEST_F(CurveFieldTest, ADisabledFieldDoesntOpen)
        {
            auto disabledFrame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow({ 1000, 800 });
                    app.BeginDisabled();
                    curves::CurveField(app, curvesContext, fieldID, view, LayoutOverride::FixedWidth(200));
                    app.EndDisabled();
                    app.EndRootWindow();
                });
            };
            disabledFrame();
            app.ClickAt(app.CenterOf(fieldID));
            disabledFrame();
            disabledFrame();
            EXPECT_FALSE(view.popupOpen);

            // Disabled while open: it closes.
            view.popupOpen = true;
            disabledFrame();
            EXPECT_FALSE(view.popupOpen);
        }

        // ---------------------------------------------------------------------
        // Keys
        // ---------------------------------------------------------------------

        TEST_F(CurveFieldTest, AClickSelectsAKeyAndTheEmptyPlotClearsIt)
        {
            Open();
            app.ClickAt(KeyAt(1));
            Frame();
            EXPECT_EQ(view.selectedKeys, std::unordered_set<ID>{ KeyID(1) });
            app.ClickAt(KeyAt(2), MouseButtons::Left, KeyModifier::Shift);
            Frame();
            EXPECT_EQ(view.selectedKeys.size(), 2u) << "Shift adds";
            app.ClickAt(KeyAt(1), MouseButtons::Left, KeyModifier::Control);
            Frame();
            EXPECT_EQ(view.selectedKeys, std::unordered_set<ID>{ KeyID(2) }) << "Ctrl toggles";
            app.ClickAt(At(0.2f, 0.9f));
            Frame();
            EXPECT_TRUE(view.selectedKeys.empty());
            EXPECT_TRUE(edits.empty());
        }

        // A dragged key moves with the pointer; the edit comes once, on the release.
        TEST_F(CurveFieldTest, DraggingAKeyMovesIt)
        {
            Open();
            Drag(KeyAt(1), At(0.6f, 0.3f));
            const curves::CurveKey& k = view.channels[0].curve.keys[1];
            EXPECT_NEAR(k.time, 0.6f, 0.02f);
            EXPECT_NEAR(k.value, 0.3f, 0.02f);
            ASSERT_EQ(edits.size(), 1u);
            EXPECT_EQ(edits[0].changes[0].from.keys[1].time, 0.5f);
            EXPECT_EQ(view.selectedKeys, std::unordered_set<ID>{ k.stableID });
        }

        // A key dragged past its neighbor: the keys in time order again.
        TEST_F(CurveFieldTest, DraggingPastANeighborReorders)
        {
            Open();
            const ID first = KeyID(0);
            Drag(KeyAt(0), At(0.75f, 0.2f));
            const auto& keys = view.channels[0].curve.keys;
            EXPECT_EQ(keys[1].stableID, first);
            EXPECT_LT(keys[0].time, keys[1].time);
            EXPECT_LT(keys[1].time, keys[2].time);
        }

        // Where two channels' keys meet, the active channel's is picked.
        TEST_F(CurveFieldTest, TheActiveChannelsKeyComesFirst)
        {
            const float2 points[] = { { 0.0f, 0.2f }, { 0.5f, 0.5f }, { 1.0f, 0.2f } };
            view.channels.push_back(curves::CurveChannel{ .name = "G", .color = curves::CurveChannelColor::Green, .curve = curves::MakeCurve(points) });
            for (curves::CurveKey& k : view.channels[1].curve.keys)
                k.stableID = app.idManager.CreateStaticID();
            view.activeChannel = 1;
            Open();
            app.ClickAt(KeyAt(1, 1));
            Frame();
            EXPECT_EQ(view.selectedKeys, std::unordered_set<ID>{ KeyID(1, 1) });
            view.activeChannel = 0;
            Frame();
            app.ClickAt(KeyAt(1, 0));
            Frame();
            EXPECT_EQ(view.selectedKeys, std::unordered_set<ID>{ KeyID(1, 0) });
        }

        // Keys stay in the range's time; in its values too with clampValues.
        TEST_F(CurveFieldTest, DraggedKeysStayInTheRange)
        {
            view.clampValues = true;
            Open();
            const ID dragged = KeyID(1);
            Drag(KeyAt(1), { view.plotRect.x + view.plotRect.w + 200, view.plotRect.y - 200 });
            const auto& keys = view.channels[0].curve.keys;
            const auto k = std::find_if(keys.begin(), keys.end(), [dragged](const curves::CurveKey& key) { return key.stableID == dragged; });
            ASSERT_NE(k, keys.end());
            EXPECT_EQ(k->time, 1.0f);
            EXPECT_EQ(k->value, 1.0f);
        }

        TEST_F(CurveFieldTest, EscapePutsADraggedKeyBack)
        {
            Open();
            const curves::Curve before = view.channels[0].curve;
            const int2 from = KeyAt(1), to = At(0.7f, 0.1f);
            app.InjectMouseMove(from);
            app.InjectMouseDown(from);
            Frame();
            app.InjectMouseMove(to, MouseButtons::Left);
            Frame();
            EXPECT_FALSE(view.channels[0].curve == before);
            app.InjectKey(KeyCode::Escape);
            Frame();
            app.InjectMouseUp(to);
            Frame();
            EXPECT_TRUE(view.channels[0].curve == before);
            EXPECT_TRUE(edits.empty());
            EXPECT_TRUE(view.popupOpen) << "the drag ends, the editor stays";
        }

        // A double click that adds no key (on a hidden channel's plot) holds no ID for one.
        TEST_F(CurveFieldTest, ADoubleClickThatAddsNoKeyGivesItsIDBack)
        {
            Open();
            view.channels[0].visible = false;
            Frame();
            const size_t ids = app.idManager.GetStaticIDCount();
            const size_t keys = view.channels[0].curve.keys.size();
            const int2 at = At(0.25f, 0.8f);
            app.ClickAt(at);
            Frame();
            app.ClickAt(at);
            Frame();
            EXPECT_EQ(view.channels[0].curve.keys.size(), keys) << "nothing added";
            EXPECT_EQ(app.idManager.GetStaticIDCount(), ids) << "no ID held for it";
        }

        TEST_F(CurveFieldTest, ADoubleClickAddsAKey)
        {
            Open();
            const int2 at = At(0.25f, 0.8f);
            app.ClickAt(at);
            Frame();
            app.ClickAt(at);
            Frame();
            ASSERT_EQ(view.channels[0].curve.keys.size(), 4u);
            const curves::CurveKey& added = view.channels[0].curve.keys[1];
            EXPECT_NEAR(added.time, 0.25f, 0.01f);
            EXPECT_NEAR(added.value, 0.8f, 0.01f);
            EXPECT_EQ(view.selectedKeys, std::unordered_set<ID>{ added.stableID });
            EXPECT_EQ(edits.size(), 1u);

            // Near the curve: on it.
            const curves::Curve before = view.channels[0].curve;
            const float onCurve = curves::EvaluateCurve(before, 0.8f);
            const int2 near = At(0.8f, onCurve);
            app.ClickAt({ near.x, near.y + 3 });
            Frame();
            app.ClickAt({ near.x, near.y + 3 });
            Frame();
            ASSERT_EQ(view.channels[0].curve.keys.size(), 5u);
            const curves::CurveKey& onIt = view.channels[0].curve.keys[3];
            EXPECT_NEAR(onIt.value, curves::EvaluateCurve(before, onIt.time), 1e-5f);
        }

        TEST_F(CurveFieldTest, ABoxSelects)
        {
            Open();
            Drag(At(-0.05f, -0.05f), At(0.6f, 0.6f));
            EXPECT_EQ(view.selectedKeys, (std::unordered_set<ID>{ KeyID(0), KeyID(1) }));
            Drag(At(0.85f, 0.85f), At(1.05f, 1.05f), MouseButtons::Left, KeyModifier::Shift);
            EXPECT_EQ(view.selectedKeys.size(), 3u) << "Shift adds";
            Drag(At(0.4f, 0.4f), At(0.6f, 0.6f), MouseButtons::Left, KeyModifier::Control);
            EXPECT_EQ(view.selectedKeys, (std::unordered_set<ID>{ KeyID(0), KeyID(2) })) << "Ctrl toggles";
        }

        TEST_F(CurveFieldTest, TheKeys)
        {
            Open();
            app.ClickAt(KeyAt(1));
            Frame();
            app.InjectKey(KeyCode::Delete);
            Frame();
            EXPECT_EQ(view.channels[0].curve.keys.size(), 2u);
            EXPECT_EQ(edits.size(), 1u);

            app.InjectKey(KeyCode::KeyA, KeyAction::KeyDown, KeyModifier::Control);
            Frame();
            EXPECT_EQ(view.selectedKeys.size(), 2u);
            app.InjectKey(KeyCode::Escape);
            Frame();
            EXPECT_TRUE(view.selectedKeys.empty());
            EXPECT_TRUE(view.popupOpen) << "Escape cleared the selection first";

            view.shown = { 0.4f, 0.5f, 0.4f, 0.5f };
            view.shownSet = true;
            app.InjectKey(KeyCode::KeyA);
            Frame();
            EXPECT_LE(view.shown.timeMin, 0.0f) << "A frames all the keys";
            EXPECT_GE(view.shown.timeMax, 1.0f);
            EXPECT_LT(view.shown.valueMin, 0.0f) << "with a margin";
            EXPECT_GT(view.shown.valueMax, 1.0f);
        }

        // A handle's drag sets the slope: both sides of a key (it turns Aligned), one side of a
        // Free one.
        TEST_F(CurveFieldTest, DraggingAHandleSetsTheSlope)
        {
            Open();
            app.ClickAt(KeyAt(1));
            Frame();
            const int2 handle = HandleAt(1, true);
            Drag(handle, { handle.x, handle.y - 40 });
            const curves::CurveKey& k = view.channels[0].curve.keys[1];
            EXPECT_EQ(k.tangents, curves::CurveTangentMode::Aligned);
            EXPECT_GT(k.outSlope, 1.5f);
            EXPECT_EQ(k.inSlope, k.outSlope);
            ASSERT_EQ(edits.size(), 1u);

            view.channels[0].curve.keys[1].tangents = curves::CurveTangentMode::Free;
            const float out = k.outSlope;
            const int2 in = HandleAt(1, false);
            Drag(in, { in.x, in.y + 30 });
            EXPECT_EQ(view.channels[0].curve.keys[1].outSlope, out) << "the other side stays";
            EXPECT_NE(view.channels[0].curve.keys[1].inSlope, out);
            EXPECT_EQ(view.channels[0].curve.keys[1].tangents, curves::CurveTangentMode::Free);
        }

        // The key or handle under the pointer is the hovered one, for its hover look; none over
        // the empty plot.
        TEST_F(CurveFieldTest, TheKeyOrHandleUnderThePointerIsHovered)
        {
            Open();
            app.InjectMouseMove(KeyAt(1));
            Frame();
            EXPECT_EQ(view.hover.part.key, KeyID(1));
            EXPECT_EQ(view.hover.part.handleKey, ID::Invalid());
            app.InjectMouseMove(At(0.2f, 0.9f));
            Frame();
            EXPECT_EQ(view.hover.part.key, ID::Invalid()) << "the empty plot";

            app.ClickAt(KeyAt(1));
            Frame();
            app.InjectMouseMove(HandleAt(1, true));
            Frame();
            EXPECT_EQ(view.hover.part.handleKey, KeyID(1));
            EXPECT_TRUE(view.hover.part.handleOut);
            EXPECT_EQ(view.hover.part.key, ID::Invalid()) << "the handle, not the key";
        }

        // The curve under the pointer, away from its keys, is hovered; a press on it makes it
        // the active one.
        TEST_F(CurveFieldTest, TheCurveUnderThePointerIsHovered)
        {
            const float2 flat[] = { { 0.0f, 0.2f }, { 1.0f, 0.2f } };
            view.channels.push_back(curves::CurveChannel{ .name = "G", .color = curves::CurveChannelColor::Green, .curve = curves::MakeCurve(flat) });
            for (curves::CurveKey& k : view.channels[1].curve.keys)
                k.stableID = app.idManager.CreateStaticID();
            view.activeChannel = 0;
            Open();
            app.InjectMouseMove(At(0.7f, 0.2f));
            Frame();
            EXPECT_EQ(view.hover.part.channel, 1);
            app.InjectMouseMove(At(0.3f, curves::EvaluateCurve(view.channels[0].curve, 0.3f)));
            Frame();
            EXPECT_EQ(view.hover.part.channel, 0) << "the diagonal";
            app.InjectMouseMove(At(0.2f, 0.9f));
            Frame();
            EXPECT_EQ(view.hover.part.channel, -1) << "the empty plot";
            app.InjectMouseMove(KeyAt(1));
            Frame();
            EXPECT_EQ(view.hover.part.channel, -1) << "a key, not its curve";

            app.ClickAt(At(0.7f, 0.2f));
            Frame();
            EXPECT_EQ(view.activeChannel, 1);
            EXPECT_TRUE(view.selectedKeys.empty());
        }

        // Only a Bezier segment has handles: none leaving a Linear key, none arriving after a
        // Constant one.
        TEST_F(CurveFieldTest, NoHandlesOnStraightOrSteppedSides)
        {
            view.channels[0].curve.keys[1].interpolation = curves::CurveInterpolation::Linear;
            view.channels[0].curve.keys[0].interpolation = curves::CurveInterpolation::Constant;
            Open();
            for (const bool out : { true, false })
            {
                app.ClickAt(KeyAt(1));
                Frame();
                ASSERT_TRUE(view.selectedKeys.contains(KeyID(1)));
                const int2 handle = HandleAt(1, out);
                Drag(handle, { handle.x, handle.y - 40 });
                EXPECT_EQ(view.channels[0].curve.keys[1].tangents, curves::CurveTangentMode::Auto) << (out ? "out" : "in");
            }
        }

        // ---------------------------------------------------------------------
        // The view
        // ---------------------------------------------------------------------

        TEST_F(CurveFieldTest, TheWheelZoomsAndTheMiddleButtonPans)
        {
            Open();
            const int2 center = At(0.5f, 0.5f);
            app.InjectMouseScroll(center, { 0, 1 });
            Frame();
            ASSERT_TRUE(view.shownSet);
            EXPECT_LT(view.shown.timeMax - view.shown.timeMin, 1.0f) << "in";
            EXPECT_LT(view.shown.valueMax - view.shown.valueMin, 1.0f);
            EXPECT_NEAR(view.shown.timeMin + view.shown.timeMax, 1.0f, 0.02f) << "round the pointer";
            app.InjectMouseScroll(center, { 0, -1 });
            app.InjectMouseScroll(center, { 0, -1 });
            Frame();
            EXPECT_GT(view.shown.timeMax - view.shown.timeMin, 1.0f) << "out";

            const curves::CurveRange before = view.shown;
            app.InjectMouseScroll(center, { 0, 1 }, KeyModifier::Alt);
            Frame();
            EXPECT_EQ(view.shown.valueMin, before.valueMin) << "Alt: the time only";
            EXPECT_LT(view.shown.timeMax - view.shown.timeMin, before.timeMax - before.timeMin);

            const curves::CurveRange zoomed = view.shown;
            app.InjectMouseScroll(center, { 0, -1 }, KeyModifier::Shift);
            Frame();
            EXPECT_GT(view.shown.timeMin, zoomed.timeMin) << "Shift scrolls along the time";
            EXPECT_FLOAT_EQ(view.shown.timeMax - view.shown.timeMin, zoomed.timeMax - zoomed.timeMin) << "no zoom";

            const curves::CurveRange panned = view.shown;
            Drag(center, { center.x - 50, center.y + 40 }, MouseButtons::Middle);
            EXPECT_GT(view.shown.timeMin, panned.timeMin) << "dragged left: later times";
            EXPECT_GT(view.shown.valueMin, panned.valueMin) << "dragged down: higher values";
            EXPECT_TRUE(edits.empty());

            // Alt + left drags it too, and leaves the keys alone.
            const curves::CurveRange again = view.shown;
            app.InjectMouseMove(center, MouseButtons::None, KeyModifier::Alt);
            app.InjectMouseDown(center, MouseButtons::Left, KeyModifier::Alt);
            Frame();
            app.InjectMouseMove({ center.x - 50, center.y }, MouseButtons::Left, KeyModifier::Alt);
            Frame();
            app.InjectMouseUp({ center.x - 50, center.y }, MouseButtons::Left, KeyModifier::Alt);
            Frame();
            EXPECT_GT(view.shown.timeMin, again.timeMin) << "Alt + left";
            EXPECT_TRUE(edits.empty());
            EXPECT_TRUE(view.selectedKeys.empty());
        }

        // With the wheel set to scroll, it scrolls the view; Ctrl+wheel and a pinch zoom.
        TEST_F(CurveFieldTest, TheWheelScrollsInPanMode)
        {
            app.SetWheelMode(WheelMode::Pan);
            Open();
            const int2 center = At(0.5f, 0.5f);
            app.InjectMouseScroll(center, { 0, -1 });
            Frame();
            ASSERT_TRUE(view.shownSet);
            EXPECT_FLOAT_EQ(view.shown.timeMax - view.shown.timeMin, 1.0f) << "no zoom";
            EXPECT_LT(view.shown.valueMin, 0.0f) << "toward the user: lower values";
            app.InjectMouseScroll(center, { 0, 1 }, KeyModifier::Control);
            Frame();
            EXPECT_LT(view.shown.timeMax - view.shown.timeMin, 1.0f) << "Ctrl zooms in";
            const float span = view.shown.timeMax - view.shown.timeMin;
            app.InjectPinch(0.5f);
            Frame();
            EXPECT_GT(view.shown.timeMax - view.shown.timeMin, span) << "a pinch together zooms out";
        }

        // ---------------------------------------------------------------------
        // Channels, presets, wrap, menu
        // ---------------------------------------------------------------------

        TEST_F(CurveFieldTest, ChannelsPickAndHide)
        {
            const float2 flat[] = { { 0.0f, 0.2f }, { 1.0f, 0.2f } };
            view.channels.push_back(curves::CurveChannel{ .name = "G", .color = curves::CurveChannelColor::Green, .curve = curves::MakeCurve(flat) });
            for (curves::CurveKey& k : view.channels[1].curve.keys)
                k.stableID = app.idManager.CreateStaticID();
            Open();
            const std::vector<ID> chips = AllWithStyle(curves::GetStyles(app, curvesContext).curveChannelStyleRef);
            ASSERT_EQ(chips.size(), 2u);
            app.ClickAt(app.CenterOf(chips[1]));
            Frame();
            EXPECT_EQ(view.activeChannel, 1);

            // A click on a key makes its channel the active one.
            app.ClickAt(KeyAt(1, 0));
            Frame();
            EXPECT_EQ(view.activeChannel, 0);

            // Its eye hides it: its keys no longer selected, nor picked, nor added to.
            view.selectedKeys = { KeyID(0, 1) };
            Frame();
            const std::vector<ID> eyes = AllWithStyle(app.theme.iconButtonStyleRef);   // an eye after each chip, then frame all
            ASSERT_EQ(eyes.size(), 3u);
            app.ClickAt(app.CenterOf(eyes[1]));
            Frame();
            Frame();
            EXPECT_FALSE(view.channels[1].visible);
            EXPECT_TRUE(view.selectedKeys.empty());
            app.ClickAt(KeyAt(0, 1));
            Frame();
            EXPECT_FALSE(view.selectedKeys.contains(KeyID(0, 1)));
            EXPECT_TRUE(curves::AddCurveKeyEdit(view, 1, 0.5f, 0.5f, app.idManager.CreateStaticID()).empty());
        }

        TEST_F(CurveFieldTest, APresetReplacesTheActiveCurve)
        {
            Open();
            const std::vector<ID> presets = AllWithStyle(curves::GetStyles(app, curvesContext).curvePresetStyleRef);
            ASSERT_EQ(presets.size(), curves::DefaultCurvePresets().size());
            app.ClickAt(app.CenterOf(presets[0]));   // constant
            Frame();
            ASSERT_EQ(edits.size(), 1u);
            EXPECT_EQ(view.channels[0].curve.keys.size(), 2u);
            EXPECT_EQ(curves::EvaluateCurve(view.channels[0].curve, 0.3f), 1.0f);

            view.presets = { curves::CurvePreset{ .name = "Mine", .curve = curves::DefaultCurvePresets()[2].curve } };
            Frame();
            Frame();
            const std::vector<ID> own = AllWithStyle(curves::GetStyles(app, curvesContext).curvePresetStyleRef);
            ASSERT_EQ(own.size(), 1u) << "the app's own in place of the built-in ones";
            app.ClickAt(app.CenterOf(own[0]));
            Frame();
            EXPECT_FLOAT_EQ(curves::EvaluateCurve(view.channels[0].curve, 0.25f), 0.75f);
        }

        // The presets are drawn from the view's list each frame, not copied (names and keys)
        // into each one's handler and drawing: twice as many cost no more allocations a frame.
        TEST_F(CurveFieldTest, MorePresetsCostNoMoreAllocationsAFrame)
        {
            if (!AllocationCount::ScopedAllocationCount::Supported())
                GTEST_SKIP() << "allocations are counted in Debug builds with MSVC's CRT";
            Open();
            const auto allocationsAFrame = [&](int count) {
                view.presets.clear();
                for (int p = 0; p < count; ++p)
                    view.presets.push_back(curves::CurvePreset{ .name = "A preset with a long name " + std::to_string(p),
                                                        .curve = curves::DefaultCurvePresets()[size_t(p) % curves::DefaultCurvePresets().size()].curve });
                for (int i = 0; i < 4; ++i)
                    Frame();
                AllocationCount::ScopedAllocationCount allocations;
                Frame();
                return allocations.Count();
            };
            const uint64_t fewer = allocationsAFrame(4);
            const uint64_t more  = allocationsAFrame(8);
            EXPECT_EQ(more, fewer) << "allocations that grow with the presets";
        }

        // A right click on a key: its menu, which sets its mode or deletes it.
        TEST_F(CurveFieldTest, TheKeysMenu)
        {
            Open();
            const int2 key = KeyAt(1);
            RightClick(key);
            EXPECT_EQ(view.menuKey, KeyID(1));
            EXPECT_EQ(view.selectedKeys, std::unordered_set<ID>{ KeyID(1) });
            ClickMenuItem("Flat");
            EXPECT_EQ(view.channels[0].curve.keys[1].tangents, curves::CurveTangentMode::Flat);
            EXPECT_EQ(view.channels[0].curve.keys[1].outSlope, 0.0f);

            RightClick(key);
            ClickMenuItem("Linear");
            EXPECT_EQ(view.channels[0].curve.keys[1].interpolation, curves::CurveInterpolation::Linear) << "to the next key, straight";

            RightClick(key);
            ClickMenuItem("Delete key");
            EXPECT_EQ(view.channels[0].curve.keys.size(), 2u);
            EXPECT_EQ(edits.size(), 3u);
        }

        // A right click on the empty plot: Add key, there.
        TEST_F(CurveFieldTest, ThePlotsMenu)
        {
            Open();
            RightClick(At(0.25f, 0.9f));
            EXPECT_EQ(view.menuKey, ID::Invalid());
            ClickMenuItem("Add key");
            ASSERT_EQ(view.channels[0].curve.keys.size(), 4u);
            EXPECT_NEAR(view.channels[0].curve.keys[1].time, 0.25f, 0.01f);
            EXPECT_NEAR(view.channels[0].curve.keys[1].value, 0.9f, 0.01f);
        }

        // A right click while the menu is open opens it again for what's under the pointer now:
        // a key's menu, then the plot's, then the key's again.
        TEST_F(CurveFieldTest, ARightClickWithTheMenuOpenShowsTheMenuForWhereItIs)
        {
            Open();
            RightClick(KeyAt(1));
            ASSERT_EQ(view.menuKey, KeyID(1));
            ASSERT_NE(app.FindByText("Delete key"), ID::Invalid());

            RightClick(At(0.25f, 0.9f));
            EXPECT_EQ(view.menuKey, ID::Invalid());
            EXPECT_NE(app.FindByText("Add key"), ID::Invalid()) << "the plot's menu";
            EXPECT_EQ(app.FindByText("Delete key"), ID::Invalid());

            RightClick(KeyAt(1));
            EXPECT_EQ(view.menuKey, KeyID(1));
            EXPECT_NE(app.FindByText("Delete key"), ID::Invalid()) << "the key's menu";
            EXPECT_EQ(app.FindByText("Add key"), ID::Invalid());
        }

        // The selected key's time and value, typed.
        TEST_F(CurveFieldTest, TheSelectedKeysFields)
        {
            Open();
            const ID key = KeyID(0);
            app.ClickAt(KeyAt(0));
            Frame();
            Frame();
            const ID time = app.FindControlAfterLabel("Time");
            ASSERT_NE(time, ID::Invalid());
            app.ClickAt(app.CenterOf(time));
            Frame();
            app.InjectKey(KeyCode::End);
            app.InjectText("2");   // after its own text: a later time
            Frame();
            app.InjectKey(KeyCode::Return);
            Frame();
            Frame();
            const auto& keys = view.channels[0].curve.keys;
            const auto it = std::find_if(keys.begin(), keys.end(), [key](const curves::CurveKey& k) { return k.stableID == key; });
            ASSERT_NE(it, keys.end());
            EXPECT_GT(it->time, 0.0f) << "moved";
            EXPECT_LE(it->time, 1.0f) << "in the range";
            EXPECT_EQ(it->value, 0.0f) << "the value stays";
            EXPECT_EQ(edits.size(), 1u);
        }
    }
}
