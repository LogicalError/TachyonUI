// Tests for the per-subtree UI cache (BeginCached/EndCached).
//
// A clean scope is served from the cache without running its build body.
// Invalidate(), signature changes, size changes and in-scope interaction force
// a rebuild; unrelated interaction leaves the cache intact.

#include <gtest/gtest.h>

#include "gpu/allocation_count.h"
#include "headless_gui_app.h"

#include <gui_core/gui_id.h>
#include <gui_core/gui_base_types.h>
#include <gui_core/layout/gui_constraints.h>
#include <gui_core/elements/gui_element_flags.h>
#include <gui_core/elements/gui_element_storage.h>
#include <gui_docking/gui_dock_node.h>
#include <gui_nodes/gui_nodes.h>
#include <gui_docking/gui_docking.h>

#include <optional>

namespace tachyon
{
    using GUITest::HeadlessGUIApp;

    namespace
    {
        class UICacheTest : public ::testing::Test
        {
        protected:
            HeadlessGUIApp app;
            docking::Context dockingContext;
            nodes::Context nodesContext;
            ID scopeID, btnA, btnB, outsideID;
            int bodyRuns = 0;

            void SetUp() override
            {
                ASSERT_TRUE(app.Initialize());
                docking::Install(app, dockingContext);
                scopeID   = app.idManager.CreateStaticID();
                btnA      = app.idManager.CreateStaticID();
                btnB      = app.idManager.CreateStaticID();
                outsideID = app.idManager.CreateStaticID();
                app.InjectMouseMove({ 1900, 1000 }); // park cursor on empty area
            }
            void TearDown() override { app.Cleanup(); }

            // A sibling button (outside the scope) + a cached scope with two
            // buttons. The container is fixed-size so children are hittable.
            void RunFrame(uint64_t signature = 0, int height = 300)
            {
                app.Frame([&] {
                    app.BeginRootWindow();
                    app.Button(outsideID, "Out", [] {});
                    if (app.BeginCached(scopeID, app.theme.emptyVertStyleRef, signature,
                                        tachyon::LayoutOverride{}.Width(400).Height(CssPx(height))))
                    {
                        bodyRuns++;
                        app.Button(btnA, "A", [] {});
                        app.Button(btnB, "B", [] {});
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            }
        };

        // A clean frame doesn't rebuild the content into main storage: the placeholder
        // container stays, its children are absent. The pixels are blitted in OnRender
        // (GPU-only, not checked headless).
        TEST_F(UICacheTest, RetainedCacheSkipsContentConstructionOnCleanFrame)
        {
            app.SetDrawCacheEnabled(true);

            RunFrame(); // frame 1: miss -> body runs, content built into main storage
            EXPECT_EQ(bodyRuns, 1);
            EXPECT_TRUE(app.HasElement(btnA));
            EXPECT_TRUE(app.HasElement(btnB));

            RunFrame(); // frame 2: hit -> body skipped AND content NOT rebuilt
            EXPECT_EQ(bodyRuns, 1);
            EXPECT_FALSE(app.HasElement(btnA)); // content absent - never traversed
            EXPECT_FALSE(app.HasElement(btnB));
            EXPECT_TRUE(app.HasElement(scopeID)); // container placeholder remains

            RunFrame(); // frame 3: still clean
            EXPECT_EQ(bodyRuns, 1);
            EXPECT_FALSE(app.HasElement(btnA));
        }

        // The panel under the cursor rebuilds so its content is live for input; when
        // the cursor leaves it goes clean again (content absent, no rebuilds).
        TEST_F(UICacheTest, RetainedCacheWakesUnderCursorSleepsWhenLeft)
        {
            app.SetDrawCacheEnabled(true);

            RunFrame(); // miss -> content built
            const int2 aCenter = app.CenterOf(btnA);
            RunFrame(); // hit -> content absent (clean)
            EXPECT_FALSE(app.HasElement(btnA));

            // Cursor enters the panel -> it wakes (rebuilds) so content is hit-testable.
            app.InjectMouseMove(aCenter);
            RunFrame(); // clean frame; cursor-inside invalidates the scope
            RunFrame(); // rebuilt -> content live
            EXPECT_TRUE(app.HasElement(btnA));
            const int hoveredRuns = bodyRuns;
            RunFrame(); // stays live while cursor inside (rebuilds each frame)
            EXPECT_GT(bodyRuns, hoveredRuns);
            EXPECT_TRUE(app.HasElement(btnA));

            // Cursor leaves -> the panel settles back to clean (content absent).
            app.InjectMouseMove({ 1900, 1000 });
            for (int i = 0; i < 5; i++) RunFrame();
            const int settledRuns = bodyRuns;
            RunFrame();
            EXPECT_EQ(bodyRuns, settledRuns); // no more rebuilds - clean again
            EXPECT_FALSE(app.HasElement(btnA)); // content absent
        }

        // A hovered cached panel is rebuilt and recorded again each frame. Recording what's in it
        // (its elements, scroll containers and text editors) reuses the last frame's storage: a
        // panel twice as big costs no more allocations a frame.
        TEST_F(UICacheTest, RecordingAHoveredPanelAllocatesNothingPerElement)
        {
            if (!AllocationCount::ScopedAllocationCount::Supported())
                GTEST_SKIP() << "allocations are counted in Debug builds with MSVC's CRT";
            app.SetDrawCacheEnabled(true);
            const auto allocationsAHoveredFrame = [&](int rows) {
                const auto frame = [&] {
                    app.Frame([&] {
                        app.BeginRootWindow();
                        if (app.BeginCached(scopeID, app.theme.emptyVertStyleRef, uint64_t(rows),
                                            tachyon::LayoutOverride{}.Width(400).Height(600)))
                        {
                            app.Button(btnA, "A", [] {});
                            for (int i = 0; i < rows; ++i)
                                app.Text("row");
                        }
                        app.EndCached();
                        app.EndRootWindow();
                    });
                };
                frame();
                app.InjectMouseMove(app.CenterOf(btnA));
                for (int i = 0; i < 8; ++i)   // hovered: rebuilt each frame, storage warmed up
                    frame();
                AllocationCount::ScopedAllocationCount count;
                frame();
                return count.Count();
            };
            const uint64_t small = allocationsAHoveredFrame(200);
            const uint64_t large = allocationsAHoveredFrame(400);
            EXPECT_EQ(large, small) << "allocations that grow with the panel's elements";
        }

        // A disabled control in a cached panel: the pointer on it keeps the panel live, as on
        // an enabled one, so its tooltip (saying why it's disabled) shows after the usual wait.
        TEST_F(UICacheTest, ADisabledControlInACachedPanelShowsItsTooltip)
        {
            app.SetDrawCacheEnabled(true);
            const ID disabledID = app.idManager.CreateStaticID();
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    if (app.BeginCached(scopeID, app.theme.emptyVertStyleRef, 0, tachyon::LayoutOverride{}.Width(400).Height(300)))
                    {
                        app.BeginDisabled();
                        app.Button(disabledID, "Publish", [] {});
                        app.SetDisabledTooltip("Publish to asset store", "Sign in to enable publishing");
                        app.EndDisabled();
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };
            frame();
            const int2 at = app.CenterOf(disabledID);
            frame();
            ASSERT_FALSE(app.HasElement(disabledID)) << "test setup: the panel is clean";

            app.InjectMouseMove(at);
            bool shown = false;
            for (int i = 0; i < 12 && !shown; ++i)
            {
                app.AdvanceTime(100);
                frame();
                shown = app.FindByText("Publish to asset store") != ID::Invalid();
            }
            EXPECT_TRUE(shown) << "the tooltip, without passing over another first";
        }

        // The pointer resting on a control in a cached panel: the frame its tooltip's wait ends
        // in has no input, only the time, and still builds the control, which asks for it.
        TEST_F(UICacheTest, ATooltipShowsWhenItsWaitEndsWithThePointerStill)
        {
            app.SetDrawCacheEnabled(true);
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    if (app.BeginCached(scopeID, app.theme.emptyVertStyleRef, 0, tachyon::LayoutOverride{}.Width(400).Height(300)))
                    {
                        app.Button(btnA, "A", [] {});
                        app.SetTooltip(btnA, "A's tooltip");
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };
            frame();
            app.InjectMouseMove(app.CenterOf(btnA));
            for (int i = 0; i < 4; ++i) frame();   // the pointer comes to rest
            ASSERT_EQ(app.FindByText("A's tooltip"), ID::Invalid()) << "test setup: still waiting";
            // Then only the time passes, a frame when the wait is over.
            app.AdvanceTime(int(app.tooltipManager.delaySeconds * 1000.0f) + 20);
            frame();
            EXPECT_NE(app.FindByText("A's tooltip"), ID::Invalid()) << "shown in the frame its wait ends";
        }

        // A node view centers its nodes with last frame's canvas size. When the canvas
        // changes size on a frame its cached panel rebuilds anyway (here: a taller header
        // and a new signature), the panel must rebuild once more, or it keeps showing the
        // nodes centered for the old size until something else rebuilds it.
        TEST_F(UICacheTest, ANodeViewRebuildsItsCachedPanelWhenItsCanvasResizes)
        {
            app.SetDrawCacheEnabled(true);
            app.runPostLayoutCallbacks = true;   // the view learns its canvas size there
            nodes::NodeView view;
            nodes::NodeModel node{};
            node.stableID = app.idManager.CreateStaticID();
            node.title    = "A";
            node.pos      = { 40, 40 };
            view.nodes.push_back(std::move(node));
            const ID headerID = app.idManager.CreateStaticID();
            uint64_t signature = 0;
            int headerHeight = 20;
            auto frame = [&] {
                // Laid out as a docked panel: the canvas fills what the header leaves.
                app.Frame([&] {
                    app.BeginRootWindow({ 1920, 1080 }, ElementFlags::None, app.theme.mainWindowStyleRef);
                    if (app.BeginCached(scopeID, docking::GetStyles(app, dockingContext).dockContentStyleRef, signature,
                                        tachyon::LayoutOverride{}.Width(600).Height(400)))
                    {
                        bodyRuns++;
                        app.BeginVertical(headerID, LayoutOverride{}.Height(CssPx(headerHeight)).NoGrow().NoShrink());
                        app.EndVertical();
                        nodes::RenderNodeView(app, nodesContext, view);
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };

            for (int i = 0; i < 4; ++i)
                frame();
            const int settled = bodyRuns;
            frame();
            ASSERT_EQ(bodyRuns, settled) << "test setup: the panel is served from the cache";

            const int2 before = view.lastInnerSize;
            signature = 1;
            headerHeight = 80;
            frame();
            ASSERT_GT(before.y, 0) << "test setup: the canvas has a size";
            ASSERT_NE(view.lastInnerSize.y, before.y) << "test setup: the canvas got shorter";
            ASSERT_EQ(bodyRuns, settled + 1) << "test setup: the new signature rebuilds it";
            frame();
            EXPECT_EQ(bodyRuns, settled + 2) << "rebuilt with the nodes centered for the new size";
            frame();
            EXPECT_EQ(bodyRuns, settled + 2) << "then served from the cache again";
        }

        // A scrollable scope keeps its scroll handle alive across clean frames (so the
        // offset persists), and a scroll change forces a rebuild.
        TEST_F(UICacheTest, RetainedCacheKeepsScrollHandleAndRebuildsOnScroll)
        {
            app.SetDrawCacheEnabled(true);
            const ID btnC = app.idManager.CreateStaticID();
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    // Inner 100px, content 3x80px -> overflows -> gets a scroll handle.
                    if (app.BeginCached(scopeID, app.theme.emptyVertStyleRef, 0,
                                        tachyon::LayoutOverride{}.Width(200).Height(100)))
                    {
                        bodyRuns++;
                        app.Button(btnA, "A", [] {}, tachyon::LayoutOverride{}.Height(80));
                        app.Button(btnB, "B", [] {}, tachyon::LayoutOverride{}.Height(80));
                        app.Button(btnC, "C", [] {}, tachyon::LayoutOverride{}.Height(80));
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };

            frame(); // miss -> content built; container gets a scroll handle
            auto& sm = app.guiStateManager.GetScrollManagement();
            ASSERT_TRUE(sm.IsScrollOffsetHandleValid(sm.GetScrollOffsetHandle(scopeID)));

            frame(); // hit -> content absent, but the scroll handle is kept alive
            EXPECT_EQ(bodyRuns, 1);
            EXPECT_FALSE(app.HasElement(btnA));
            EXPECT_TRUE(sm.IsScrollOffsetHandleValid(sm.GetScrollOffsetHandle(scopeID)));

            // A scroll change rebuilds the (clean) panel so it re-emits at the new offset.
            sm.SetScrollOffset(sm.GetScrollOffsetHandle(scopeID), int2{ 0, 30 });
            frame();
            EXPECT_EQ(bodyRuns, 2);
        }

        // Keys are routed to the focused element by ID, so a clean scope (content absent)
        // would drop them. A pending key event must rebuild the scope holding focus.
        TEST_F(UICacheTest, KeyboardReachesFocusedControlInCleanCachedScope)
        {
            app.SetDrawCacheEnabled(true);
            int clicks = 0;
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    if (app.BeginCached(scopeID, app.theme.emptyVertStyleRef, 0,
                                        tachyon::LayoutOverride{}.Width(400).Height(300)))
                    {
                        bodyRuns++;
                        app.Button(btnA, "A", [&] { clicks++; });
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };

            frame();
            const int2 center = app.CenterOf(btnA);
            app.InjectMouseMove(center); // wake the panel so the button is live
            frame(); frame();
            app.ClickAt(center);         // focuses the button
            frame(); frame();
            app.InjectMouseMove({ 1900, 1000 });
            for (int i = 0; i < 6; i++) frame(); // settle to clean
            ASSERT_FALSE(app.HasElement(btnA));

            const int before = clicks;
            app.InjectKey(tachyon::KeyCode::Return);
            frame(); // key dispatched to the (rebuilt) focused button
            frame(); // the activation is observed here, so the scope must rebuild again
            EXPECT_EQ(clicks, before + 1) << "Enter must activate the focused button even though its panel was clean";
        }

        // The tab chain is built from construction, so a Tab press needs every scope built.
        TEST_F(UICacheTest, TabKeyRebuildsCleanScopes)
        {
            app.SetDrawCacheEnabled(true);
            for (int i = 0; i < 6; i++) RunFrame();
            const int settled = bodyRuns;
            RunFrame();
            ASSERT_EQ(bodyRuns, settled) << "precondition: scope is clean";

            app.InjectKey(tachyon::KeyCode::Tab);
            RunFrame();
            EXPECT_EQ(bodyRuns, settled + 1);
        }

        TEST_F(UICacheTest, InvalidateForcesRebuild)
        {
            RunFrame();
            RunFrame();
            EXPECT_EQ(bodyRuns, 1); // cached

            app.Invalidate(scopeID);
            RunFrame();
            EXPECT_EQ(bodyRuns, 2); // rebuilt

            RunFrame();
            EXPECT_EQ(bodyRuns, 2); // cached again
        }

        TEST_F(UICacheTest, SignatureChangeForcesRebuild)
        {
            RunFrame(7);
            RunFrame(7);
            EXPECT_EQ(bodyRuns, 1);

            RunFrame(8); // signature changed -> rebuild
            EXPECT_EQ(bodyRuns, 2);

            RunFrame(8); // stable again -> cached
            EXPECT_EQ(bodyRuns, 2);
        }

        TEST_F(UICacheTest, SizeChangeForcesRebuild)
        {
            RunFrame(0, 300);
            RunFrame(0, 300);
            EXPECT_EQ(bodyRuns, 1); // cached

            // The size change is detected at PostLayout, so this frame is still a
            // hit; the rebuild lands next frame (matches virtual-table latency).
            RunFrame(0, 350);
            EXPECT_EQ(bodyRuns, 1);
            RunFrame(0, 350);
            EXPECT_EQ(bodyRuns, 2);
        }

        TEST_F(UICacheTest, HoverOutsideScopeKeepsCache)
        {
            RunFrame();
            RunFrame();
            EXPECT_EQ(bodyRuns, 1);

            app.InjectMouseMove(app.CenterOf(outsideID)); // hover a sibling outside the scope

            RunFrame();
            RunFrame();
            EXPECT_EQ(bodyRuns, 1); // cache unaffected by out-of-scope interaction
        }

        // A cached button's content is absent while clean. Moving the cursor over the
        // panel wakes it; once live, hit-testing routes to the button and its handler fires.
        TEST_F(UICacheTest, WokenButtonIsClickable)
        {
            int clicks = 0;
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    if (app.BeginCached(scopeID, app.theme.emptyVertStyleRef, 0,
                                        tachyon::LayoutOverride{}.Width(400).Height(300)))
                    {
                        bodyRuns++;
                        app.Button(btnA, "A", [&] { clicks++; });
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };

            frame(); // miss -> button present
            const int2 c = app.CenterOf(btnA);
            frame(); // hit -> button absent (clean)
            EXPECT_FALSE(app.HasElement(btnA));

            app.InjectMouseMove(c); // cursor over the panel -> wakes it
            frame(); frame();       // rebuilt -> button live
            EXPECT_TRUE(app.HasElement(btnA));

            app.InjectMouseDown(c);
            frame();
            app.InjectMouseUp(c);
            frame();
            EXPECT_EQ(clicks, 1); // the live button's handler fired
        }

        // Nested scopes: invalidating the inner scope must also rebuild the outer
        // (an outer hit replays inner content wholesale, so it must go stale too).
        TEST_F(UICacheTest, NestedInnerInvalidatePropagatesToOuter)
        {
            const ID outerID = app.idManager.CreateStaticID();
            const ID innerID = app.idManager.CreateStaticID();
            int outerRuns = 0, innerRuns = 0;

            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    if (app.BeginCached(outerID, app.theme.emptyVertStyleRef, 0,
                                        tachyon::LayoutOverride{}.Width(400).Height(300)))
                    {
                        outerRuns++;
                        if (app.BeginCached(innerID, app.theme.emptyVertStyleRef, 0,
                                            tachyon::LayoutOverride{}.Width(200).Height(100)))
                        {
                            innerRuns++;
                            app.Button(btnA, "A", [] {});
                        }
                        app.EndCached();
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };

            frame(); // both miss
            frame(); // outer hit -> inner content replayed, inner body not run
            EXPECT_EQ(outerRuns, 1);
            EXPECT_EQ(innerRuns, 1);

            app.Invalidate(innerID); // must propagate up to outer
            frame();
            EXPECT_EQ(outerRuns, 2);
            EXPECT_EQ(innerRuns, 2);
        }

        // Two sibling scopes are independent: invalidating one leaves the other cached.
        TEST_F(UICacheTest, IndependentScopesDoNotCrossInvalidate)
        {
            const ID s1 = app.idManager.CreateStaticID();
            const ID s2 = app.idManager.CreateStaticID();
            int r1 = 0, r2 = 0;

            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    if (app.BeginCached(s1, app.theme.emptyVertStyleRef, 0,
                                        tachyon::LayoutOverride{}.Width(400).Height(150)))
                    { r1++; app.Button(btnA, "A", [] {}); }
                    app.EndCached();
                    if (app.BeginCached(s2, app.theme.emptyVertStyleRef, 0,
                                        tachyon::LayoutOverride{}.Width(400).Height(150)))
                    { r2++; app.Button(btnB, "B", [] {}); }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };

            frame();
            frame();
            EXPECT_EQ(r1, 1);
            EXPECT_EQ(r2, 1);

            app.Invalidate(s1);
            frame();
            EXPECT_EQ(r1, 2); // rebuilt
            EXPECT_EQ(r2, 1); // untouched

            app.Invalidate(s2);
            frame();
            EXPECT_EQ(r1, 2); // untouched
            EXPECT_EQ(r2, 2); // rebuilt
        }

        // A static, unchanging scope must build exactly once over many frames.
        TEST_F(UICacheTest, StableAcrossManyFrames)
        {
            for (int i = 0; i < 25; i++)
                RunFrame();
            EXPECT_EQ(bodyRuns, 1);
        }

        // Scrolling a cached scope must rebuild it (virtual content re-emits rows);
        // a wheel/drag scroll isn't an interaction-state change, so this is covered
        // by the scroll snapshot rather than the hover/active checks.
        TEST_F(UICacheTest, ScrollChangeRebuilds)
        {
            const ID btnC = app.idManager.CreateStaticID();
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    // Container 100px tall, content 240px -> overflows -> it scrolls.
                    if (app.BeginCached(scopeID, app.theme.emptyVertStyleRef, 0,
                                        tachyon::LayoutOverride{}.Width(200).Height(100)))
                    {
                        bodyRuns++;
                        app.Button(btnA, "A", [] {}, tachyon::LayoutOverride{}.Height(80));
                        app.Button(btnB, "B", [] {}, tachyon::LayoutOverride{}.Height(80));
                        app.Button(btnC, "C", [] {}, tachyon::LayoutOverride{}.Height(80));
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };

            frame(); // miss; container gets a scroll handle (content overflows)
            frame(); // hit
            EXPECT_EQ(bodyRuns, 1);

            auto& sm = app.guiStateManager.GetScrollManagement();
            const ScrollOffsetHandle h = sm.GetScrollOffsetHandle(scopeID); // container id == scopeID
            ASSERT_TRUE(sm.IsScrollOffsetHandleValid(h));
            sm.SetScrollOffset(h, int2{ 0, 30 });

            frame(); // scroll changed -> rebuild
            EXPECT_EQ(bodyRuns, 2);
            frame(); // stable again -> cached
            EXPECT_EQ(bodyRuns, 2);
        }

        // A real mouse wheel over a clean cached scope scrolls it and rebuilds it,
        // even though its content wasn't built on the frames before the wheel.
        TEST_F(UICacheTest, MouseWheelOverCachedScopeScrollsAndRebuilds)
        {
            const ID btnC = app.idManager.CreateStaticID();
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    if (app.BeginCached(scopeID, app.theme.emptyVertStyleRef, 0,
                                        tachyon::LayoutOverride{}.Width(200).Height(100)))
                    {
                        bodyRuns++;
                        app.Button(btnA, "A", [] {}, tachyon::LayoutOverride{}.Height(80));
                        app.Button(btnB, "B", [] {}, tachyon::LayoutOverride{}.Height(80));
                        app.Button(btnC, "C", [] {}, tachyon::LayoutOverride{}.Height(80));
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };
            frame();
            frame();
            ASSERT_EQ(bodyRuns, 1) << "clean and cached before the wheel";

            const IntRect scope = app.GetElementRect(scopeID);
            app.InjectMouseScroll({ scope.x + scope.w / 2, scope.y + scope.h / 2 }, { 0, -1 });   // toward the end
            frame();
            frame();

            auto& sm = app.guiStateManager.GetScrollManagement();
            EXPECT_NE(sm.GetScrollOffset(sm.GetScrollOffsetHandle(scopeID)).y, 0) << "the wheel scrolled it";
            EXPECT_GE(bodyRuns, 2) << "and it was rebuilt at the new offset";
        }

        // A scope that uses AddPostLayout (deferred size measurement) must rebuild
        // for a couple frames after first appearing so it settles to the correct
        // content (frame 1 is built before the measured size exists) before caching.
        TEST_F(UICacheTest, DeferredMeasurementScopeWarmsUp)
        {
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    if (app.BeginCached(scopeID, app.theme.emptyVertStyleRef, 0,
                                        tachyon::LayoutOverride{}.Width(400).Height(300)))
                    {
                        bodyRuns++;
                        tachyon::Element e{};
                        e.id       = btnA;
                        e.styleRef = app.theme.collectionStyleRef;
                        const tachyon::ElementRef ref = app.RegisterElement(std::move(e), {});
                        (void)app.elementStorage.AddPostLayout(ref, [](tachyon::PostLayoutContext&) {});
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };

            frame(); // miss (build 1) - first capture
            frame(); // warmup -> miss (build 2)
            frame(); // settled -> hit
            frame(); // hit
            EXPECT_EQ(bodyRuns, 2); // built twice (warmup), then served from cache
        }

        // A focused text field's scope rebuilds every frame so its editable-text
        // registration re-runs, even with the cursor elsewhere (focus is keyboard-sticky).
        TEST_F(UICacheTest, FocusedTextEditorRebuildsEvenWithoutCursor)
        {
            std::string text = "hi";
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    if (app.BeginCached(scopeID, app.theme.emptyVertStyleRef, 0,
                                        tachyon::LayoutOverride{}.Width(400).Height(300)))
                    {
                        bodyRuns++;
                        app.Field(btnA, text); // editable text field
                    }
                    app.EndCached();
                    app.EndRootWindow();
                });
            };

            frame(); // miss -> field present
            const int2 c = app.CenterOf(btnA);
            frame(); // hit -> field absent (clean)

            app.InjectMouseMove(c); frame(); frame(); // wake -> field live
            app.ClickAt(c);                           // focus the field
            frame();

            // Move the cursor away: no longer cursor-inside, but the field stays
            // focused, so the scope must keep rebuilding for live editing.
            app.InjectMouseMove({ 1900, 1000 });
            frame();
            const int beforeFocus = bodyRuns;
            frame(); frame();
            EXPECT_GE(bodyRuns, beforeFocus + 2);
        }

        // A docking panel's cacheSignature versions its cache in the real
        // BeginDockingContainer path: cached while constant, rebuilt on change.
        TEST(UICacheDockingTest, PanelCacheVersioningInDockingContext)
        {
            HeadlessGUIApp app;
            docking::Context dockingContext;
            ASSERT_TRUE(app.Initialize());
            docking::Install(app, dockingContext);
            app.InjectMouseMove({ 1900, 1000 });

            tachyon::docking::DockingLayout layout;
            const tachyon::ID containerID = app.idManager.CreateStaticID();
            int draws = 0;
            uint64_t sig = 1;
            const tachyon::ID panel = docking::CreatePanel(app, dockingContext, layout.panels, "P", IconID::Invalid, [&] {
                draws++;
                app.Button(app.idManager.AllocateDynamicID("cell"), "x", [] {});
            });
            layout.panels[panel].cacheSignature = [&] { return sig; };
            layout.root = docking::MakeLeaf({ panel });

            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    docking::BeginDockingContainer(app, dockingContext, containerID, &layout, tachyon::LayoutOverride{}.Size(800, 600));
                    docking::EndDockingContainer(app, dockingContext);
                    app.EndRootWindow();
                });
            };

            frame(); EXPECT_EQ(draws, 1); // miss
            frame(); EXPECT_EQ(draws, 1); // hit
            frame(); EXPECT_EQ(draws, 1); // hit

            sig = 2;                      // panel data changed
            frame(); EXPECT_EQ(draws, 2); // rebuilt
            frame(); EXPECT_EQ(draws, 2); // cached again
            docking::Cleanup(app, dockingContext);
            app.Cleanup();
        }

        // Panels are cached by default: a panel with no cacheSignature is still
        // served from cache after the first build.
        TEST(UICacheDockingTest, DefaultCachesWithoutSignature)
        {
            HeadlessGUIApp app;
            docking::Context dockingContext;
            ASSERT_TRUE(app.Initialize());
            docking::Install(app, dockingContext);
            app.InjectMouseMove({ 1900, 1000 });

            tachyon::docking::DockingLayout layout;
            const tachyon::ID containerID = app.idManager.CreateStaticID();
            int draws = 0;
            const tachyon::ID panel = docking::CreatePanel(app, dockingContext, layout.panels, "P", IconID::Invalid, [&] { draws++; });
            layout.root = docking::MakeLeaf({ panel });

            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    docking::BeginDockingContainer(app, dockingContext, containerID, &layout, tachyon::LayoutOverride{}.Size(800, 600));
                    docking::EndDockingContainer(app, dockingContext);
                    app.EndRootWindow();
                });
            };

            frame(); frame(); frame();
            EXPECT_EQ(draws, 1); // cached by default after the first build
            docking::Cleanup(app, dockingContext);
            app.Cleanup();
        }

        // A panel opts out by returning std::nullopt from cacheSignature and then
        // rebuilds every frame (as the profiler does to stay live).
        TEST(UICacheDockingTest, OptedOutPanelRebuildsEachFrame)
        {
            HeadlessGUIApp app;
            docking::Context dockingContext;
            ASSERT_TRUE(app.Initialize());
            docking::Install(app, dockingContext);
            app.InjectMouseMove({ 1900, 1000 });

            tachyon::docking::DockingLayout layout;
            const tachyon::ID containerID = app.idManager.CreateStaticID();
            int draws = 0;
            const tachyon::ID panel = docking::CreatePanel(app, dockingContext, layout.panels, "P", IconID::Invalid, [&] { draws++; });
            layout.panels[panel].cacheSignature = [] { return std::optional<uint64_t>{}; }; // opt out
            layout.root = docking::MakeLeaf({ panel });

            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    docking::BeginDockingContainer(app, dockingContext, containerID, &layout, tachyon::LayoutOverride{}.Size(800, 600));
                    docking::EndDockingContainer(app, dockingContext);
                    app.EndRootWindow();
                });
            };

            frame(); frame(); frame();
            EXPECT_EQ(draws, 3); // opted out -> rebuilds every frame
            docking::Cleanup(app, dockingContext);
            app.Cleanup();
        }

        // InvalidatePanel(panelId) forces a cached panel to rebuild next frame.
        TEST(UICacheDockingTest, InvalidatePanelByIdRebuilds)
        {
            HeadlessGUIApp app;
            docking::Context dockingContext;
            ASSERT_TRUE(app.Initialize());
            docking::Install(app, dockingContext);
            app.InjectMouseMove({ 1900, 1000 });

            tachyon::docking::DockingLayout layout;
            const tachyon::ID containerID = app.idManager.CreateStaticID();
            int draws = 0;
            const tachyon::ID panel = docking::CreatePanel(app, dockingContext, layout.panels, "P", IconID::Invalid, [&] { draws++; });
            layout.root = docking::MakeLeaf({ panel });

            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    docking::BeginDockingContainer(app, dockingContext, containerID, &layout, tachyon::LayoutOverride{}.Size(800, 600));
                    docking::EndDockingContainer(app, dockingContext);
                    app.EndRootWindow();
                });
            };

            frame(); frame();
            EXPECT_EQ(draws, 1);        // cached by default
            docking::InvalidatePanel(app, dockingContext, panel); // data changed -> force a rebuild
            frame();
            EXPECT_EQ(draws, 2);        // rebuilt
            frame();
            EXPECT_EQ(draws, 2);        // cached again
            docking::Cleanup(app, dockingContext);
            app.Cleanup();
        }

        // Two panels side by side, a button in each, and what each one's onChanged saw.
        class PanelChangedTest : public ::testing::Test
        {
        protected:
            HeadlessGUIApp          app;
            docking::Context dockingContext;
            nodes::Context nodesContext;
            tachyon::docking::DockingLayout  layout;
            tachyon::ID             containerID{}, left{}, right{}, leftButton{}, rightButton{}, field{};
            int                     leftChanged = 0, rightChanged = 0, rightDraws = 0;
            int                     shared = 0;   // what both panels show
            std::string             text;
            // Where the buttons and the field are, from the first frame, which builds them: a
            // frame served from the cache has the panel's container alone.
            tachyon::int2           leftAt{}, rightAt{}, fieldAt{};

            void SetUp() override
            {
                ASSERT_TRUE(app.Initialize());
                docking::Install(app, dockingContext);
                app.SetDrawCacheEnabled(true);   // as an app runs: cached panels drawn from their copies
                app.InjectMouseMove({ 1900, 1000 });
                containerID = app.idManager.CreateStaticID();
                leftButton  = app.idManager.CreateStaticID();
                rightButton = app.idManager.CreateStaticID();
                field       = app.idManager.CreateStaticID();
                left = docking::CreatePanel(app, dockingContext, layout.panels, "Left", IconID::Invalid, [this] {
                    app.Button(leftButton, std::to_string(shared), [this] { ++shared; });
                    app.Field(field, text);
                });
                right = docking::CreatePanel(app, dockingContext, layout.panels, "Right", IconID::Invalid, [this] {
                    ++rightDraws;
                    app.Button(rightButton, std::to_string(shared), [] {});
                });
                layout.panels[left].onChanged  = [this] { ++leftChanged; };
                layout.panels[right].onChanged = [this] { ++rightChanged; };
                layout.root = docking::MakeSplit(tachyon::docking::DockSplitMode::LeftPinned, 400, docking::MakeLeaf({ left }), docking::MakeLeaf({ right }));
            }
            void TearDown() override { app.Cleanup(); }

            void Frame()
            {
                app.Frame([&] {
                    app.BeginRootWindow();
                    docking::BeginDockingContainer(app, dockingContext, containerID, &layout, tachyon::LayoutOverride{}.Size(800, 600));
                    docking::EndDockingContainer(app, dockingContext);
                    app.EndRootWindow();
                });
            }
            void Frames() { Frame(); Frame(); Frame(); }
            // A click, the pointer moved there a frame before, as a hand would: the panel under
            // it is built while it's there.
            void Click(tachyon::int2 at)
            {
                app.InjectMouseMove(at);
                Frame();
                app.ClickAt(at);
            }
            void Start()
            {
                Frame();
                leftAt  = app.CenterOf(leftButton);
                rightAt = app.CenterOf(rightButton);
                fieldAt = app.CenterOf(field);
                ASSERT_NE(leftAt, rightAt);
                Frames();
            }
        };

        // A click in one panel is reported for that panel alone; the pointer only passing over
        // the other reports nothing.
        TEST_F(PanelChangedTest, AClickInAPanelReportsThatPanelChanged)
        {
            Start();
            app.InjectMouseMove(rightAt);
            Frames();
            EXPECT_EQ(rightChanged, 0) << "hovering isn't a change";

            Click(leftAt);
            Frames();
            EXPECT_EQ(shared, 1);
            EXPECT_GE(leftChanged, 1);
            EXPECT_EQ(rightChanged, 0);
        }

        // Typing in a panel's focused field reports that panel.
        TEST_F(PanelChangedTest, TypingInAPanelReportsThatPanelChanged)
        {
            Start();
            Click(fieldAt);
            Frames();
            const int before = leftChanged;
            app.InjectText("abc");
            Frames();
            EXPECT_GT(leftChanged, before);
            EXPECT_EQ(rightChanged, 0);
        }

        // With onChanged invalidating the other panel, the other's cached copy catches up with
        // what the first one changed.
        TEST_F(PanelChangedTest, AnotherPanelCatchesUpThroughOnChanged)
        {
            layout.panels[left].onChanged = [this] { ++leftChanged; docking::InvalidatePanel(app, dockingContext, right); };
            Start();
            const int drawn = rightDraws;
            Frames();
            ASSERT_EQ(rightDraws, drawn) << "cached while nothing changes";

            Click(leftAt);
            Frames();
            EXPECT_EQ(shared, 1);
            EXPECT_GT(rightDraws, drawn) << "built again, showing the new value";
        }
    }
}
