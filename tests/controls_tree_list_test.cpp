// Integration tests for VirtualTreeView (the flat-data tree-view widget,
// backed by VirtualTable + TreeCell). Selection and scroll live on
// views::TableState; the widget exposes sub-range row IDs as views::TableState.selectedRowID
// - translate to the dataset (flat) index via visibleIdx.

#include <gtest/gtest.h>

#include "headless_gui_app.h"

#include <gui_core/gui_id.h>
#include <gui_core/gui_id_manager.h>
#include <gui_core/state/gui_state_manager.h>
#include <gui_core/elements/gui_element_storage.h>
#include <gui_views/gui_views.h>

namespace tachyon
{
    using GUITest::HeadlessGUIApp;

    namespace
    {
        class VirtualTreeViewTest : public ::testing::Test
        {
        protected:
            HeadlessGUIApp app;
            views::Context viewsContext;
            ID treeID{};

            std::vector<tachyon::views::TreeViewRow> rows;
            std::vector<int>                         visibleIdx;
            tachyon::views::TableState               state;

            void SetUp() override
            {
                ASSERT_TRUE(app.Initialize());
                treeID = app.idManager.CreateStaticID();
            }
            void TearDown() override { app.Cleanup(); }

            // Build a tree with N depth-0 nodes, each with `childrenPerNode`
            // depth-1 children. Leaves use static IDs starting at base+i.
            void BuildFlatTree(int n, int childrenPerNode = 0,
                               bool branchesOpen = true)
            {
                rows.clear();
                state.openRows.clear();
                int idCounter = 5000;
                auto makeID = [&]() {
                    ID id{};
                    id.value.dynamicParts.mode = IDMode::Static;
                    id.value.dynamicParts.hashValue = ++idCounter;
                    return id;
                };
                for (int i = 0; i < n; ++i)
                {
                    tachyon::views::TreeViewRow row{};
                    row.id     = makeID();
                    row.name   = "Branch";
                    row.depth  = 0;
                    rows.push_back(std::move(row));
                    if (branchesOpen)
                        state.openRows.insert(rows.back().id);
                    for (int c = 0; c < childrenPerNode; ++c)
                    {
                        tachyon::views::TreeViewRow child{};
                        child.id    = makeID();
                        child.name  = "Leaf";
                        child.depth = 1;
                        rows.push_back(std::move(child));
                    }
                }
                views::RebuildTreeViewIndex(rows);
            }

            void RenderFrame()
            {
                app.Frame([&] {
                    app.BeginRootWindow();
                    views::VirtualTreeView(app, viewsContext,
                        treeID, rows, visibleIdx, state,
                        StyleRef{}, LayoutOverride{}.Size(400, 300));
                    app.EndRootWindow();
                });
            }

            // Whether this view has flat row lat open, and opening or closing it.
            bool IsOpen(size_t flat) const { return state.openRows.contains(views::TreeViewRowKey(rows[flat], flat)); }
            void SetOpen(size_t flat, bool open)
            {
                if (open) state.openRows.insert(views::TreeViewRowKey(rows[flat], flat));
                else      state.openRows.erase(views::TreeViewRowKey(rows[flat], flat));
            }

            // Row backdrop ID for a visible row index (usable outside a frame).
            ID RowIDAt(int visIdx) const
            {
                return state.RowIDForIndex(visIdx);
            }
        };

        TEST_F(VirtualTreeViewTest, RendersAllVisibleRows)
        {
            BuildFlatTree(/*n*/3, /*children*/0);
            RenderFrame();

            ASSERT_EQ(int(visibleIdx.size()), 3);
            for (int i = 0; i < 3; ++i)
                EXPECT_TRUE(app.HasElement(RowIDAt(i))) << "row " << i;
        }

        TEST_F(VirtualTreeViewTest, ClosedBranchHidesChildren)
        {
            BuildFlatTree(/*n*/2, /*children*/2, /*open*/true);
            // After construction:  Branch0 / Leaf / Leaf / Branch1 / Leaf / Leaf.
            EXPECT_EQ(int(rows.size()), 6);

            // Close the first branch - its two children should drop out
            // of the visible-index walk.
            SetOpen(0, false);
            RenderFrame();
            EXPECT_EQ(int(visibleIdx.size()), 4)
                << "Branch0 closed → Branch0 + Branch1 + 2 children of Branch1";

            // Reopen.
            SetOpen(0, true);
            RenderFrame();
            EXPECT_EQ(int(visibleIdx.size()), 6);
        }

        TEST_F(VirtualTreeViewTest, ClickingRowSetsSubRangeSelectedRowID)
        {
            BuildFlatTree(/*n*/3, /*children*/0);
            RenderFrame();

            const auto rect = app.GetElementRect(RowIDAt(1));
            app.ClickAt({ rect.x + rect.w / 2, rect.y + rect.h / 2 });
            RenderFrame();

            EXPECT_EQ(state.selectedRowID, RowIDAt(1));
        }

        // Row IDs are visible positions, so expand/collapse above the
        // selection must carry the selection along to its node.
        TEST_F(VirtualTreeViewTest, SelectionFollowsNodeAcrossCollapseAndExpand)
        {
            BuildFlatTree(/*n*/2, /*children*/2, /*open*/true);
            // Branch0 / Leaf / Leaf / Branch1 / Leaf / Leaf
            RenderFrame();
            state.selectedRowID = RowIDAt(4);   // Branch1's first leaf (flat 4)

            SetOpen(0, false);
            RenderFrame();
            ASSERT_EQ(int(visibleIdx.size()), 4);
            EXPECT_EQ(state.selectedRowID, RowIDAt(2)) << "flat 4 is now visible row 2";

            SetOpen(0, true);
            RenderFrame();
            EXPECT_EQ(state.selectedRowID, RowIDAt(4));
        }

        // Rows removed or moved above the selection: it stays on its row (by the row's own ID).
        TEST_F(VirtualTreeViewTest, SelectionFollowsItsRowWhenRowsAboveChange)
        {
            BuildFlatTree(/*n*/3, /*children*/0);
            RenderFrame();
            const ID third = rows[2].id;
            state.selectedRowID = RowIDAt(2);

            rows.erase(rows.begin());
            views::RebuildTreeViewIndex(rows);
            RenderFrame();
            EXPECT_EQ(state.selectedRowID, RowIDAt(1)) << "the row moved up one";
            ASSERT_EQ(rows[1].id, third);

            std::swap(rows[0], rows[1]);   // same positions shown, other rows in them
            views::RebuildTreeViewIndex(rows);
            RenderFrame();
            EXPECT_EQ(state.selectedRowID, RowIDAt(0));

            rows.erase(rows.begin());      // the selected row itself
            views::RebuildTreeViewIndex(rows);
            RenderFrame();
            EXPECT_EQ(state.selectedRowID, ID::Invalid());
        }

        TEST_F(VirtualTreeViewTest, CollapsingHidesSelectionOntoTheBranch)
        {
            BuildFlatTree(/*n*/2, /*children*/2, /*open*/true);
            RenderFrame();
            state.selectedRowID = RowIDAt(5);   // Branch1's second leaf

            SetOpen(3, false);
            RenderFrame();
            EXPECT_EQ(state.selectedRowID, RowIDAt(3)) << "selection moves to the collapsed branch";
        }

        // A tree built on VirtualTable directly keeps its selection on its nodes the same way.
        TEST_F(VirtualTreeViewTest, ATreeOnAPlainTableKeepsItsSelectionOnItsNodes)
        {
            BuildFlatTree(/*n*/2, /*children*/2, /*open*/true);
            auto frame = [&] {
                app.Frame([&] {
                    app.BeginRootWindow();
                    views::WalkTreeViewVisibility(rows, visibleIdx, state);
                    views::VirtualTableColumn cols[1];
                    cols[0].column = views::TableColumn{ .header = {} };
                    cols[0].generateCell = [&](int row) {
                        const size_t flat = size_t(visibleIdx[row]);
                        views::TreeCell(app, viewsContext, rows[flat].name, rows[flat].depth, views::TreeViewOpenRef(rows, flat, state));
                    };
                    views::VirtualTable(app, viewsContext, treeID, state, std::span<views::VirtualTableColumn>(cols, 1), int(visibleIdx.size()), 0,
                                     StyleRef{}, LayoutOverride{}.Size(400, 300));
                    app.EndRootWindow();
                });
            };
            frame();
            state.selectedRowID = RowIDAt(4);   // Branch1's first leaf (flat 4)

            SetOpen(0, false);
            frame();
            EXPECT_EQ(state.selectedRowID, RowIDAt(2)) << "flat 4 is now visible row 2";
        }

        TEST_F(VirtualTreeViewTest, MultiSelectionFollowsNodes)
        {
            BuildFlatTree(/*n*/2, /*children*/2, /*open*/true);
            MultiSelectState ms;
            state.multiSelect = &ms;
            RenderFrame();
            ms.selectedIDs = { RowIDAt(1), RowIDAt(4) };   // leaf under Branch0, leaf under Branch1
            ms.lastClickedID = RowIDAt(4);

            SetOpen(0, false);
            RenderFrame();
            EXPECT_EQ(ms.selectedIDs.size(), 1u) << "the hidden leaf drops out";
            EXPECT_EQ(ms.selectedIDs.count(RowIDAt(2)), 1u);
            EXPECT_EQ(ms.lastClickedID, RowIDAt(2));
        }

        TEST_F(VirtualTreeViewTest, RebuildIndexComputesSkipCount)
        {
            BuildFlatTree(/*n*/2, /*children*/3);
            // Branch (3 descendants) / 3 leaves / Branch (3 descendants) / 3 leaves
            EXPECT_EQ(rows[0].skipCount, 3);
            EXPECT_EQ(rows[1].skipCount, 0);  // leaf
            EXPECT_EQ(rows[4].skipCount, 3);
            EXPECT_TRUE(rows[0].HasChildren());
            EXPECT_FALSE(rows[1].HasChildren());
        }

        // In row selection mode a double-click on a branch row goes to the caller's
        // onRowDoubleClick (which overrides the default branch toggle).
        TEST_F(VirtualTreeViewTest, RowDoubleClickOnBranchReachesCallback)
        {
            BuildFlatTree(/*n*/1, /*children*/1, /*open*/true);
            std::vector<tachyon::ID> doubleClicked;
            state.onRowDoubleClick = [&](tachyon::ID rowID) { doubleClicked.push_back(rowID); };
            RenderFrame();

            const tachyon::int2 pt = app.CenterOf(RowIDAt(0));
            app.ClickAt(pt);
            RenderFrame();
            app.ClickAt(pt);
            RenderFrame();

            ASSERT_EQ(doubleClicked.size(), 1u);
            EXPECT_EQ(doubleClicked[0], RowIDAt(0));
            EXPECT_TRUE(IsOpen(0)) << "the callback replaces the default toggle";
        }

        // Double-clicking a branch's icon toggles the branch, like double-clicking
        // the rest of the row.
        TEST_F(VirtualTreeViewTest, DoubleClickOnBranchIconToggles)
        {
            BuildFlatTree(/*n*/1, /*children*/1, /*open*/true);
            rows[0].icon = app.theme.addIcon;
            RenderFrame();

            // The icon element is the branch row's only IconID-bearing tree icon.
            tachyon::IntRect iconRect{};
            for (uint32_t d = 0; d < app.elementStorage.NumberOfDepthLevels(); d++)
                for (uint32_t i = 0; i < app.elementStorage.DepthSizeOf(d); i++)
                {
                    tachyon::ElementRef ref{ d, i };
                    if (!app.elementStorage.IsValidRef(ref)) continue;
                    if (app.elementStorage.GetElementUnsafe(ref).styleRef != views::GetStyles(app, viewsContext).treeTableIconStyleRef) continue;
                    if (const auto* rp = app.elementStorage.GetElementRectPtr(ref)) { iconRect = rp->rect; }
                }
            ASSERT_GT(iconRect.w, 0);
            const tachyon::int2 pt{ iconRect.x + iconRect.w / 2, iconRect.y + iconRect.h / 2 };

            app.ClickAt(pt);
            RenderFrame();
            app.ClickAt(pt);
            RenderFrame();
            EXPECT_FALSE(IsOpen(0));
        }

        // The row double-click tracker is per-table: a click on table A between
        // the two clicks of a double-click on table B must not cancel B's toggle.
        // A slow re-click on a selected renameable row starts a rename, except when
        // rows are draggable: the re-click would fire before the drag threshold.
        TEST_F(VirtualTreeViewTest, SlowReClickRenamesOnlyWithoutDragAndDrop)
        {
            auto slowReClickStartsRename = [&](bool dragDrop) {
                BuildFlatTree(/*n*/2);
                std::string name = "Row";
                rows[0].renameBuffer = &name;
                state = {};
                ItemDragDropConfig dd{ .payloadType = 1 };
                state.rowDragDrop = dragDrop ? &dd : nullptr;
                viewsContext.rename.Cancel();

                auto render = [&] {
                    app.BeginRootWindow();
                    views::VirtualTreeView(app, viewsContext, treeID, rows, visibleIdx, state, StyleRef{}, LayoutOverride{}.Size(400, 150));
                    app.EndRootWindow();
                };
                app.Frame(render);
                const tachyon::ID row0 = state.RowIDForIndex(0);
                const tachyon::int2 pt = app.CenterOf(row0);
                app.ClickAt(pt);
                app.Frame(render);
                app.Frame(render);
                EXPECT_EQ(state.selectedRowID, row0) << "first click selects";

                state.internal.rowClickTracker.lastTimeNanos -= 1'000'000'000;   // the re-click comes a second later
                app.ClickAt(pt);
                app.Frame(render);
                app.Frame(render);
                const bool renaming = viewsContext.rename.isActive;
                viewsContext.rename.Cancel();
                return renaming;
            };
            EXPECT_TRUE(slowReClickStartsRename(false));
            EXPECT_FALSE(slowReClickStartsRename(true));
        }

        // Clicking elsewhere ends a rename with the new name, as Enter does: another row, or the
        // table's empty space.
        TEST_F(VirtualTreeViewTest, ClickingElsewhereKeepsTheNewName)
        {
            auto renameThenClick = [&](bool onAnotherRow) {
                BuildFlatTree(/*n*/2);
                std::string name;   // a rename starts from the row's text, "Branch"
                rows[0].renameBuffer = &name;
                state = {};
                viewsContext.rename.Cancel();

                auto render = [&] {
                    app.BeginRootWindow();
                    views::VirtualTreeView(app, viewsContext, treeID, rows, visibleIdx, state, StyleRef{}, LayoutOverride{}.Size(400, 150));
                    app.EndRootWindow();
                };
                app.Frame(render);
                const tachyon::ID row0 = state.RowIDForIndex(0), row1 = state.RowIDForIndex(1);
                app.ClickAt(app.CenterOf(row0));
                app.Frame(render);
                app.InjectKey(KeyCode::F2);
                app.Frame(render);
                app.Frame(render);
                EXPECT_TRUE(viewsContext.rename.isActive) << "F2 starts the rename";
                app.InjectText("x");
                app.Frame(render);

                const tachyon::IntRect table = app.GetElementRect(treeID);
                app.ClickAt(onAnotherRow ? app.CenterOf(row1) : tachyon::int2{ table.x + table.w / 2, table.y + table.h - 5 });
                app.Frame(render);
                app.Frame(render);
                EXPECT_FALSE(viewsContext.rename.isActive);
                return name;
            };
            EXPECT_EQ(renameThenClick(true), "Branchx") << "a click on another row";
            EXPECT_EQ(renameThenClick(false), "Branchx") << "a click on the empty space";
        }

        // StartRename, for a "Rename" menu item, on a tree row.
        TEST_F(VirtualTreeViewTest, StartRenameStartsARowsRename)
        {
            BuildFlatTree(/*n*/2);
            std::string name;
            rows[1].renameBuffer = &name;
            auto render = [&] {
                app.BeginRootWindow();
                views::VirtualTreeView(app, viewsContext, treeID, rows, visibleIdx, state, StyleRef{}, LayoutOverride{}.Size(400, 150));
                app.EndRootWindow();
            };
            app.Frame(render);
            EXPECT_FALSE(views::StartRename(viewsContext, state, state.RowIDForIndex(0))) << "a row without a rename buffer";
            ASSERT_TRUE(views::StartRename(viewsContext, state, state.RowIDForIndex(1)));
            app.Frame(render);
            app.Frame(render);
            app.InjectText("x");
            app.Frame(render);
            app.InjectKey(KeyCode::Return);
            app.Frame(render);
            EXPECT_FALSE(viewsContext.rename.isActive);
            EXPECT_EQ(name, "Branchx");
        }

        // A gap between two rows has one drop line: below a row and above the next is the same
        // place when the next row is where the drop goes, so it's the next row's Before.
        TEST_F(VirtualTreeViewTest, AGapBetweenRowsHasOneDropLine)
        {
            BuildFlatTree(/*n*/2, /*children*/2, /*open*/true);
            // Branch0 / Leaf / Leaf / Branch1 / Leaf / Leaf
            struct Reorder { uintptr_t source; ID target; TreeDropPosition position; };
            std::vector<Reorder> reorders;
            ItemDragDropConfig dd{ .payloadType = 1 };
            dd.getPayload = [](ID rowID) { return uintptr_t(rowID.value.subRangeParts.index); };
            dd.onReorder  = [&](uintptr_t source, ID target, TreeDropPosition position) {
                reorders.push_back({ source, target, position });
            };
            state.rowDragDrop = &dd;
            RenderFrame();
            RenderFrame();

            // Drags row 5 to `y` in `row`; the drop target while over it.
            auto dragTo = [&](int row, int y) {
                const IntRect from = app.GetElementRect(RowIDAt(5));
                const IntRect to   = app.GetElementRect(RowIDAt(row));
                const int2 start{ from.x + 60, from.y + from.h / 2 };
                const int2 end{ to.x + 60, to.y + y };
                app.InjectMouseMove(start);
                app.InjectMouseDown(start);
                RenderFrame();
                app.InjectMouseMove(int2{ start.x, (start.y + end.y) / 2 }, MouseButtons::Left);
                RenderFrame();
                app.InjectMouseMove(end, MouseButtons::Left);
                RenderFrame();
                const views::TreeDropState over = viewsContext.treeDrop;
                app.InjectMouseUp(end);
                RenderFrame();
                RenderFrame();
                return over;
            };
            const int h = app.GetElementRect(RowIDAt(0)).h;

            // An open branch's bottom: its first child's top.
            views::TreeDropState over = dragTo(0, h - 2);
            EXPECT_EQ(over.targetRowID, RowIDAt(1));
            EXPECT_EQ(over.position, TreeDropPosition::Before);
            EXPECT_EQ(over.targetDepth, 1);
            ASSERT_EQ(reorders.size(), 1u);
            EXPECT_EQ(reorders[0].target, RowIDAt(1)) << "the drop goes where the line is";
            EXPECT_EQ(reorders[0].position, TreeDropPosition::Before);

            // A leaf's bottom with a sibling after it: that sibling's top.
            over = dragTo(1, h - 2);
            EXPECT_EQ(over.targetRowID, RowIDAt(2));
            EXPECT_EQ(over.position, TreeDropPosition::Before);

            // The last child's bottom stays its own: the next row is its parent's sibling.
            over = dragTo(2, h - 2);
            EXPECT_EQ(over.targetRowID, RowIDAt(2));
            EXPECT_EQ(over.position, TreeDropPosition::After);
        }

        // Two views of the same rows, each with its own state, open and close on their own.
        TEST_F(VirtualTreeViewTest, TwoViewsOfOneTreeOpenOnTheirOwn)
        {
            BuildFlatTree(/*n*/1, /*children*/2, /*open*/true);
            const ID treeIDB = app.idManager.CreateStaticID();
            std::vector<int> visibleIdxB;
            views::TableState       stateB;   // nothing open
            auto renderBoth = [&] {
                app.BeginRootWindow();
                views::VirtualTreeView(app, viewsContext, treeID,  rows, visibleIdx,  state,  StyleRef{}, LayoutOverride{}.Size(400, 150));
                views::VirtualTreeView(app, viewsContext, treeIDB, rows, visibleIdxB, stateB, StyleRef{}, LayoutOverride{}.Size(400, 150));
                app.EndRootWindow();
            };
            app.Frame(renderBoth);
            EXPECT_EQ(visibleIdx.size(),  3u) << "the first view has the branch open";
            EXPECT_EQ(visibleIdxB.size(), 1u) << "the second has it closed";

            // A double-click on the second view's branch opens it there only.
            const int2 branchB = app.CenterOf(stateB.RowIDForIndex(0));
            app.ClickAt(branchB);
            app.Frame(renderBoth);
            app.ClickAt(branchB);
            app.Frame(renderBoth);
            app.Frame(renderBoth);
            EXPECT_EQ(visibleIdxB.size(), 3u);
            EXPECT_EQ(visibleIdx.size(),  3u);

            // Closing it in the first view leaves the second as it is.
            SetOpen(0, false);
            app.Frame(renderBoth);
            EXPECT_EQ(visibleIdx.size(),  1u);
            EXPECT_EQ(visibleIdxB.size(), 3u);
        }

        // A row without an ID is open by its position.
        TEST_F(VirtualTreeViewTest, ARowWithoutAnIDOpensByPosition)
        {
            BuildFlatTree(/*n*/2, /*children*/1, /*open*/false);
            for (views::TreeViewRow& r : rows) r.id = ID::Invalid();
            SetOpen(2, true);
            RenderFrame();
            EXPECT_EQ(visibleIdx, (std::vector<int>{ 0, 2, 3 }));
        }

        TEST_F(VirtualTreeViewTest, DoubleClickToggleTrackerIsPerTableNotShared)
        {
            // Tree A = the fixture's tree: one open branch + one child.
            BuildFlatTree(/*n*/1, /*children*/1, /*open*/true);

            // Tree B = an independent tree view (own id / rows / state).
            const tachyon::ID treeIDB = app.idManager.CreateStaticID();
            std::vector<tachyon::views::TreeViewRow> rowsB;
            std::vector<int>                         visibleIdxB;
            tachyon::views::TableState               stateB{};
            {
                int idc = 6000;
                auto makeID = [&] {
                    tachyon::ID id{};
                    id.value.dynamicParts.mode      = IDMode::Static;
                    id.value.dynamicParts.hashValue = ++idc;
                    return id;
                };
                tachyon::views::TreeViewRow branch{};
                branch.id = makeID(); branch.name = "Branch"; branch.depth = 0;
                stateB.openRows.insert(branch.id);
                rowsB.push_back(std::move(branch));
                tachyon::views::TreeViewRow leaf{};
                leaf.id = makeID(); leaf.name = "Leaf"; leaf.depth = 1;
                rowsB.push_back(std::move(leaf));
                views::RebuildTreeViewIndex(rowsB);
            }

            auto renderBoth = [&] {
                app.BeginRootWindow();
                views::VirtualTreeView(app, viewsContext, treeID,  rows,  visibleIdx,  state,
                                    StyleRef{}, LayoutOverride{}.Size(400, 150));
                views::VirtualTreeView(app, viewsContext, treeIDB, rowsB, visibleIdxB, stateB,
                                    StyleRef{}, LayoutOverride{}.Size(400, 150));
                app.EndRootWindow();
            };
            app.Frame(renderBoth);

            const tachyon::ID branchA = state.RowIDForIndex(0);
            const tachyon::ID branchB = stateB.RowIDForIndex(0);
            ASSERT_TRUE(app.HasElement(branchA));
            ASSERT_TRUE(app.HasElement(branchB));
            const tachyon::int2 ptA = app.CenterOf(branchA);
            const tachyon::int2 ptB = app.CenterOf(branchB);
            ASSERT_TRUE(ptA.x != ptB.x || ptA.y != ptB.y)
                << "tree views overlap: A=(" << ptA.x << "," << ptA.y << ") "
                << "B=(" << ptB.x << "," << ptB.y << ")";
            ASSERT_TRUE(stateB.openRows.contains(rowsB[0].id));

            // B click 1 -> A click -> B click 2. A consumed MouseDown captures the mouse
            // until a frame after button-up, so each click settles before the next.
            auto clickAndSettle = [&](tachyon::int2 pt) {
                app.ClickAt(pt);
                app.Frame(renderBoth);   // dispatch the click
                app.Frame(renderBoth);   // let the deferred capture-release fire
            };
            clickAndSettle(ptB);
            clickAndSettle(ptA);
            app.ClickAt(ptB);
            app.Frame(renderBoth);

            // Sanity: the interleaved click must actually have reached table A,
            // otherwise the test wouldn't exercise cross-table contamination.
            ASSERT_EQ(state.selectedRowID, branchA)
                << "interleaved click did not land on table A — test is vacuous";

            EXPECT_FALSE(stateB.openRows.contains(rowsB[0].id))
                << "B's double-click branch toggle was suppressed by an interleaved "
                   "click on table A — the double-click tracker is shared across tables.";
        }

    } // namespace
} // namespace tachyon
