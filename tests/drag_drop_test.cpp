// Unit tests for MakeDragSourceHandler / MakeDropTargetHandler, driven with
// synthetic events, and for DispatchToElementChain, which carries drag and file-drop events
// up the element tree. All of it is gui_core's: nothing here includes gui_controls.

#include <gtest/gtest.h>

#include <gui_core/gui_id.h>
#include <gui_core/gui_id_manager.h>
#include <gui_core/elements/gui_element.h>
#include <gui_core/state/gui_state_manager.h>
#include <gui_core/input/gui_input_state.h>
#include <gui_core/input/gui_input_enums.h>
#include <gui_core/input/gui_drag_drop.h>
#include <gui_core/elements/gui_element_storage.h>
#include <gui_core/style/gui_gradient_manager.h>
#include <gui_core/style/gui_style_manager.h>

#include <any>
#include <vector>

namespace tachyon
{
    namespace
    {
        ElementEvent MakeEvent(ID id, EventType type, InputState& s)
        {
            return ElementEvent{ id, type, s, nullptr, ElementRef::Invalid() };
        }

        // ===================================================================
        // Drop target - payload type filter, callback routing.
        // ===================================================================

        TEST(DropTargetHandler, AcceptsMatchingPayloadType)
        {
            uintptr_t receivedValue = 0;
            ID receivedSource{};
            auto handler = MakeDropTargetHandler(/*acceptedType*/ 42,
                [&](uintptr_t v, ID src) { receivedValue = v; receivedSource = src; });

            ID dst{}; dst.value.dynamicParts.hashValue = 1;
            ID src{}; src.value.dynamicParts.hashValue = 2;
            InputState s{};
            s.dragPayloadType  = 42;
            s.dragPayloadValue = 0xDEADBEEFu;
            s.dragSourceID     = src;
            EXPECT_TRUE(handler(MakeEvent(dst, EventType::Drop, s)));
            EXPECT_EQ(receivedValue, 0xDEADBEEFu);
            EXPECT_EQ(receivedSource, src);
        }

        TEST(DropTargetHandler, RejectsMismatchedPayloadType)
        {
            int callCount = 0;
            auto handler = MakeDropTargetHandler(/*acceptedType*/ 1,
                [&](uintptr_t, ID) { callCount++; });

            ID dst{}; dst.value.dynamicParts.hashValue = 3;
            InputState s{};
            s.dragPayloadType  = 999; // wrong
            s.dragPayloadValue = 1;
            EXPECT_FALSE(handler(MakeEvent(dst, EventType::Drop, s)));
            EXPECT_EQ(callCount, 0);
        }

        TEST(DropTargetHandler, DragEnterReturnsTrueIfPayloadMatches)
        {
            auto handler = MakeDropTargetHandler(7, nullptr);
            ID dst{}; dst.value.dynamicParts.hashValue = 1;

            InputState ok{}; ok.dragPayloadType = 7;
            EXPECT_TRUE(handler(MakeEvent(dst, EventType::DragEnter, ok)));
            EXPECT_TRUE(handler(MakeEvent(dst, EventType::DragOver, ok)));
            EXPECT_TRUE(handler(MakeEvent(dst, EventType::DragOut, ok)));

            InputState mismatched{}; mismatched.dragPayloadType = 99;
            EXPECT_FALSE(handler(MakeEvent(dst, EventType::DragEnter, mismatched)));
            EXPECT_FALSE(handler(MakeEvent(dst, EventType::DragOver, mismatched)));
            EXPECT_FALSE(handler(MakeEvent(dst, EventType::DragOut, mismatched)));
        }

        TEST(DropTargetHandler, NullCallbackOnDropIsHarmless)
        {
            auto handler = MakeDropTargetHandler(1, nullptr);
            ID dst{}; dst.value.dynamicParts.hashValue = 1;
            InputState s{}; s.dragPayloadType = 1; s.dragPayloadValue = 0;
            EXPECT_TRUE(handler(MakeEvent(dst, EventType::Drop, s)));
        }

        TEST(DropTargetHandler, IgnoresNonDragEvents)
        {
            auto handler = MakeDropTargetHandler(1, nullptr);
            ID dst{}; dst.value.dynamicParts.hashValue = 1;
            InputState s{}; s.dragPayloadType = 1;
            EXPECT_FALSE(handler(MakeEvent(dst, EventType::MouseDown, s)));
            EXPECT_FALSE(handler(MakeEvent(dst, EventType::MouseMove, s)));
            EXPECT_FALSE(handler(MakeEvent(dst, EventType::KeyDown,  s)));
        }

        // ===================================================================
        // Drag source - primes a drag in GUIStateManager.Drag() on MouseDown
        // and reacts to Left-button MouseMove for drag-update.
        // ===================================================================

        TEST(DragSourceHandler, MouseDownPrimesDrag_PromotedAfterThresholdMove)
        {
            // MouseDown makes the drag pending; m_draggedID stays Invalid until a
            // Left-held move passes the threshold.
            GUIStateManager sm{};
            int payloadFnCalls = 0;
            auto handler = MakeDragSourceHandler(sm, /*payloadType*/ 11,
                [&]() -> uintptr_t { payloadFnCalls++; return 0xABCDu; },
                [&]() -> std::any { return std::any{ std::string("payload") }; },
                /*sourceVisualizer*/ nullptr);

            ID src{}; src.value.dynamicParts.hashValue = 5;
            InputState down{};
            down.buttons     = MouseButtons::Left;
            down.prevButtons = MouseButtons::None;
            down.screenPos   = { 10, 20 };
            EXPECT_TRUE(handler(MakeEvent(src, EventType::MouseDown, down)));
            EXPECT_EQ(payloadFnCalls, 1);
            // Still pending - the drag has not been promoted yet.
            EXPECT_EQ(sm.Drag().GetDraggedID(), ID::Invalid());
            EXPECT_FALSE(sm.Drag().IsDragging());

            // Move past the 4 px threshold.
            InputState move{};
            move.buttons   = MouseButtons::Left;
            move.screenPos = { 30, 20 }; // 20 px right, well past 4 px threshold
            EXPECT_TRUE(handler(MakeEvent(src, EventType::MouseMove, move)));
            EXPECT_EQ(sm.Drag().GetDraggedID(), src);
            EXPECT_TRUE(sm.Drag().IsDragging());
        }

        TEST(DragSourceHandler, ReleasingButtonBeforeThresholdCancelsDrag)
        {
            GUIStateManager sm{};
            auto handler = MakeDragSourceHandler(sm, 1,
                []() -> uintptr_t { return 0; }, []() { return std::any{}; }, nullptr);
            ID src{}; src.value.dynamicParts.hashValue = 9;

            InputState down{};
            down.buttons     = MouseButtons::Left;
            down.prevButtons = MouseButtons::None;
            handler(MakeEvent(src, EventType::MouseDown, down));

            // Move with NO button held - UpdateFromInput should cancel.
            InputState move{};
            move.buttons = MouseButtons::None;
            handler(MakeEvent(src, EventType::MouseMove, move));
            EXPECT_FALSE(sm.Drag().IsDragging());
        }

        TEST(DragSourceHandler, RightMouseDoesNotPrimeDrag)
        {
            GUIStateManager sm{};
            auto handler = MakeDragSourceHandler(sm, 1,
                []() -> uintptr_t { return 0; },
                []() { return std::any{}; },
                nullptr);

            ID src{}; src.value.dynamicParts.hashValue = 6;
            InputState s{};
            s.buttons = MouseButtons::Right;
            EXPECT_FALSE(handler(MakeEvent(src, EventType::MouseDown, s)));
            EXPECT_EQ(sm.Drag().GetDraggedID(), ID::Invalid());
        }

        TEST(DragSourceHandler, MouseMoveWithoutLeftDoesNotUpdateDrag)
        {
            GUIStateManager sm{};
            auto handler = MakeDragSourceHandler(sm, 1,
                []() -> uintptr_t { return 0; }, []() { return std::any{}; }, nullptr);

            ID src{}; src.value.dynamicParts.hashValue = 7;
            InputState s{};
            s.buttons = MouseButtons::None;
            EXPECT_FALSE(handler(MakeEvent(src, EventType::MouseMove, s)));
        }

        // ===================================================================
        // DispatchToElementChain - from an element up through its parents.
        // ===================================================================

        class ElementChainDispatch : public ::testing::Test
        {
        protected:
            GradientManager gradientManager{ 256 };
            StyleManager    styleManager{ gradientManager };
            StyleRef        style{ styleManager.Register(Style{}) };
            ElementStorage  storage{ styleManager };
            std::vector<ID> asked;   // the elements whose handlers saw the event, in order

            static ID Id(uint64_t value) { return ID{ .value{ .integer = value } }; }

            // A handler that notes it was asked and takes the event when `takes`.
            EventHandler Noting(bool takes)
            {
                return [this, takes](ElementEvent&& event) { asked.push_back(event.id); return takes; };
            }

            // root (10) > child (11) > leaf (12), the leaf without a handler.
            void Build(EventHandler root, EventHandler child)
            {
                ASSERT_EQ(storage.BeginConstruction(), ElementStorageResult::Success);
                ASSERT_NE(storage.Add(Element{ .id = Id(10), .eventHandler = std::move(root), .styleRef = style }).ref, ElementRef::Invalid());
                ASSERT_EQ(storage.BeginChildren(), ElementStorageResult::Success);
                ASSERT_NE(storage.Add(Element{ .id = Id(11), .eventHandler = std::move(child), .styleRef = style }).ref, ElementRef::Invalid());
                ASSERT_EQ(storage.BeginChildren(), ElementStorageResult::Success);
                ASSERT_NE(storage.Add(Element{ .id = Id(12), .styleRef = style }).ref, ElementRef::Invalid());
                ASSERT_EQ(storage.EndChildren(), ElementStorageResult::Success);
                ASSERT_EQ(storage.EndChildren(), ElementStorageResult::Success);
                ASSERT_EQ(storage.EndConstruction(), ElementStorageResult::Success);
            }
        };

        TEST_F(ElementChainDispatch, GoesUpUntilAnElementTakesIt)
        {
            Build(Noting(true), Noting(false));
            InputState state{};
            EXPECT_EQ(DispatchToElementChain(storage, Id(12), EventType::FileDrop, state), Id(10));
            EXPECT_EQ(asked, (std::vector<ID>{ Id(11), Id(10) }));
        }

        TEST_F(ElementChainDispatch, StopsAtTheFirstThatTakesIt)
        {
            Build(Noting(true), Noting(true));
            InputState state{};
            EXPECT_EQ(DispatchToElementChain(storage, Id(12), EventType::FileDragOver, state), Id(11));
            EXPECT_EQ(asked, (std::vector<ID>{ Id(11) }));
        }

        TEST_F(ElementChainDispatch, InvalidWhenNoneTakesItOrTheElementIsGone)
        {
            Build(Noting(false), Noting(false));
            InputState state{};
            EXPECT_EQ(DispatchToElementChain(storage, Id(12), EventType::Drop, state), ID::Invalid());
            EXPECT_EQ(DispatchToElementChain(storage, Id(99), EventType::Drop, state), ID::Invalid());
            EXPECT_EQ(DispatchToElementChain(storage, ID::Invalid(), EventType::Drop, state), ID::Invalid());
        }

        TEST_F(ElementChainDispatch, EachHandlerGetsTheEventsTypeAndState)
        {
            InputState seen{};
            EventType  type = EventType::None;
            Build([&](ElementEvent&& event) { seen = event.state; type = event.type; return true; }, nullptr);
            InputState state{};
            state.screenPos = int2{ 30, 40 };
            DispatchToElementChain(storage, Id(12), EventType::FileDragOver, state);
            EXPECT_EQ(type, EventType::FileDragOver);
            EXPECT_EQ(seen.screenPos.x, 30);
            EXPECT_EQ(seen.screenPos.y, 40);
        }
    }
} // namespace tachyon
