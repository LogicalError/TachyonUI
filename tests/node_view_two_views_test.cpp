// One graph shown in two places: a nodes::NodeGraph and a nodes::NodeViewState for each view of it
// (RenderNodeView({ graph, state })). Each view pans, zooms and selects on its own; an edit
// made in one shows in both.

#include <gtest/gtest.h>

#include "headless_gui_app.h"
#include "misuse_reports.h"

#include <gui_nodes/gui_node_view_helpers.h>
#include <gui_nodes/gui_nodes.h>

namespace tachyon
{
    using GUITest::HeadlessGUIApp;

    namespace
    {
        class NodeViewTwoViewsTest : public ::testing::Test
        {
        protected:
            HeadlessGUIApp app;
            nodes::Context nodesContext;
            nodes::NodeGraph      graph;
            nodes::NodeViewState  left, right;
            ID             nodeA{}, nodeB{};

            void SetUp() override
            {
                ASSERT_TRUE(app.Initialize());
                nodeA = app.idManager.CreateStaticID();
                nodeB = app.idManager.CreateStaticID();
                graph.nodes = {
                    nodes::NodeModel{ .stableID = nodeA, .title = "A", .pos = { 40, 40 },  .properties = { nodes::NodeProperty{ .output = true } } },
                    nodes::NodeModel{ .stableID = nodeB, .title = "B", .pos = { 320, 160 }, .properties = { nodes::NodeProperty{ .input = nodes::PropertyEndpoint{} } } },
                };
            }

            void TearDown() override { app.Cleanup(); }

            // Both views, side by side: the left one, then the right one.
            void Frame()
            {
                app.Frame([&] {
                    app.BeginRootWindow({ 1600, 800 }, ElementFlags::None, app.theme.mainWindowStyleRef);
                    app.BeginHorizontal(app.idManager.AllocateDynamicID("views"), app.theme.flexFillRowStyleRef,
                                        LayoutOverride::Auto().FlexGrow(1));
                    nodes::RenderNodeView(app, nodesContext, { graph, left });
                    nodes::RenderNodeView(app, nodesContext, { graph, right });
                    app.EndHorizontal();
                    app.EndRootWindow();
                });
            }
            void Settle() { Frame(); Frame(); }

            IntRect NodeRect(const nodes::NodeViewState& view, ID node) const { return app.GetElementRect(nodes::NodeElementID(view, node)); }
            int2 Header(const nodes::NodeViewState& view, ID node) const
            {
                const IntRect r = NodeRect(view, node);
                return { r.x + r.w / 2, r.y + 6 };
            }
        };

        // Each view has its own elements for the graph's nodes: none share an ID, and each
        // shows every node in its own half.
        TEST_F(NodeViewTwoViewsTest, EachViewBuildsItsOwnNodes)
        {
            GUITest::MisuseReports reports;
            Settle();
            EXPECT_FALSE(reports.Contains("share an ID")) << reports.All();
            for (const ID node : { nodeA, nodeB })
            {
                const IntRect l = NodeRect(left, node), r = NodeRect(right, node);
                EXPECT_GT(l.w, 0);
                EXPECT_GT(r.w, 0);
                EXPECT_LT(l.x, 800) << "in the left half";
                EXPECT_GE(r.x, 800) << "in the right half";
            }
        }

        // Zooming one view leaves the other as it was.
        TEST_F(NodeViewTwoViewsTest, EachViewZoomsOnItsOwn)
        {
            Settle();
            const float3x2 rightBefore = right.transform;
            nodes::ZoomNodeView({ graph, left }, 2.0f);
            Settle();
            EXPECT_FLOAT_EQ(nodes::NodeViewZoom({ graph, left }), 2.0f);
            EXPECT_FLOAT_EQ(nodes::NodeViewZoom({ graph, right }), 1.0f);
            EXPECT_EQ(right.transform.r0, rightBefore.r0) << "the other view's pan and zoom as they were";
            EXPECT_EQ(right.transform.r1, rightBefore.r1);
        }

        // A click selects in the view clicked; the other keeps its own selection.
        TEST_F(NodeViewTwoViewsTest, EachViewSelectsOnItsOwn)
        {
            Settle();
            app.ClickAt(Header(left, nodeA));
            Settle();
            EXPECT_EQ(left.selectedNodeIDs, (std::unordered_set<ID>{ nodeA }));
            EXPECT_TRUE(right.selectedNodeIDs.empty());

            app.ClickAt(Header(right, nodeB));
            Settle();
            EXPECT_EQ(right.selectedNodeIDs, (std::unordered_set<ID>{ nodeB }));
            EXPECT_EQ(left.selectedNodeIDs, (std::unordered_set<ID>{ nodeA })) << "unchanged by the other view";
        }

        // A node dragged in one view moves in both: they show one graph.
        TEST_F(NodeViewTwoViewsTest, ADragInOneViewMovesTheNodeInBoth)
        {
            Settle();
            const int2 before = graph.nodes[0].pos;
            const IntRect rightBefore = NodeRect(right, nodeA);
            const int2 from = Header(left, nodeA);
            app.InjectMouseMove(from);
            app.InjectMouseDown(from);
            Frame();
            app.InjectMouseMove({ from.x + 60, from.y + 40 }, MouseButtons::Left);
            Frame();
            app.InjectMouseUp({ from.x + 60, from.y + 40 });
            Settle();
            EXPECT_NE(graph.nodes[0].pos, before);
            EXPECT_NE(NodeRect(right, nodeA).position, rightBefore.position) << "the other view shows where it went";
        }

        // Two views with one shortcut mode: the mode is the focused view's, whichever of the two
        // is built first, and it holds while the focus moves between them.
        TEST_F(NodeViewTwoViewsTest, TheFocusedViewsShortcutModeHolds)
        {
            const CommandMode mode = app.commandManager.RegisterMode("Graph");
            left.commandMode = right.commandMode = mode;
            Settle();
            app.ClickAt({ 600, 700 });   // the left view's empty canvas
            Settle();
            EXPECT_EQ(app.commandManager.GetMode(), mode) << "the left one focused, built before the right";
            app.ClickAt({ 1400, 700 });  // the right one's
            Settle();
            EXPECT_EQ(app.commandManager.GetMode(), mode) << "the right one focused, built after the left";
        }

        // A node removed through one view goes from the other's selection on its next build,
        // which reports the change.
        TEST_F(NodeViewTwoViewsTest, ANodeRemovedInOneViewLeavesTheOthersSelection)
        {
            int rightChanges = 0;
            right.onSelectionChanged = [&] { ++rightChanges; };
            right.selectedNodeIDs = { nodeB };
            Settle();
            ASSERT_EQ(rightChanges, 1);

            const int b = 1;
            nodes::ApplyNodeViewEdit({ graph, left }, nodes::RemoveNodesEdit({ graph, left }, std::span<const int>(&b, 1)));
            Settle();
            ASSERT_EQ(graph.nodes.size(), 1u);
            EXPECT_TRUE(right.selectedNodeIDs.empty()) << "nothing left of it to select";
            EXPECT_EQ(rightChanges, 2) << "reported";
            EXPECT_GT(NodeRect(right, nodeA).w, 0) << "the rest still shown";
        }
    }
}
