// VirtualTable tests: scrolling, keyboard navigation, column drag/sort and
// tree cells. Scroll offsets are read directly from ScrollManagement.

#include <gtest/gtest.h>

#include "headless_gui_app.h"
#include "misuse_reports.h"

#include <gui_controls/gui_application.h>
#include <gui_core/state/gui_state_manager.h>
#include <gui_core/state/gui_scroll_management.h>
#include <gui_views/gui_views.h>

#include <functional>

namespace tachyon
{
    using GUITest::HeadlessGUIApp;

    namespace
    {
        // Mirrors the constant in controls_scrollbar.cpp / controls_table_internal.h.
        constexpr int32_t kScrollbarThickness = 12;

        class TableVirtualScrollTest : public ::testing::Test
        {
        protected:
            HeadlessGUIApp app;
            views::Context viewsContext;
            tachyon::ID tableID{};

            // 4 columns wider than the body so the H-scrollbar shows up.
            std::vector<tachyon::views::VirtualTableColumn> columns;

            void SetUp() override
            {
                ASSERT_TRUE(app.Initialize());
                tableID = app.idManager.CreateStaticID();

                columns.clear();
                columns.push_back({ { .header = "A", .initialWidth = 200, .minWidth = 60, .maxWidth = 400 },
                                    [this](int r) { char b[16]; std::snprintf(b, sizeof(b), "A%05d", r); views::Cell(app, viewsContext, b); } });
                columns.push_back({ { .header = "B", .initialWidth = 200, .minWidth = 60, .maxWidth = 400 },
                                    [this](int r) { char b[16]; std::snprintf(b, sizeof(b), "B%05d", r); views::Cell(app, viewsContext, b); } });
                columns.push_back({ { .header = "C", .initialWidth = 200, .minWidth = 60, .maxWidth = 400 },
                                    [this](int r) { char b[16]; std::snprintf(b, sizeof(b), "C%05d", r); views::Cell(app, viewsContext, b); } });
                columns.push_back({ { .header = "D", .initialWidth = 200, .minWidth = 60, .maxWidth = 400 },
                                    [this](int r) { char b[16]; std::snprintf(b, sizeof(b), "D%05d", r); views::Cell(app, viewsContext, b); } });
            }
            void TearDown() override { app.Cleanup(); }

            // Body container 400x300; columns total ~800 -> overflow X.
            // 200 rows x ~24 px -> overflow Y.
            void Emit(tachyon::views::TableState& state, int rowCount = 200,
                      int width = 400, int height = 300)
            {
                app.BeginRootWindow();
                std::span<tachyon::views::VirtualTableColumn> span(columns.data(), columns.size());
                views::VirtualTable(app, viewsContext, tableID, state, span, rowCount, /*rowHeight*/0,
                                 views::GetStyles(app, viewsContext).tableStyleRef,
                                 LayoutOverride{}.Size(CssPx(width), CssPx(height)));
                app.EndRootWindow();
            }

            // A panel-sized pane holding a mode bar and a 50k-row table, like the showcase's Table panel.
            tachyon::ID paneID = tachyon::ID::Invalid();
            IntRect EmitInPane(tachyon::views::TableState& state, StyleRef tableStyle, LayoutOverride&& tableLayout)
            {
                if (paneID == tachyon::ID::Invalid())
                    paneID = app.idManager.CreateStaticID();
                app.Frame([&] {
                    app.BeginRootWindow();
                    app.BeginArea(paneID, app.theme.emptyVertStyleRef, LayoutOverride{}.Size(530, 400));
                    app.Button(app.idManager.AllocateDynamicID("mode"), "Row", [] {}, LayoutOverride{}.NoGrow().NoShrink());
                    std::span<tachyon::views::VirtualTableColumn> span(columns.data(), columns.size());
                    views::VirtualTable(app, viewsContext, tableID, state, span, 50000, 0, tableStyle, std::move(tableLayout));
                    app.EndArea();
                    app.EndRootWindow();
                });
                return app.GetElementRect(tableID);
            }

            int2 SectionScroll(tachyon::views::TableState& state, int sectionIdx = 0)
            {
                auto& sm = app.guiStateManager.GetScrollManagement();
                const tachyon::ID id = state.SectionBodyID(sectionIdx);
                if (id == tachyon::ID::Invalid()) return int2{0,0};
                auto h = sm.GetScrollOffsetHandle(id);
                if (!sm.IsScrollOffsetHandleValid(h)) return int2{0,0};
                return sm.GetScrollOffset(h);
            }

            // Headless skips render, so pin internal.lastViewportH/W and the overflow flags
            // that its custom-draw would set.
            void PinViewport(tachyon::views::TableState& state,
                             bool xOverflow = true, bool yOverflow = true)
            {
                state.internal.lastViewportH = 298;
                state.internal.lastViewportW = 398;
                state.internal.anyHorzOverflow = xOverflow;
                state.internal.anyVertOverflow = yOverflow;
            }
        };

        // ---------------------------------------------------------------
        // Wheel-scrolling all the way down is idempotent: once at max,
        // more wheel input doesn't shift the offset by a row.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, WheelAtBottomDoesNotOscillate)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const auto rect = app.GetElementRect(tableID);
            const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };

            // Mash wheel-down enough ticks to reach max.
            for (int i = 0; i < 200; ++i)
            {
                app.InjectMouseMove(center);
                app.InjectMouseScroll(center, int2{ 0, -1 });
                app.Frame([&]{ Emit(state); pin(); });
            }

            const int2 atMax = SectionScroll(state);
            ASSERT_LT(atMax.y, 0) << "expected to be scrolled down to a negative offset";

            // More wheel-down at max must not bounce the offset back up by a row.
            for (int i = 0; i < 5; ++i)
            {
                app.InjectMouseMove(center);
                app.InjectMouseScroll(center, int2{ 0, -1 });
                app.Frame([&]{ Emit(state); pin(); });
                EXPECT_EQ(SectionScroll(state).y, atMax.y)
                    << "wheel-down at max must be idempotent (iteration " << i
                    << "); was " << atMax.y << ", became " << SectionScroll(state).y;
            }
        }

        // ---------------------------------------------------------------
        // A scrollbar drag writes the section body's offset; the virtualized row
        // range must follow it on the next frame, or the viewport flashes empty.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, ScrollbarJumpUpdatesRowWindowSameFrame)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const tachyon::ID sectionID = state.SectionBodyID(0);
            ASSERT_NE(sectionID, tachyon::ID::Invalid());
            ASSERT_GT(state.internal.actualRowHeight, 0);

            // Jump the section body to row 100, as a thumb drag does.
            constexpr int targetRow = 100;
            const int32_t jumpY = targetRow * state.internal.actualRowHeight;
            auto& sm = app.guiStateManager.GetScrollManagement();
            sm.SetScrollOffset(sm.GetOrCreateScrollOffsetHandle(sectionID), int2{ 0, -jumpY });

            app.Frame([&]{ Emit(state); pin(); });

            const tachyon::ID rowAtTarget = state.RowIDForIndex(targetRow);
            const tachyon::ID rowAtTop    = state.RowIDForIndex(0);
            ASSERT_NE(rowAtTarget, tachyon::ID::Invalid());

            EXPECT_TRUE(app.HasElement(rowAtTarget))
                << "row " << targetRow << " must be virtualized the same frame the "
                   "scrollbar jumped the section to it (no one-frame empty-content lag)";
            EXPECT_FALSE(app.HasElement(rowAtTop))
                << "row 0 must be outside the window after jumping to row " << targetRow;
        }

        // ---------------------------------------------------------------
        // After wheel-scrolling all the way down, the last row's bottom
        // must clear the H-scrollbar overlay (sit at least
        // kScrollbarThickness above section_inner_bottom).
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, LastRowClearsHorizontalScrollbarAtMaxScroll)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const auto rect = app.GetElementRect(tableID);
            const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };

            // Scroll past the bottom.
            for (int i = 0; i < 250; ++i)
            {
                app.InjectMouseMove(center);
                app.InjectMouseScroll(center, int2{ 0, -1 });
                app.Frame([&]{ Emit(state); pin(); });
            }

            // After scrolling to the bottom, the last dataset row is emitted.
            const tachyon::ID lastRowID = state.RowIDForIndex(state.internal.totalRowCount - 1);
            ASSERT_NE(lastRowID, tachyon::ID::Invalid());
            ASSERT_TRUE(app.HasElement(lastRowID));

            const auto lastRowRect = app.GetElementRect(lastRowID);

            const tachyon::ID sectionID = state.SectionBodyID(0);
            ASSERT_NE(sectionID, tachyon::ID::Invalid());
            auto sectionRef = app.elementStorage.FindElementRefByID(sectionID);
            ASSERT_TRUE(sectionRef.IsValid());

            const auto& sectionRect = app.elementStorage.GetElementRectUnsafe(sectionRef);
            const int32_t sectionInnerBottom = sectionRect.innerRect.y + sectionRect.innerRect.h;
            const int32_t lastRowBottom      = lastRowRect.y + lastRowRect.h;

            EXPECT_LE(lastRowBottom, sectionInnerBottom - kScrollbarThickness)
                << "last row bottom (" << lastRowBottom << ") must clear the H-scrollbar "
                << "(section inner bottom " << sectionInnerBottom
                << ", scrollbar thickness " << kScrollbarThickness << ")";
        }

        // ---------------------------------------------------------------
        // Tree-cell variant, shaped like the tree-table panel: column 0 emits a
        // TreeCell and the rest are plain Cells.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, WheelAtBottomDoesNotOscillate_TreeTable)
        {
            // Every row is depth 0, no children, no rename.
            columns.clear();
            columns.push_back({ { .header = "Name", .initialWidth = 240, .minWidth = 80, .maxWidth = 600, .locked = true },
                                [this](int r) {
                                    char b[24]; std::snprintf(b, sizeof(b), "Item%05d", r);
                                    views::TreeCell(app, viewsContext, b, /*depth*/0, /*isOpen*/nullptr,
                                                 IconID::Invalid, /*ancestorMask*/0,
                                                 /*isLastSibling*/true, /*renameBuffer*/nullptr);
                                } });
            columns.push_back({ { .header = "Size", .initialWidth = 100, .minWidth = 40, .maxWidth = 200 },
                                [this](int r) { char b[16]; std::snprintf(b, sizeof(b), "%dKB", r); views::Cell(app, viewsContext, b); } });
            columns.push_back({ { .header = "Type", .initialWidth = 120, .minWidth = 40, .maxWidth = 200 },
                                [this](int r) { views::Cell(app, viewsContext, (r % 2) ? "File" : "Folder"); } });

            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const auto rect = app.GetElementRect(tableID);
            const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };

            for (int i = 0; i < 250; ++i)
            {
                app.InjectMouseMove(center);
                app.InjectMouseScroll(center, int2{ 0, -1 });
                app.Frame([&]{ Emit(state); pin(); });
            }

            const int2 atMax = SectionScroll(state);
            ASSERT_LT(atMax.y, 0);

            // Sustained wheel-down at max - verify no oscillation across many frames.
            for (int i = 0; i < 10; ++i)
            {
                app.InjectMouseMove(center);
                app.InjectMouseScroll(center, int2{ 0, -1 });
                app.Frame([&]{ Emit(state); pin(); });
                EXPECT_EQ(SectionScroll(state).y, atMax.y)
                    << "tree-table wheel-down at max must be idempotent (iter " << i << ")";
            }
        }
        // Plain and tree cells must render at the same height, or the spacer math
        // drifts from layout and max-scroll oscillates.
        TEST_F(TableVirtualScrollTest, PlainAndTreeCellsRenderAtSameHeight)
        {
            // Plain table.
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });
            ASSERT_GT(state.internal.totalRowCount, 0);
            const int32_t plainH = app.GetElementRect(state.RowIDForIndex(0)).h;

            // Tree-cell variant.
            columns.clear();
            columns.push_back({ { .header = "Name", .initialWidth = 240, .minWidth = 80, .maxWidth = 600, .locked = true },
                                [this](int r) {
                                    char b[24]; std::snprintf(b, sizeof(b), "Item%05d", r);
                                    views::TreeCell(app, viewsContext, b, /*depth*/0, /*isOpen*/nullptr,
                                                 IconID::Invalid, /*ancestorMask*/0,
                                                 /*isLastSibling*/true, /*renameBuffer*/nullptr);
                                } });
            columns.push_back({ { .header = "Size", .initialWidth = 100, .minWidth = 40, .maxWidth = 200 },
                                [this](int r) { char b[16]; std::snprintf(b, sizeof(b), "%d", r); views::Cell(app, viewsContext, b); } });

            tachyon::views::TableState state2{};
            auto pin2 = [&]{ PinViewport(state2); };
            pin2();
            app.Frame([&]{ Emit(state2); pin2(); });
            app.Frame([&]{ Emit(state2); pin2(); });
            ASSERT_GT(state2.internal.totalRowCount, 0);
            const int32_t treeH = app.GetElementRect(state2.RowIDForIndex(0)).h;

            EXPECT_EQ(plainH, treeH)
                << "plain row " << plainH << " px vs tree row " << treeH
                << " px — mixing cell types in one table requires uniform row height";
        }

        // A table's context menu (views::TableState::contextMenu) opens on a right-click on a row, for
        // that row, and on the empty space below the rows, for none (-1).
        TEST_F(TableVirtualScrollTest, ARightClickOpensTheTablesContextMenuForTheRowUnderIt)
        {
            tachyon::views::TableState state{};
            int menuRow = -2;
            state.contextMenu = [this, &menuRow](int row) {
                menuRow = row;
                app.MenuItem("Delete", nullptr);
            };
            auto frame = [&] { app.Frame([&] { Emit(state, 3); }); };
            frame();
            frame();
            auto rightClick = [&](int2 at) {
                app.menuManager.CloseAll(app.guiStateManager);
                menuRow = -2;
                app.InjectMouseMove(at);
                frame();
                app.ClickAt(at, MouseButtons::Right);
                frame();
                frame();
            };

            const IntRect row1 = app.GetElementRect(state.RowIDForIndex(1));
            ASSERT_GT(row1.h, 0);
            rightClick({ row1.x + 20, row1.y + row1.h / 2 });
            EXPECT_EQ(menuRow, 1) << "the row under the pointer";

            const IntRect row2 = app.GetElementRect(state.RowIDForIndex(2));
            rightClick({ row2.x + 20, row2.y + row2.h + 40 });
            EXPECT_EQ(menuRow, -1) << "below the rows: no row";
        }

        // A table's command mode (views::TableState::commandMode) is the command manager's while the
        // focus is in the table: its shortcuts (Delete) work there and nowhere else.
        TEST_F(TableVirtualScrollTest, ATablesCommandModeIsOnWhileItHasTheFocus)
        {
            app.inputManager->PushGlobalHandler(app.commandManager.MakeHandler());
            const CommandMode mode = app.commandManager.RegisterMode("Table");
            int deletes = 0;
            app.commandManager.RegisterCommand(mode, KeyCode::Delete, KeyModifier::None, [&deletes] { ++deletes; }, "Delete rows");
            tachyon::views::TableState state{};
            state.commandMode = mode;
            auto frame = [&] { app.Frame([&] { Emit(state, 3); }); };
            frame();
            frame();

            app.InjectKey(KeyCode::Delete);
            frame();
            EXPECT_EQ(deletes, 0) << "not focused: not its mode";

            const IntRect row0 = app.GetElementRect(state.RowIDForIndex(0));
            app.ClickAt({ row0.x + 20, row0.y + row0.h / 2 });
            frame();
            frame();
            EXPECT_EQ(app.commandManager.GetMode(), mode);
            app.InjectKey(KeyCode::Delete);
            frame();
            EXPECT_EQ(deletes, 1);

            app.guiStateManager.Interaction().SetFocusID(ID::Invalid());
            frame();
            frame();
            EXPECT_EQ(app.commandManager.GetMode(), CommandMode::Default) << "the focus left: back to Default";
        }

        // A flat button in a cell reads as the cell's text: the cell gives the padding, so the
        // row is as tall as a plain one and the button's text sits where plain text does.
        TEST_F(TableVirtualScrollTest, AFlatButtonCellLinesUpWithPlainCells)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });
            ASSERT_GT(state.internal.totalRowCount, 0);
            const IntRect plainRow = app.GetElementRect(state.RowIDForIndex(0));
            // The first row's cells: table-cell elements on the row's line.
            int32_t plainTextY = -1;
            std::function<void(ElementRef)> findCell = [&](ElementRef ref) {
                if (!app.elementStorage.IsValidRef(ref)) return;
                const ElementRect& r = app.elementStorage.GetElementRectUnsafe(ref);
                if (app.elementStorage.GetElementUnsafe(ref).styleRef == views::GetStyles(app, viewsContext).tableCellStyleRef &&
                    r.rect.y == plainRow.y && plainTextY < 0)
                    plainTextY = r.innerRect.y - plainRow.y;
                const auto children = app.elementStorage.GetChildRange(ref);
                for (uint32_t idx = children.begin; idx < children.end; ++idx)
                    findCell(ElementRef{ ref.depth + 1, idx });
            };
            findCell(app.elementStorage.GetFirstElementRef());
            ASSERT_GE(plainTextY, 0);

            const ID buttonID = app.idManager.CreateStaticID();
            columns[0].generateCell = [this, buttonID](int r) {
                views::Cell(app, viewsContext, [this, buttonID, r]() {
                    app.Button(r == 0 ? buttonID : app.idManager.AllocateDynamicID("btn"), "Ctrl S", []() {},
                               app.theme.flatButtonStyleRef);
                });
            };
            tachyon::views::TableState state2{};
            auto pin2 = [&]{ PinViewport(state2); };
            pin2();
            app.Frame([&]{ Emit(state2); pin2(); });
            app.Frame([&]{ Emit(state2); pin2(); });
            const IntRect buttonRow = app.GetElementRect(state2.RowIDForIndex(0));
            const int32_t buttonTextY = app.elementStorage.GetElementRectUnsafe(
                app.elementStorage.FindElementRefByID(buttonID)).innerRect.y - buttonRow.y;

            EXPECT_EQ(buttonRow.h, plainRow.h) << "no extra padding from the button";
            EXPECT_EQ(buttonTextY, plainTextY) << "the button's text on the plain text's line";
        }

        // ---------------------------------------------------------------
        // The 12-px H-scrollbar pad at the bottom of the scroll range must only
        // apply when a section overflows X.
        // ---------------------------------------------------------------
        // Section body scroll range (contentH - innerH); needs a laid-out frame.
        static int32_t SectionScrollRange(GUITest::HeadlessGUIApp& app, tachyon::ID sectionID)
        {
            auto ref = app.elementStorage.FindElementRefByID(sectionID);
            if (!ref.IsValid()) return 0;
            const auto& r = app.elementStorage.GetElementRectUnsafe(ref);
            return r.contentBounds.h - r.innerRect.h;
        }

        // The V-scrollbar must not be emitted when the table fits vertically
        // (its track would capture input).
        TEST_F(TableVirtualScrollTest, VScrollbarOnlyEmittedWhenContentOverflowsY)
        {
            // No-Y-overflow: pin yOverflow=false. Bar must NOT exist.
            tachyon::views::TableState stateA{};
            auto pinA = [&]{ PinViewport(stateA, /*xOverflow*/true, /*yOverflow*/false); };
            pinA();
            app.Frame([&]{ Emit(stateA); pinA(); });
            app.Frame([&]{ Emit(stateA); pinA(); });
            EXPECT_FALSE(app.HasElement(stateA.internal.vertScrollbarID))
                << "V-scrollbar must not be emitted when content fits vertically";

            // Y-overflow: pin yOverflow=true. Bar must exist.
            tachyon::views::TableState stateB{};
            auto pinB = [&]{ PinViewport(stateB, /*xOverflow*/true, /*yOverflow*/true); };
            pinB();
            app.Frame([&]{ Emit(stateB); pinB(); });
            app.Frame([&]{ Emit(stateB); pinB(); });
            EXPECT_TRUE(app.HasElement(stateB.internal.vertScrollbarID))
                << "V-scrollbar must be emitted when content overflows Y";
        }

        // The H-scrollbar must not be emitted when no section overflows X (its
        // track would eat clicks at the body's bottom).
        TEST_F(TableVirtualScrollTest, HScrollbarOnlyEmittedWhenAnySectionOverflows)
        {
            // No-overflow: pin xOverflow=false. Bar must NOT exist.
            tachyon::views::TableState stateA{};
            auto pinA = [&]{ PinViewport(stateA, /*xOverflow*/false); };
            pinA();
            app.Frame([&]{ Emit(stateA); pinA(); });
            app.Frame([&]{ Emit(stateA); pinA(); });
            EXPECT_FALSE(app.HasElement(stateA.internal.horzScrollbarID))
                << "H-scrollbar must not be emitted when no section overflows X";

            // Overflow: pin xOverflow=true. Bar must exist.
            tachyon::views::TableState stateB{};
            auto pinB = [&]{ PinViewport(stateB, /*xOverflow*/true); };
            pinB();
            app.Frame([&]{ Emit(stateB); pinB(); });
            app.Frame([&]{ Emit(stateB); pinB(); });
            EXPECT_TRUE(app.HasElement(stateB.internal.horzScrollbarID))
                << "H-scrollbar must be emitted when at least one section overflows X";
        }

        TEST_F(TableVirtualScrollTest, HScrollbarPadOnlyWhenAnySectionOverflows)
        {
            // Same table with and without X overflow.

            // Scenario A: NO X-overflow - flag false, no pad expected.
            tachyon::views::TableState stateA{};
            auto pinA = [&]{ PinViewport(stateA, /*xOverflow*/false); };
            pinA();
            app.Frame([&]{ Emit(stateA); pinA(); });
            app.Frame([&]{ Emit(stateA); pinA(); });
            const int32_t rangeNoOverflow = SectionScrollRange(app, stateA.SectionBodyID(0));
            ASSERT_GT(rangeNoOverflow, 0);

            // Scenario B: X-overflow - flag true, pad expected.
            tachyon::views::TableState stateB{};
            auto pinB = [&]{ PinViewport(stateB, /*xOverflow*/true); };
            pinB();
            app.Frame([&]{ Emit(stateB); pinB(); });
            app.Frame([&]{ Emit(stateB); pinB(); });
            const int32_t rangeOverflow = SectionScrollRange(app, stateB.SectionBodyID(0));
            ASSERT_GT(rangeOverflow, 0);

            // The overflow scenario is exactly kScrollbarThickness taller.
            EXPECT_EQ(rangeOverflow - rangeNoOverflow, kScrollbarThickness)
                << "H-scrollbar pad must add exactly " << kScrollbarThickness
                << " px when overflow=true and 0 when overflow=false. "
                << "noOverflow=" << rangeNoOverflow << " overflow=" << rangeOverflow;
        }

        // ---------------------------------------------------------------
        // Headers must be emitted after body rows so they paint on top of rows
        // scrolled under the sticky header.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, HeadersEmittedAfterBodyRowsForCorrectPaintOrder)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const tachyon::ID sectionID = state.SectionBodyID(0);
            ASSERT_NE(sectionID, tachyon::ID::Invalid());

            ASSERT_GT(state.internal.totalRowCount, 0);
            const tachyon::ID firstRowID = state.RowIDForIndex(0);
            ASSERT_TRUE(app.HasElement(firstRowID));
            const auto rowRef = app.elementStorage.FindElementRefByID(firstRowID);
            ASSERT_TRUE(rowRef.IsValid());

            const auto sectionRef = app.elementStorage.FindElementRefByID(sectionID);
            ASSERT_TRUE(sectionRef.IsValid());

            ASSERT_FALSE(columns.empty());
            ASSERT_NE(columns[0].internal.headerRef, tachyon::ElementRef::Invalid())
                << "header ref must be captured in BeginTable for this check";
            const tachyon::ElementRef headerRef = columns[0].internal.headerRef;

            // For siblings, HashCode (depth high, index low) orders by emission.
            EXPECT_GT(headerRef.HashCode(), rowRef.HashCode())
                << "header element must be emitted AFTER row backdrop "
                << "so it paints on top during sticky-Y scroll";
        }

        // ---------------------------------------------------------------
        // theme.tableRowHeight must match the laid-out row height, so the spacer
        // math matches layout.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, ThemeTableRowHeightMatchesActualRendering)
        {
            // Render a normal (non-virtual) cell so layout produces a
            // real row height, then compare against theme.tableRowHeight.
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            ASSERT_GT(state.internal.totalRowCount, 0);
            const auto rowRect = app.GetElementRect(state.RowIDForIndex(0));

            EXPECT_GT(views::GetStyles(app, viewsContext).tableRowHeight, 0)
                << "theme.tableRowHeight must be initialized by ComputeRowMetrics";
            EXPECT_EQ(views::GetStyles(app, viewsContext).tableRowHeight, rowRect.h)
                << "theme.tableRowHeight (" << views::GetStyles(app, viewsContext).tableRowHeight
                << ") must match the actual rendered row height ("
                << rowRect.h << ") — drift here is what causes scroll "
                << "oscillation";
        }

        // ---------------------------------------------------------------
        // Column reorder drop-target must respect horizontal scroll: header rects
        // are captured at press time, so a mid-drag X scroll must be compensated.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, ColumnReorderRespectsHorizontalScroll)
        {
            int reorderFrom = -1, reorderTo = -1;
            tachyon::views::TableState state{};
            state.onReorderColumns = [&](int f, int t){ reorderFrom = f; reorderTo = t; };
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const tachyon::ID sectionID = state.SectionBodyID(0);
            ASSERT_NE(sectionID, tachyon::ID::Invalid());
            auto& sm = app.guiStateManager.GetScrollManagement();
            auto handle = sm.GetOrCreateScrollOffsetHandle(sectionID);

            ASSERT_GE(int(columns.size()), 4);
            const auto col1Ref = columns[1].internal.headerRef;
            const auto col3Ref = columns[3].internal.headerRef;
            const auto col1Rect = app.elementStorage.GetElementRectUnsafe(col1Ref).rect;
            const auto col3Rect = app.elementStorage.GetElementRectUnsafe(col3Ref).rect;
            const int2 col1Center{ col1Rect.x + col1Rect.w / 2, col1Rect.y + col1Rect.h / 2 };
            const int2 col3Center{ col3Rect.x + col3Rect.w / 2, col3Rect.y + col3Rect.h / 2 };

            // One event per Frame: the harness hit-tests once per frame at the last
            // mouse position.

            // Press on col1.
            app.InjectMouseMove(col1Center);
            app.InjectMouseDown(col1Center);
            app.Frame([&]{ Emit(state); pin(); });

            // Move toward col3 (no scroll yet), past the drag threshold.
            app.InjectMouseMove(col3Center, tachyon::MouseButtons::Left);
            app.Frame([&]{ Emit(state); pin(); });

            // Scroll the section horizontally mid-drag.
            sm.SetScrollOffset(handle, int2{ -100, 0 });
            app.Frame([&]{ Emit(state); pin(); });

            // Move to where col3 now sits (100 left after the scroll); the drop target
            // must stay col3.
            const auto col3RectS = app.elementStorage.GetElementRectUnsafe(col3Ref).rect;
            const int2 col3CenterS{ col3RectS.x + col3RectS.w / 2, col3RectS.y + col3RectS.h / 2 };
            app.InjectMouseMove(col3CenterS, tachyon::MouseButtons::Left);
            app.Frame([&]{ Emit(state); pin(); });

            // Release.
            app.InjectMouseUp(col3CenterS);
            app.Frame([&]{ Emit(state); pin(); });

            EXPECT_EQ(reorderFrom, 1);
            EXPECT_EQ(reorderTo, 3)
                << "drop target must compensate for horizontal scroll "
                << "delta during drag — was " << reorderTo;
        }

        // ---------------------------------------------------------------
        // While reordering, the dragged column emits a per-row backdrop so it isn't
        // transparent over the columns it overlaps: one extra element per visible row.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, DraggedColumnShowsRowColorization)
        {
            // Helper: count immediate children of the section body.
            auto countSectionChildren = [&](tachyon::ID sectionID) -> int {
                auto ref = app.elementStorage.FindElementRefByID(sectionID);
                if (!ref.IsValid()) return 0;
                return int(app.elementStorage.GetChildrenSpan(ref).size());
            };

            tachyon::views::TableState state{};
            state.onReorderColumns = [](int, int){};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const tachyon::ID sectionID = state.SectionBodyID(0);
            ASSERT_NE(sectionID, tachyon::ID::Invalid());

            const int childCountBeforeDrag = countSectionChildren(sectionID);
            ASSERT_GT(childCountBeforeDrag, 0);

            // Start a drag on col1, one event per Frame (one hit-test per frame).
            ASSERT_GE(int(columns.size()), 2);
            const auto col1Ref = columns[1].internal.headerRef;
            ASSERT_NE(col1Ref, tachyon::ElementRef::Invalid());
            const auto col1Rect = app.elementStorage.GetElementRectUnsafe(col1Ref).rect;
            const int2 col1Center{ col1Rect.x + col1Rect.w / 2,
                                   col1Rect.y + col1Rect.h / 2 };

            app.InjectMouseMove(col1Center);
            app.InjectMouseDown(col1Center);
            app.Frame([&]{ Emit(state); pin(); });

            // Move past drag threshold (>4 px) to commit the drag.
            const int2 col1Off{ col1Center.x + 50, col1Center.y };
            app.InjectMouseMove(col1Off, tachyon::MouseButtons::Left);
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const int childCountDuringDrag = countSectionChildren(sectionID);
            const int extraDuringDrag = childCountDuringDrag - childCountBeforeDrag;

            EXPECT_GT(extraDuringDrag, 0)
                << "during drag, extra row-colorization backdrops must be "
                << "emitted (got " << extraDuringDrag << ")";

            // End the drag; the extras disappear the frame after MouseUp.
            app.InjectMouseUp(col1Off);
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });
            EXPECT_EQ(countSectionChildren(sectionID), childCountBeforeDrag)
                << "drag-column backdrops must NOT persist past drop";
        }

        // ---------------------------------------------------------------
        // The dragged column (cells, header and sizer) must be emitted last in the
        // section body so it paints over every other column's sizer.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, DraggedColumnPaintsOnTopOfSizers)
        {
            tachyon::views::TableState state{};
            state.onReorderColumns = [](int, int){};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            // Start a drag on column 1 and commit (>4 px).
            const auto col1Ref = columns[1].internal.headerRef;
            ASSERT_NE(col1Ref, tachyon::ElementRef::Invalid());
            const auto col1Rect = app.elementStorage.GetElementRectUnsafe(col1Ref).rect;
            const int2 col1Center{ col1Rect.x + col1Rect.w / 2, col1Rect.y + col1Rect.h / 2 };
            app.InjectMouseMove(col1Center);
            app.InjectMouseDown(col1Center);
            app.Frame([&]{ Emit(state); pin(); });
            const int2 col1Off{ col1Center.x + 50, col1Center.y };
            app.InjectMouseMove(col1Off, tachyon::MouseButtons::Left);
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            // Re-fetch the header ref; the dragged column is re-emitted on top.
            const auto draggedHdrRef = app.elementStorage.FindElementRefByID(
                columns[1].internal.headerCellID);
            ASSERT_TRUE(draggedHdrRef.IsValid());

            // Sizer 0 (non-dragged) must be emitted before the dragged column's header.
            const auto sizer0Ref = app.elementStorage.FindElementRefByID(columns[0].internal.sizerID);
            ASSERT_TRUE(sizer0Ref.IsValid());

            EXPECT_LT(sizer0Ref.HashCode(), draggedHdrRef.HashCode())
                << "non-dragged sizer must be emitted BEFORE dragged column "
                << "stack, otherwise it paints over the visually-shifted "
                << "dragged column";

            app.InjectMouseUp(col1Off);
            app.Frame([&]{ Emit(state); pin(); });
        }

        // ---------------------------------------------------------------
        // Auto-scroll while dragging near the section's edges. Cursor in
        // the right-edge zone scrolls content left (offset.x decreases);
        // cursor in the left-edge zone scrolls content right (offset.x
        // increases toward 0).
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, ColumnDragAutoScrollsNearEdges)
        {
            tachyon::views::TableState state{};
            state.onReorderColumns = [](int, int){};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const tachyon::ID sectionID = state.SectionBodyID(0);
            ASSERT_NE(sectionID, tachyon::ID::Invalid());
            auto& sm = app.guiStateManager.GetScrollManagement();
            auto handle = sm.GetOrCreateScrollOffsetHandle(sectionID);

            // Start a drag on column 1.
            const auto col1Ref = columns[1].internal.headerRef;
            const auto col1Rect = app.elementStorage.GetElementRectUnsafe(col1Ref).rect;
            const int2 col1Center{ col1Rect.x + col1Rect.w / 2, col1Rect.y + col1Rect.h / 2 };
            app.InjectMouseMove(col1Center);
            app.InjectMouseDown(col1Center);
            app.Frame([&]{ Emit(state); pin(); });

            // Commit drag (>4 px).
            const int2 col1Off{ col1Center.x + 10, col1Center.y };
            app.InjectMouseMove(col1Off, tachyon::MouseButtons::Left);
            app.Frame([&]{ Emit(state); pin(); });

            // Move into the 30-px right-edge zone of the body.
            const auto bodyRef = app.elementStorage.FindElementRefByID(sectionID);
            const auto bodyInner = app.elementStorage.GetElementRectUnsafe(bodyRef).innerRect;
            const int2 nearRight{ bodyInner.x + bodyInner.w - 5, col1Center.y };

            const int32_t scrollBefore = sm.GetScrollOffset(handle).x;
            app.InjectMouseMove(nearRight, tachyon::MouseButtons::Left);
            app.Frame([&]{ Emit(state); pin(); });
            const int32_t scrollAfterRight = sm.GetScrollOffset(handle).x;
            EXPECT_LT(scrollAfterRight, scrollBefore)
                << "dragging into the right edge zone must scroll content "
                << "LEFT (offset.x decreases)";

            // Now move near LEFT edge - should scroll content right.
            // First scroll the section back so there's room to scroll right.
            sm.SetScrollOffset(handle, int2{ -100, 0 });
            app.Frame([&]{ Emit(state); pin(); });
            const int32_t scrollSet = sm.GetScrollOffset(handle).x;
            const int2 nearLeft{ bodyInner.x + 5, col1Center.y };
            app.InjectMouseMove(nearLeft, tachyon::MouseButtons::Left);
            app.Frame([&]{ Emit(state); pin(); });
            const int32_t scrollAfterLeft = sm.GetScrollOffset(handle).x;
            EXPECT_GT(scrollAfterLeft, scrollSet)
                << "dragging into the left edge zone must scroll content "
                << "RIGHT (offset.x increases toward 0)";

            app.InjectMouseUp(nearLeft);
            app.Frame([&]{ Emit(state); pin(); });
        }

        // ---------------------------------------------------------------
        // Keyboard navigation must use the FULL dataset (not just the
        // virtualized window): Home selects row 0 of the dataset, End
        // selects the last row, and Up/Down at the edge of the visible
        // window step into rows that aren't currently emitted.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, KeyboardHomeEndJumpToDatasetBoundsNotVisibleWindow)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            // Click into the table body so it has keyboard focus.
            const auto rect = app.GetElementRect(tableID);
            const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };
            app.InjectMouseMove(center);
            app.InjectMouseDown(center);
            app.InjectMouseUp(center);
            app.Frame([&]{ Emit(state); pin(); });

            ASSERT_GT(state.internal.totalRowCount, 0)
                << "VirtualTable must publish dataset row count";
            ASSERT_NE(state.internal.rowsRangeID, tachyon::ID::Invalid())
                << "VirtualTable must publish the rows-range ID";

            // Scroll so row 0 is outside the virtualized window.
            for (int i = 0; i < 200; ++i)
            {
                app.InjectMouseMove(center);
                app.InjectMouseScroll(center, int2{ 0, -1 });
                app.Frame([&]{ Emit(state); pin(); });
            }

            // Home selects dataset row 0, not the first buffered row.
            app.InjectKey(tachyon::KeyCode::Home);
            app.Frame([&]{ Emit(state); pin(); });

            ASSERT_EQ(state.selectedRowID.GetMode(), tachyon::IDMode::SubRange);
            EXPECT_EQ(static_cast<int>(state.selectedRowID.value.subRangeParts.index), 0)
                << "Home must select dataset row 0, not the topmost visible row";

            // Press End - selection must jump to row totalRowCount-1.
            app.InjectKey(tachyon::KeyCode::End);
            app.Frame([&]{ Emit(state); pin(); });

            ASSERT_EQ(state.selectedRowID.GetMode(), tachyon::IDMode::SubRange);
            EXPECT_EQ(static_cast<int>(state.selectedRowID.value.subRangeParts.index),
                      state.internal.totalRowCount - 1)
                << "End must select dataset row N-1, not the bottommost visible row";
        }

        // Up/Down at the buffer boundary must step into rows outside the
        // virtualized window.
        TEST_F(TableVirtualScrollTest, KeyboardUpStepsBeyondVirtualizedTopBuffer)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const auto rect = app.GetElementRect(tableID);
            const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };
            app.InjectMouseMove(center);
            app.InjectMouseDown(center);
            app.InjectMouseUp(center);
            app.Frame([&]{ Emit(state); pin(); });

            // Scroll deep into the dataset so row 0 isn't even buffered.
            for (int i = 0; i < 200; ++i)
            {
                app.InjectMouseMove(center);
                app.InjectMouseScroll(center, int2{ 0, -1 });
                app.Frame([&]{ Emit(state); pin(); });
            }

            // Select a row outside the window and press Up: selection steps to index - 1.
            ASSERT_GT(state.internal.totalRowCount, 50);
            const int startIdx = 50;
            state.selectedRowID = state.RowIDForIndex(startIdx);

            app.InjectKey(tachyon::KeyCode::Up);
            app.Frame([&]{ Emit(state); pin(); });

            const int newIdx = static_cast<int>(state.selectedRowID.value.subRangeParts.index);
            EXPECT_EQ(newIdx, startIdx - 1)
                << "Up must step to the dataset row above regardless of "
                << "the virtualization window (was " << startIdx
                << ", became " << newIdx << ")";
        }

        // ---------------------------------------------------------------
        // Sizers must stay in the element store at any vertical scroll position.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, SizersStayPresentWhenScrolling)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            // Sanity: every column-boundary sizer exists at the top.
            for (size_t c = 0; c + 1 < columns.size(); ++c)
            {
                ASSERT_NE(columns[c].internal.sizerID, tachyon::ID::Invalid()) << "col " << c;
                EXPECT_TRUE(app.HasElement(columns[c].internal.sizerID))
                    << "sizer at boundary " << c << " missing at top of scroll";
            }

            // Scroll deep into the table.
            const auto rect = app.GetElementRect(tableID);
            const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };
            for (int i = 0; i < 200; ++i)
            {
                app.InjectMouseMove(center);
                app.InjectMouseScroll(center, int2{ 0, -1 });
                app.Frame([&]{ Emit(state); pin(); });
            }

            // After scrolling, sizers MUST still be present.
            for (size_t c = 0; c + 1 < columns.size(); ++c)
                EXPECT_TRUE(app.HasElement(columns[c].internal.sizerID))
                    << "sizer at boundary " << c
                    << " missing after scrolling deep into the table";
        }

        // The header row is as tall as its text and padding, not taller (the design's is 28px),
        // and the first row starts right under it. Real icon sizes are checked on the GPU
        // (GpuTableHeader); here icons have no size.
        TEST_F(TableVirtualScrollTest, TheHeaderRowIsAsTallAsItsText)
        {
            columns[0].sortAscending = [](int a, int b) { return a < b; };   // a sortable header, with its chevron
            columns[0].column.locked = true;                                  // a landmark that doesn't move
            tachyon::views::TableState state{};
            state.sortColumn = 0;
            state.selectionBar = true;
            state.onReorderColumns = [](int, int) {};
            for (size_t c = 1; c < columns.size(); ++c)
                columns[c].column.cellStyle = views::GetStyles(app, viewsContext).tableCellNumberStyleRef;   // numbers, as a data table's
            auto emit = [&] {
                app.BeginRootWindow();
                app.BeginVertical(app.idManager.AllocateDynamicID("pane"), app.theme.emptyVertStyleRef, LayoutOverride{}.Size(500, 400));
                std::span<tachyon::views::VirtualTableColumn> span(columns.data(), columns.size());
                views::VirtualTable(app, viewsContext, tableID, state, span, 200, 0, views::GetStyles(app, viewsContext).tableFillStyleRef,
                                 LayoutOverride::Auto().FlexGrow(1).MinHeight(0));
                app.EndVertical();
                app.EndRootWindow();
            };
            app.Frame(emit);
            app.Frame(emit);
            const ElementRef header = columns[0].internal.headerRef;
            ASSERT_TRUE(header.IsValid());
            const IntRect headerRect = app.elementStorage.GetElementRectUnsafe(header).rect;
            const IntRect row0 = app.GetElementRect(state.RowIDForIndex(0));
            EXPECT_LE(headerRect.h, 30) << "header row " << headerRect.h << "px";
            EXPECT_EQ(row0.y, headerRect.y + headerRect.h) << "the first row starts right under the header";
        }

        // A column whose cells are aligned to the end (numbers) has its header aligned so too, so
        // the header sits over its values; a text column's header stays at the start.
        TEST_F(TableVirtualScrollTest, AHeaderIsAlignedAsItsColumnsCells)
        {
            columns[1].column.cellStyle = views::GetStyles(app, viewsContext).tableCellNumberStyleRef;   // right-aligned numbers
            columns[2].sortAscending = [](int a, int b) { return a < b; };       // sortable
            columns[2].column.cellStyle = views::GetStyles(app, viewsContext).tableCellNumberStyleRef;
            tachyon::views::TableState state{};
            app.Frame([&] { Emit(state); });
            app.Frame([&] { Emit(state); });
            auto headerStyle = [&](size_t c) { return app.elementStorage.GetElementUnsafe(columns[c].internal.headerRef).styleRef; };
            EXPECT_EQ(headerStyle(0), views::GetStyles(app, viewsContext).tableHeaderLockedStyleRef) << "text: at the start";
            EXPECT_EQ(headerStyle(1), views::GetStyles(app, viewsContext).tableHeaderLockedEndStyleRef) << "numbers: at the end";
            EXPECT_EQ(headerStyle(2), views::GetStyles(app, viewsContext).tableHeaderEndStyleRef) << "numbers, sortable: at the end";
        }

        // With columnSeparators off, a table with headers draws no line between columns that
        // can't be resized; a column that can keeps its sizer, to drag.
        TEST_F(TableVirtualScrollTest, NoSeparatorsLeaveOnlyTheSizersToDrag)
        {
            columns[0].column.sizing = views::ColumnSizing::Resizable;
            columns[1].column.sizing = views::ColumnSizing::Fixed;
            columns[2].column.sizing = views::ColumnSizing::Fixed;
            tachyon::views::TableState state{};
            auto frames = [&] { app.Frame([&] { Emit(state); }); app.Frame([&] { Emit(state); }); };
            frames();
            EXPECT_TRUE(app.HasElement(columns[1].internal.sizerID)) << "separators are on by default";

            state.columnSeparators = false;
            frames();
            EXPECT_TRUE(app.HasElement(columns[0].internal.sizerID)) << "a sizer to drag stays";
            EXPECT_FALSE(app.HasElement(columns[1].internal.sizerID)) << "no line after a fixed column";
            EXPECT_FALSE(app.HasElement(columns[2].internal.sizerID));
        }

        // ---------------------------------------------------------------
        // End must scroll the last row fully into view, its bottom clear of the
        // H-scrollbar overlay.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, KeyboardEndFullyShowsLastRowAboveHScrollbar)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            // Click into the table to give it focus.
            const auto rect = app.GetElementRect(tableID);
            const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };
            app.InjectMouseMove(center);
            app.InjectMouseDown(center);
            app.InjectMouseUp(center);
            app.Frame([&]{ Emit(state); pin(); });

            app.InjectKey(tachyon::KeyCode::End);
            // Three frames: dispatch sets the scroll, it propagates, then the new range
            // is virtualized and the last row emitted.
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            // The last row must clear the 12-px H-scrollbar strip.
            const tachyon::ID lastRowID = state.RowIDForIndex(state.internal.totalRowCount - 1);
            ASSERT_TRUE(app.HasElement(lastRowID))
                << "End must bring the last dataset row into view";

            const auto lastRect = app.GetElementRect(lastRowID);
            const tachyon::ID sectionID = state.SectionBodyID(0);
            ASSERT_NE(sectionID, tachyon::ID::Invalid());
            auto sectionRef = app.elementStorage.FindElementRefByID(sectionID);
            ASSERT_TRUE(sectionRef.IsValid());
            const auto& sectionRect = app.elementStorage.GetElementRectUnsafe(sectionRef);
            const int32_t sectionInnerBottom = sectionRect.innerRect.y + sectionRect.innerRect.h;
            const int32_t lastRowBottom = lastRect.y + lastRect.h;

            EXPECT_LE(lastRowBottom, sectionInnerBottom - kScrollbarThickness)
                << "End must scroll so the last row's bottom is above the "
                << "H-scrollbar overlay (row bot=" << lastRowBottom
                << " section inner bot=" << sectionInnerBottom << ")";
        }

        // ---------------------------------------------------------------
        // Pressing Up must scroll so the new selected row's TOP clears
        // the sticky header - otherwise the header paints over the
        // row's top edge and the user can't see what's selected.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, KeyboardUpScrollsSelectedRowBelowStickyHeader)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const auto rect = app.GetElementRect(tableID);
            const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };
            app.InjectMouseMove(center);
            app.InjectMouseDown(center);
            app.InjectMouseUp(center);
            app.Frame([&]{ Emit(state); pin(); });

            // Scroll deep into the table, then press End so we're at the
            // bottom (selection on the last row, fully scrolled down).
            for (int i = 0; i < 200; ++i)
            {
                app.InjectMouseMove(center);
                app.InjectMouseScroll(center, int2{ 0, -1 });
                app.Frame([&]{ Emit(state); pin(); });
            }
            app.InjectKey(tachyon::KeyCode::End);
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            // Press Up until the selection reaches the top; it must sit below the header.
            for (int i = 0; i < 50; ++i)
            {
                app.InjectKey(tachyon::KeyCode::Up);
                app.Frame([&]{ Emit(state); pin(); });
            }
            app.Frame([&]{ Emit(state); pin(); });

            const tachyon::ID sel = state.selectedRowID;
            ASSERT_TRUE(app.HasElement(sel)) << "selected row must be emitted after Up navigation";
            const auto selRect = app.GetElementRect(sel);
            const tachyon::ID sectionID = state.SectionBodyID(0);
            auto sectionRef = app.elementStorage.FindElementRefByID(sectionID);
            ASSERT_TRUE(sectionRef.IsValid());
            const auto& sectionRect = app.elementStorage.GetElementRectUnsafe(sectionRef);

            // The header's bottom (gridRow 0) is where body rows start.
            const int32_t headerBottom = sectionRect.innerRect.y + state.internal.actualRowHeight;
            EXPECT_GE(selRect.y, headerBottom)
                << "Up-navigated selected row's top (" << selRect.y
                << ") must be at or below the sticky header bottom ("
                << headerBottom << ")";
        }

        // ---------------------------------------------------------------
        // Pressing Down to the bottom-visible row must scroll so the
        // row's bottom clears the H-scrollbar overlay.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, KeyboardDownScrollsLastVisibleRowAboveHScrollbar)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const auto rect = app.GetElementRect(tableID);
            const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };
            app.InjectMouseMove(center);
            app.InjectMouseDown(center);
            app.InjectMouseUp(center);
            app.Frame([&]{ Emit(state); pin(); });

            // Press Down until the selection reaches the bottom of the window.
            for (int i = 0; i < 60; ++i)
            {
                app.InjectKey(tachyon::KeyCode::Down);
                app.Frame([&]{ Emit(state); pin(); });
            }
            app.Frame([&]{ Emit(state); pin(); });

            const tachyon::ID sel = state.selectedRowID;
            ASSERT_TRUE(app.HasElement(sel));
            const auto selRect = app.GetElementRect(sel);
            const tachyon::ID sectionID = state.SectionBodyID(0);
            auto sectionRef = app.elementStorage.FindElementRefByID(sectionID);
            ASSERT_TRUE(sectionRef.IsValid());
            const auto& sectionRect = app.elementStorage.GetElementRectUnsafe(sectionRef);
            const int32_t sectionInnerBottom = sectionRect.innerRect.y + sectionRect.innerRect.h;
            const int32_t selRowBottom = selRect.y + selRect.h;

            EXPECT_LE(selRowBottom, sectionInnerBottom - kScrollbarThickness)
                << "Down-navigated selected row's bottom (" << selRowBottom
                << ") must clear the H-scrollbar overlay (section bot="
                << sectionInnerBottom << ", scrollbar=" << kScrollbarThickness << ")";
        }

        // ---------------------------------------------------------------
        // PageDown must not land on a row partially under the H-scrollbar overlay.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, KeyboardPageDownLandsAboveHScrollbar)
        {
            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            // Click into the table to give it focus.
            const auto rect = app.GetElementRect(tableID);
            const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };
            app.InjectMouseMove(center);
            app.InjectMouseDown(center);
            app.InjectMouseUp(center);
            app.Frame([&]{ Emit(state); pin(); });

            // One PageDown from the top lands on the last fully visible row.
            app.InjectKey(tachyon::KeyCode::PageDown);
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const tachyon::ID sel = state.selectedRowID;
            ASSERT_TRUE(app.HasElement(sel))
                << "PageDown's target row must be in the emit window";

            const auto selRect = app.GetElementRect(sel);
            const tachyon::ID sectionID = state.SectionBodyID(0);
            auto sectionRef = app.elementStorage.FindElementRefByID(sectionID);
            ASSERT_TRUE(sectionRef.IsValid());
            const auto& sectionRect = app.elementStorage.GetElementRectUnsafe(sectionRef);
            const int32_t sectionInnerBottom = sectionRect.innerRect.y + sectionRect.innerRect.h;
            const int32_t selRowBottom = selRect.y + selRect.h;

            EXPECT_LE(selRowBottom, sectionInnerBottom - kScrollbarThickness)
                << "PageDown must land selection on a row whose bottom is "
                << "above the H-scrollbar overlay (row bot=" << selRowBottom
                << ", section inner bot=" << sectionInnerBottom << ")";
        }

        // ---------------------------------------------------------------
        // The keyboard handler must derive H overflow from layout, not from
        // internal.anyHorzOverflow: that flag is set at render, after input dispatch.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, KeyboardPageDownClearsHScrollbarWithoutPinningOverflowFlag)
        {
            tachyon::views::TableState state{};
            // Pin only the viewport size; the overflow flag stays false as at dispatch.
            auto pin = [&]{
                state.internal.lastViewportH = 298;
                state.internal.lastViewportW = 398;
            };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            // Click into the table to give it focus.
            const auto rect = app.GetElementRect(tableID);
            const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };
            app.InjectMouseMove(center);
            app.InjectMouseDown(center);
            app.InjectMouseUp(center);
            app.Frame([&]{ Emit(state); pin(); });

            ASSERT_FALSE(state.internal.anyHorzOverflow)
                << "test setup must NOT pin the flag — that's what makes "
                << "this faithful to production input-dispatch timing";

            // PageDown from top.
            app.InjectKey(tachyon::KeyCode::PageDown);
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            const tachyon::ID sel = state.selectedRowID;
            ASSERT_TRUE(app.HasElement(sel));
            const auto selRect = app.GetElementRect(sel);
            const tachyon::ID sectionID = state.SectionBodyID(0);
            auto sectionRef = app.elementStorage.FindElementRefByID(sectionID);
            ASSERT_TRUE(sectionRef.IsValid());
            const auto& sectionRect = app.elementStorage.GetElementRectUnsafe(sectionRef);

            // The 800-wide columns overflow the 398-px viewport on X.
            ASSERT_GT(sectionRect.contentBounds.w, sectionRect.innerRect.w)
                << "test setup must overflow X";

            const int32_t sectionInnerBottom = sectionRect.innerRect.y + sectionRect.innerRect.h;
            const int32_t selRowBottom = selRect.y + selRect.h;
            EXPECT_LE(selRowBottom, sectionInnerBottom - kScrollbarThickness)
                << "PageDown must land on a row clear of the H-scrollbar "
                << "even when state.internal.anyHorzOverflow is stale (production "
                << "input-dispatch order). Row bot=" << selRowBottom
                << " section inner bot=" << sectionInnerBottom;
        }

        // ---------------------------------------------------------------
        // Dragging the sorted column carries the sort indicator with it: the reorder
        // permutes sortColumn too.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, SortIndicatorFollowsDraggedColumn)
        {
            int reorderFrom = -1, reorderTo = -1;
            tachyon::views::TableState state{};
            // The caller rotates its columns vector on reorder.
            state.onReorderColumns = [&](int f, int t){
                reorderFrom = f; reorderTo = t;
                if (f == t) return;
                if (f < t) std::rotate(columns.begin() + f,
                                       columns.begin() + f + 1,
                                       columns.begin() + t + 1);
                else       std::rotate(columns.begin() + t,
                                       columns.begin() + f,
                                       columns.begin() + f + 1);
            };

            // Sorted by column 1, the column that will be dragged.
            state.sortColumn = 1;
            state.sortDescending = true;

            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            ASSERT_GE(int(columns.size()), 4);
            const auto col1Ref = columns[1].internal.headerRef;
            const auto col3Ref = columns[3].internal.headerRef;
            const auto col1Rect = app.elementStorage.GetElementRectUnsafe(col1Ref).rect;
            const auto col3Rect = app.elementStorage.GetElementRectUnsafe(col3Ref).rect;
            const int2 col1Center{ col1Rect.x + col1Rect.w / 2, col1Rect.y + col1Rect.h / 2 };
            const int2 col3Center{ col3Rect.x + col3Rect.w / 2, col3Rect.y + col3Rect.h / 2 };

            app.InjectMouseMove(col1Center);
            app.InjectMouseDown(col1Center);
            app.Frame([&]{ Emit(state); pin(); });
            app.InjectMouseMove(col3Center, tachyon::MouseButtons::Left);
            app.Frame([&]{ Emit(state); pin(); });
            app.InjectMouseUp(col3Center);
            app.Frame([&]{ Emit(state); pin(); });

            ASSERT_EQ(reorderFrom, 1);
            ASSERT_EQ(reorderTo, 3) << "test sanity: drag should resolve to col 3";
            EXPECT_EQ(state.sortColumn, 3)
                << "sortColumn must track the dragged column to its new "
                << "slot — was " << state.sortColumn;
            EXPECT_TRUE(state.sortDescending)
                << "direction must persist across reorder";
        }

        // ---------------------------------------------------------------
        // The keyboard does what the mouse does on a header: Tab reaches it, Space sorts
        // by it, Alt+Right / Left moves the column and the focus goes with it.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, TheKeyboardSortsAndMovesColumns)
        {
            for (auto& c : columns) c.column.sortable = true;
            tachyon::views::TableState state{};
            int reorderFrom = -1, reorderTo = -1;
            state.onReorderColumns = [&](int f, int t) {
                reorderFrom = f; reorderTo = t;
                if (f < t) std::rotate(columns.begin() + f, columns.begin() + f + 1, columns.begin() + t + 1);
                else       std::rotate(columns.begin() + t, columns.begin() + f, columns.begin() + f + 1);
            };
            auto frame = [&] { app.Frame([&] { Emit(state); PinViewport(state); }); };
            frame();
            frame();
            auto focused = [&] { return app.guiStateManager.Interaction().GetFocusedID(); };
            auto press = [&](KeyCode key, KeyModifier mods = KeyModifier::None) { app.InjectKey(key, KeyAction::KeyDown, mods); frame(); frame(); };

            for (int i = 0; i < 4 && focused() != columns[0].internal.headerCellID; ++i)
                press(KeyCode::Tab);
            ASSERT_EQ(focused(), columns[0].internal.headerCellID) << "the headers are Tab stops";
            press(KeyCode::Tab);
            ASSERT_EQ(focused(), columns[1].internal.headerCellID);

            press(KeyCode::Space);
            EXPECT_EQ(state.sortColumn, 1);
            EXPECT_FALSE(state.sortDescending);
            press(KeyCode::Return);
            EXPECT_TRUE(state.sortDescending) << "again: the other way";

            press(KeyCode::Right, KeyModifier::Alt);
            EXPECT_EQ(reorderFrom, 1);
            EXPECT_EQ(reorderTo, 2);
            EXPECT_EQ(state.sortColumn, 2) << "the sort follows the column";
            EXPECT_EQ(focused(), columns[2].internal.headerCellID) << "so does the focus";
            EXPECT_EQ(columns[2].column.header, "B");

            press(KeyCode::Left, KeyModifier::Alt);
            EXPECT_EQ(reorderTo, 1);
            EXPECT_EQ(columns[1].column.header, "B");
            EXPECT_EQ(focused(), columns[1].internal.headerCellID);
        }

        // ---------------------------------------------------------------
        // Widths belong to columns too: after a reorder each column keeps
        // its own width (the caller only rotates its column array).
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, ColumnWidthsFollowDraggedColumn)
        {
            tachyon::views::TableState state{};
            state.onReorderColumns = [&](int f, int t){
                if (f == t) return;
                if (f < t) std::rotate(columns.begin() + f, columns.begin() + f + 1, columns.begin() + t + 1);
                else       std::rotate(columns.begin() + t, columns.begin() + f, columns.begin() + f + 1);
            };

            auto pin = [&]{ PinViewport(state); };
            pin();
            app.Frame([&]{ Emit(state); pin(); });
            app.Frame([&]{ Emit(state); pin(); });

            ASSERT_GE(int(columns.size()), 4);
            ASSERT_EQ(state.columnWidths.size(), columns.size());
            for (size_t i = 0; i < state.columnWidths.size(); ++i)
                state.columnWidths[i] = 100 + 10 * int(i);   // distinct per column
            const std::vector<int> before(state.columnWidths.begin(), state.columnWidths.end());
            app.Frame([&]{ Emit(state); pin(); });

            const auto col1Rect = app.elementStorage.GetElementRectUnsafe(columns[1].internal.headerRef).rect;
            const auto col3Rect = app.elementStorage.GetElementRectUnsafe(columns[3].internal.headerRef).rect;
            const int2 col1Center{ col1Rect.x + col1Rect.w / 2, col1Rect.y + col1Rect.h / 2 };
            const int2 col3Center{ col3Rect.x + col3Rect.w / 2, col3Rect.y + col3Rect.h / 2 };

            app.InjectMouseMove(col1Center);
            app.InjectMouseDown(col1Center);
            app.Frame([&]{ Emit(state); pin(); });
            app.InjectMouseMove(col3Center, tachyon::MouseButtons::Left);
            app.Frame([&]{ Emit(state); pin(); });
            app.InjectMouseUp(col3Center);
            app.Frame([&]{ Emit(state); pin(); });

            // Column 1 moved to slot 3; columns 2 and 3 shifted left.
            EXPECT_EQ(state.columnWidths[0], before[0]);
            EXPECT_EQ(state.columnWidths[1], before[2]);
            EXPECT_EQ(state.columnWidths[2], before[3]);
            EXPECT_EQ(state.columnWidths[3], before[1]);
        }

        // ---------------------------------------------------------------
        // Click-to-sort builds a visual-order permutation from sortAscending;
        // selection is keyed by dataset row, so it follows the row.
        // ---------------------------------------------------------------
        // followTail selects the row shown at the bottom - under a sort that is
        // not the last dataset row - and with multi-select the selection must
        // land in the multi-select set (that is what row highlighting reads).
        TEST_F(TableVirtualScrollTest, FollowTailSelectsTheBottomRowWhenSortedAndMultiSelect)
        {
            tachyon::views::TableState state{};
            tachyon::MultiSelectState multi{};
            state.multiSelect = &multi;
            state.followTail  = true;
            state.sortColumn  = 0;
            state.sortDescending = true;

            // Keys ascending by dataset index, sorted descending: the bottom
            // visual row holds dataset row 0.
            const int kRows = 50;
            std::vector<tachyon::views::VirtualTableColumn> cols;
            cols.push_back({
                .column = { .header = "V", .initialWidth = 200, .minWidth = 60, .maxWidth = 400 },
                .generateCell  = [this](int r) { char b[16]; std::snprintf(b, sizeof(b), "%d", r); views::Cell(app, viewsContext, b); },
                .sortAscending = [](int a, int b) { return a < b; },
            });
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    std::span<tachyon::views::VirtualTableColumn> sp(cols.data(), cols.size());
                    views::VirtualTable(app, viewsContext, tableID, state, sp, kRows, 0, views::GetStyles(app, viewsContext).tableStyleRef,
                                     LayoutOverride{}.Size(400, 300));
                    app.EndRootWindow();
                });
                for (const auto& entry : app.elementStorage.GetPostLayoutEntries())
                {
                    const auto* er = app.elementStorage.GetElementRectPtr(entry.ownerRef);
                    if (!er) continue;
                    PostLayoutContext plCtx{ app.elementStorage, entry.ownerRef,
                                             er->rect, er->innerRect, er->contentTransform };
                    entry.callback(plCtx);
                }
            };
            frame();
            frame();

            ASSERT_TRUE(state.internal.rowOrder);
            ASSERT_EQ(state.VisualToDataset(kRows - 1), 0) << "test setup: bottom row is dataset 0";
            const tachyon::ID bottom = state.RowIDForIndex(0);
            EXPECT_EQ(state.selectedRowID, bottom);
            EXPECT_EQ(multi.selectedIDs.size(), 1u);
            EXPECT_EQ(multi.selectedIDs.count(bottom), 1u);
            EXPECT_EQ(multi.lastClickedID, bottom);
        }

        // ---- Stale state when the table shrinks ----

        // A selection past the new row count is dropped; it must not come back
        // (onto whatever data row then sits there) when rows are added again.
        TEST_F(TableVirtualScrollTest, SelectionPastTheEndIsDroppedWhenRowsShrink)
        {
            tachyon::views::TableState state{};
            tachyon::MultiSelectState multi{};
            auto pin = [&]{ PinViewport(state); };
            app.Frame([&]{ Emit(state, 50); pin(); });
            state.selectedRowID = state.RowIDForIndex(40);
            multi.selectedIDs   = { state.RowIDForIndex(5), state.RowIDForIndex(40) };
            state.multiSelect   = &multi;

            app.Frame([&]{ Emit(state, 10); pin(); });
            EXPECT_EQ(state.selectedRowID, tachyon::ID::Invalid());
            EXPECT_EQ(multi.selectedIDs.size(), 1u) << "row 5 still exists; row 40 does not";

            app.Frame([&]{ Emit(state, 50); pin(); });
            EXPECT_EQ(state.selectedRowID, tachyon::ID::Invalid());
        }

        // Begin a column drag on column `col` (press + move past the threshold).
        static void BeginColumnDrag(HeadlessGUIApp& app, tachyon::views::TableState& state,
                                    std::vector<tachyon::views::VirtualTableColumn>& columns, int col,
                                    const std::function<void()>& emit)
        {
            const auto r = app.elementStorage.GetElementRectUnsafe(columns[size_t(col)].internal.headerRef).rect;
            const int2 c{ r.x + r.w / 2, r.y + r.h / 2 };
            app.InjectMouseMove(c);
            app.InjectMouseDown(c);
            app.Frame(emit);
            app.InjectMouseMove(int2{ c.x - 40, c.y }, tachyon::MouseButtons::Left);
            app.Frame(emit);
            (void)state;
        }

        TEST_F(TableVirtualScrollTest, ColumnDragIsCancelledWhenItsColumnDisappears)
        {
            tachyon::views::TableState state{};
            state.onReorderColumns = [](int, int) {};
            auto pin  = [&]{ PinViewport(state); };
            auto emit = [&]{ Emit(state); pin(); };
            app.Frame(emit);
            app.Frame(emit);
            BeginColumnDrag(app, state, columns, 1, emit);
            ASSERT_TRUE(viewsContext.columnDrag.IsDragging());

            columns.resize(1);   // the dragged column (and the ones after it) went away
            app.Frame(emit);
            EXPECT_FALSE(viewsContext.columnDrag.IsDragging());
        }

        TEST_F(TableVirtualScrollTest, ColumnDragIsCancelledAfterTheTableWasHidden)
        {
            tachyon::views::TableState state{};
            state.onReorderColumns = [](int, int) {};
            auto pin  = [&]{ PinViewport(state); };
            auto emit = [&]{ Emit(state); pin(); };
            app.Frame(emit);
            app.Frame(emit);
            BeginColumnDrag(app, state, columns, 1, emit);
            ASSERT_TRUE(viewsContext.columnDrag.IsDragging());

            // The table is not emitted while the button is released elsewhere.
            auto empty = [&]{ app.BeginRootWindow(); app.EndRootWindow(); };
            app.InjectMouseUp(int2{ 5, 5 });
            app.Frame(empty);
            app.Frame(empty);

            app.Frame(emit);
            EXPECT_FALSE(viewsContext.columnDrag.IsDragging());
        }

        TEST_F(TableVirtualScrollTest, SortAscendingBuildsPermutationAndKeepsSelection)
        {
            tachyon::views::TableState state{};

            // Dataset whose index order isn't its sorted order.
            std::vector<int> data = { 30, 10, 50, 20, 40 };

            std::vector<tachyon::views::VirtualTableColumn> sortedColumns;
            sortedColumns.push_back({
                .column = { .header = "V", .initialWidth = 200, .minWidth = 60, .maxWidth = 400 },
                .generateCell  = [this, &data](int r) {
                    char b[16]; std::snprintf(b, sizeof(b), "%d", data[r]); views::Cell(app, viewsContext, b);
                },
                .sortAscending = [&data](int a, int b) { return data[a] < data[b]; },
            });

            auto emitSorted = [&]{
                app.BeginRootWindow();
                std::span<tachyon::views::VirtualTableColumn> sp(sortedColumns.data(), sortedColumns.size());
                views::VirtualTable(app, viewsContext, tableID, state, sp, int(data.size()), 0,
                                 views::GetStyles(app, viewsContext).tableStyleRef,
                                 LayoutOverride{}.Size(400, 300));
                app.EndRootWindow();
            };

            // Frame 1: no sort. Permutation should stay null.
            app.Frame([&]{ emitSorted(); });
            EXPECT_FALSE(state.internal.rowOrder)
                << "no active sort -> no permutation allocated";
            EXPECT_EQ(state.VisualToDataset(2), 2) << "identity translation when unsorted";
            EXPECT_EQ(state.DatasetToVisual(2), 2);

            // Select the data row whose value is 50 (dataset index 2).
            state.selectedRowID = state.RowIDForIndex(2);
            ASSERT_NE(state.selectedRowID, tachyon::ID::Invalid());

            // Frame 2: sort ascending. Visual order [1, 3, 0, 4, 2]: position 4 holds
            // dataset row 2 (value 50).
            state.sortColumn = 0;
            state.sortDescending = false;
            app.Frame([&]{ emitSorted(); });
            ASSERT_TRUE(state.internal.rowOrder) << "sort active -> permutation built";
            ASSERT_EQ(state.internal.rowOrder->size(), data.size());

            const std::vector<int> expectedAsc = { 1, 3, 0, 4, 2 };
            EXPECT_EQ(*state.internal.rowOrder, expectedAsc)
                << "stable ascending sort by value";

            // Selection identity must follow the data row.
            EXPECT_EQ(state.selectedRowID, state.RowIDForIndex(2))
                << "selectedRowID is dataset-keyed; must stay on row 2";
            EXPECT_EQ(state.DatasetToVisual(2), 4)
                << "row 2 (value 50) is now at visual position 4";

            // Flip to descending - same lambda, the widget swaps args.
            state.sortDescending = true;
            app.Frame([&]{ emitSorted(); });
            const std::vector<int> expectedDesc = { 2, 4, 0, 3, 1 };
            EXPECT_EQ(*state.internal.rowOrder, expectedDesc) << "descending = swap args";
            EXPECT_EQ(state.DatasetToVisual(2), 0)
                << "row 2 (value 50, the largest) is now at visual position 0";

            // Drop the sort - permutation goes away.
            state.sortColumn = -1;
            app.Frame([&]{ emitSorted(); });
            EXPECT_FALSE(state.internal.rowOrder) << "no active sort -> permutation released";
        }

        // ---------------------------------------------------------------
        // A sortable column without a sortAscending lambda builds no permutation
        // (the caller sorts externally); internal.rowOrder stays null.
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, ColumnWithoutSortLambdaDoesNotBuildPermutation)
        {
            tachyon::views::TableState state{};

            std::vector<tachyon::views::VirtualTableColumn> noLambdaCols;
            noLambdaCols.push_back({
                .column = { .header = "X", .initialWidth = 200, .minWidth = 60, .maxWidth = 400, .sortable = true },
                .generateCell = [this](int r) { char b[16]; std::snprintf(b, sizeof(b), "%d", r); views::Cell(app, viewsContext, b); },
                // sortAscending intentionally omitted
            });

            state.sortColumn = 0;
            state.sortDescending = true;
            app.Frame([&]{
                app.BeginRootWindow();
                std::span<tachyon::views::VirtualTableColumn> sp(noLambdaCols.data(), noLambdaCols.size());
                views::VirtualTable(app, viewsContext, tableID, state, sp, 10, 0,
                                 views::GetStyles(app, viewsContext).tableStyleRef,
                                 LayoutOverride{}.Size(400, 300));
                app.EndRootWindow();
            });

            EXPECT_FALSE(state.internal.rowOrder)
                << "sortable=true alone (without sortAscending) doesn't build a perm";
            EXPECT_EQ(state.VisualToDataset(7), 7) << "identity translation";
        }

        // ---------------------------------------------------------------
        // Tree-cell parity with tree-list:
        //   - hasChildren is set on TreeRowInfo when isOpen != nullptr
        //   - Double-clicking the icon toggles isOpen
        // ---------------------------------------------------------------
        TEST_F(TableVirtualScrollTest, TreeCellPopulatesHasChildrenForBranches)
        {
            bool branchOpen = true;
            std::vector<tachyon::views::VirtualTableColumn> cols;
            cols.push_back({ { .header = "Name", .initialWidth = 240, .minWidth = 80, .maxWidth = 600 },
                             [&](int r) {
                                 if (r == 0)
                                     views::TreeCell(app, viewsContext, "Branch", /*depth*/0, &branchOpen,
                                                  IconID::Invalid, 0, true, nullptr);
                                 else
                                     views::TreeCell(app, viewsContext, "Leaf", /*depth*/1, /*isOpen*/nullptr,
                                                  IconID::Invalid, 0, true, nullptr);
                             } });

            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state, /*xOverflow*/false, /*yOverflow*/false); };
            auto emit = [&]{
                app.BeginRootWindow();
                std::span<tachyon::views::VirtualTableColumn> sp(cols.data(), cols.size());
                views::VirtualTable(app, viewsContext, tableID, state, sp, 2, 0,
                                 views::GetStyles(app, viewsContext).tableStyleRef,
                                 LayoutOverride{}.Size(400, 200));
                app.EndRootWindow();
            };
            pin();
            app.Frame([&]{ emit(); pin(); });
            app.Frame([&]{ emit(); pin(); });

            const tachyon::ID branchID = state.RowIDForIndex(0);
            const tachyon::ID leafID   = state.RowIDForIndex(1);
            const auto* branchInfo = state.FindTreeRow(branchID);
            const auto* leafInfo   = state.FindTreeRow(leafID);
            ASSERT_NE(branchInfo, nullptr);
            ASSERT_NE(leafInfo,   nullptr);
            EXPECT_TRUE(branchInfo->hasChildren) << "branch with isOpen != null sets hasChildren";
            EXPECT_FALSE(leafInfo->hasChildren)  << "leaf with isOpen == null leaves hasChildren false";
        }

        TEST_F(TableVirtualScrollTest, TreeCellIconDoubleClickTogglesBranch)
        {
            bool branchOpen = false;
            std::vector<tachyon::views::VirtualTableColumn> cols;
            cols.push_back({ { .header = "Name", .initialWidth = 240, .minWidth = 80, .maxWidth = 600 },
                             [&](int r) {
                                 (void)r;
                                 // A valid icon so the hittable icon element is emitted.
                                 views::TreeCell(app, viewsContext, "Branch", /*depth*/0, &branchOpen,
                                              views::GetStyles(app, viewsContext).sortArrowDownIcon, 0, true, nullptr);
                             } });

            tachyon::views::TableState state{};
            auto pin = [&]{ PinViewport(state, false, false); };
            auto emit = [&]{
                app.BeginRootWindow();
                std::span<tachyon::views::VirtualTableColumn> sp(cols.data(), cols.size());
                views::VirtualTable(app, viewsContext, tableID, state, sp, 1, 0,
                                 views::GetStyles(app, viewsContext).tableStyleRef,
                                 LayoutOverride{}.Size(400, 200));
                app.EndRootWindow();
            };
            pin();
            app.Frame([&]{ emit(); pin(); });
            app.Frame([&]{ emit(); pin(); });

            // Icon x: depth-0 indent (0) + arrow (20) + ~8 px into the icon.
            const tachyon::ID rowID = state.RowIDForIndex(0);
            const auto rowRect = app.GetElementRect(rowID);
            const int2 iconCenter{ rowRect.x + 20 + 8, rowRect.y + rowRect.h / 2 };

            // First click on the icon; the second, within 300 ms, toggles it.
            app.ClickAt(iconCenter);
            app.Frame([&]{ emit(); pin(); });
            ASSERT_FALSE(branchOpen) << "single click must not toggle";

            app.ClickAt(iconCenter);
            app.Frame([&]{ emit(); pin(); });
            EXPECT_TRUE(branchOpen) << "double-click on icon toggles isOpen";
        }

    
        // A resizable column's sizer takes the hover (it highlights like other dividers),
        // rather than the header cell under it.
        std::vector<tachyon::ID> SelectionBars(HeadlessGUIApp& app, views::Context& viewsContext)
        {
            std::vector<tachyon::ID> bars;
            const auto& storage = app.elementStorage;
            for (auto it = storage.TopDownDepthScanBegin(); it != storage.TopDownDepthScanEnd(); ++it)
                for (const tachyon::Element& e : it->GetChildren(storage))
                    if (e.styleRef.visualBoxStyleIndex == views::GetStyles(app, viewsContext).tableRowBarStyleRef.visualBoxStyleIndex
                        && e.styleRef.layoutStyleIndex == views::GetStyles(app, viewsContext).tableRowBarStyleRef.layoutStyleIndex)
                        bars.push_back(e.id);
            return bars;
        }

        // With selectionBar on, a selected row has an accent bar on its left, over its cells.
        TEST_F(TableVirtualScrollTest, ASelectedRowHasAnAccentBar)
        {
            tachyon::views::TableState state;
            state.selectionBar = true;
            app.Frame([&] { Emit(state); });
            state.selectedRowID = state.RowIDInRange(3);
            ASSERT_NE(state.selectedRowID, tachyon::ID::Invalid());
            app.Frame([&] { Emit(state); });

            const std::vector<tachyon::ID> bars = SelectionBars(app, viewsContext);
            ASSERT_EQ(bars.size(), 1u) << "one bar, on the selected row";

            const IntRect bar = app.GetElementRect(bars[0]);
            const IntRect row = app.GetElementRect(state.selectedRowID);
            EXPECT_EQ(bar.w, app.styleManager.Px(2));
            EXPECT_EQ(bar.x, row.x);
            EXPECT_EQ(bar.y, row.y);
            EXPECT_EQ(bar.h, row.h);
        }

        TEST_F(TableVirtualScrollTest, TablesHaveNoSelectionBarByDefault)
        {
            tachyon::views::TableState state;
            app.Frame([&] { Emit(state); });
            state.selectedRowID = state.RowIDInRange(3);
            app.Frame([&] { Emit(state); });
            EXPECT_TRUE(SelectionBars(app, viewsContext).empty());
        }

        // A table's own row style replaces the striped pair on every row.
        TEST_F(TableVirtualScrollTest, ARowStyleReplacesTheStripes)
        {
            tachyon::views::TableState state;
            state.rowStyle = views::GetStyles(app, viewsContext).tableRowBarStyleRef;   // any style will do
            app.Frame([&] { Emit(state); });
            for (int row : { 0, 1 })
            {
                const auto ref = app.elementStorage.FindElementRefByID(state.RowIDInRange(row));
                ASSERT_TRUE(ref.IsValid());
                EXPECT_EQ(app.elementStorage.GetElementUnsafe(ref).styleRef.visualBoxStyleIndex,
                          views::GetStyles(app, viewsContext).tableRowBarStyleRef.visualBoxStyleIndex) << row;
            }
        }

        TEST_F(TableVirtualScrollTest, AColumnSizerTakesTheHover)
        {
            tachyon::views::TableState state;
            app.Frame([&] { Emit(state); });
            const tachyon::ID sizer = columns[0].internal.sizerID;
            ASSERT_TRUE(app.HasElement(sizer));
            // The sizer runs the table's full height; hover it in the header.
            const IntRect sizerRect = app.GetElementRect(sizer);
            app.InjectMouseMove({ sizerRect.x + sizerRect.w / 2, sizerRect.y + 8 });
            app.Frame([&] { Emit(state); });
            app.Frame([&] { Emit(state); });
            EXPECT_NE(app.guiStateManager.GetCurrentState(sizer) & ElementState::Hover, ElementState::None);
        }

        // A column sizer runs the table's full height, not a sliver at its top.
        TEST_F(TableVirtualScrollTest, AColumnSizerRunsTheTablesHeight)
        {
            tachyon::views::TableState state;
            app.Frame([&] { Emit(state); });
            app.Frame([&] { Emit(state); });
            const tachyon::ID sizer = columns[0].internal.sizerID;
            ASSERT_TRUE(app.HasElement(sizer));
            const IntRect sizerRect  = app.GetElementRect(sizer);
            const IntRect headerRect = app.GetElementRect(app.elementStorage.GetElementUnsafe(columns[0].internal.headerRef).id);
            EXPECT_GT(sizerRect.w, 0);
            EXPECT_GE(sizerRect.h, headerRect.h) << "sizer " << sizerRect.y << "+" << sizerRect.h
                                                 << ", header " << headerRect.y << "+" << headerRect.h;
        }

        // 50k rows sized to their content would be over a million pixels tall, past the
        // 16-bit layout range, and not show at all.
        // Filling its panel, the table stays inside it and scrolls.
        TEST_F(TableVirtualScrollTest, AManyRowTableFillingItsPanelStaysInsideIt)
        {
            tachyon::views::TableState state;
            const IntRect table = EmitInPane(state, views::GetStyles(app, viewsContext).tableFillStyleRef, LayoutOverride::Auto().FlexGrow(1).MinHeight(0));
            const IntRect pane  = app.GetElementRect(paneID);
            EXPECT_GT(table.h, 100);
            EXPECT_GE(table.y, pane.y);
            EXPECT_LE(table.y + table.h, pane.y + pane.h);
        }

        // A column with its own widgets (interactiveContent): in row selection its cells are
        // part of the row, so the row stays hovered over a widget, while the widget keeps its
        // own ID and gets its clicks. No element shares an ID by accident.
        TEST_F(TableVirtualScrollTest, AWidgetInARowKeepsTheRowHoveredAndGetsItsClicks)
        {
            tachyon::views::TableState state{};
            std::vector<ID> buttonIDs(5);
            for (ID& id : buttonIDs) id = app.idManager.CreateStaticID();
            int clicked = -1;
            std::vector<tachyon::views::VirtualTableColumn> cols;
            cols.push_back({
                .column = { .header = "Eye", .initialWidth = 60, .minWidth = 60, .maxWidth = 60, .interactiveContent = true },
                .generateCell = [&](int r) {
                    views::Cell(app, viewsContext, [&, r] { app.Button(buttonIDs[size_t(r)], "o", [&clicked, r] { clicked = r; }); });
                },
            });
            cols.push_back({
                .column = { .header = "Name", .initialWidth = 200, .minWidth = 60, .maxWidth = 400 },
                .generateCell = [this](int r) { char b[16]; std::snprintf(b, sizeof(b), "Row %d", r); views::Cell(app, viewsContext, b); },
            });
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    std::span<tachyon::views::VirtualTableColumn> sp(cols.data(), cols.size());
                    views::VirtualTable(app, viewsContext, tableID, state, sp, int(buttonIDs.size()), 0, views::GetStyles(app, viewsContext).tableStyleRef,
                                     LayoutOverride{}.Size(400, 300));
                    app.EndRootWindow();
                });
            };
            GUITest::MisuseReports misuse;
            frame();
            frame();
            const ID row2 = state.RowIDForIndex(2);
            ASSERT_TRUE(app.HasElement(buttonIDs[2]));

            app.InjectMouseMove(app.CenterOf(buttonIDs[2]));
            frame();
            frame();
            const auto hovered = [&](ID id) { return (app.guiStateManager.GetCurrentState(id) & ElementState::Hover) != ElementState::None; };
            EXPECT_TRUE(hovered(buttonIDs[2])) << "the widget is hovered";
            EXPECT_TRUE(hovered(row2)) << "and so is its row";
            EXPECT_FALSE(hovered(state.RowIDForIndex(1)));

            app.ClickAt(app.CenterOf(buttonIDs[2]));
            frame();
            frame();
            EXPECT_EQ(clicked, 2) << "the widget gets its click";
            EXPECT_FALSE(misuse.Contains("share an ID")) << misuse.All();
        }
} // namespace
} // namespace tachyon
