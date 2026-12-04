// Node-view edits as values a host can undo and redo: what the view changes is built
// as a nodes::NodeViewEdit, applied with ApplyNodeViewEdit and reported to nodes::NodeGraph::onEdit.

#include <gtest/gtest.h>

#include <gui_nodes/gui_node_view_helpers.h>
#include <gui_nodes/gui_nodes.h>

#include <algorithm>
#include <vector>

namespace
{
    using namespace tachyon;

    // Node 0: one output. Node 1: two inputs, the first wired to node 0's output.
    nodes::NodeView MakeView()
    {
        nodes::NodeView view;
        view.nodes.resize(2);
        view.nodes[0].properties.resize(1);
        view.nodes[0].properties[0].output = true;
        view.nodes[1].properties.resize(2);
        view.nodes[1].properties[0].input = nodes::PropertyEndpoint{ 0, 0 };
        view.nodes[1].properties[1].input = nodes::PropertyEndpoint{};
        view.nodes[1].pos = { 300, 40 };
        return view;
    }

    nodes::PropertyEndpoint SourceOf(const nodes::NodeView& view, int node, int prop)
    {
        return *view.nodes[size_t(node)].properties[size_t(prop)].input;
    }

    // The grid lines at, below, above and nearest a value, on a grid that needn't start at 0,
    // on both sides of 0.
    TEST(NodeViewGrid, GridLinesAroundAValue)
    {
        EXPECT_EQ(nodes::GridLineLE(25, 0, 10), 20);
        EXPECT_EQ(nodes::GridLineGE(25, 0, 10), 30);
        EXPECT_EQ(nodes::GridLineLE(20, 0, 10), 20) << "on a line";
        EXPECT_EQ(nodes::GridLineGE(20, 0, 10), 20);

        EXPECT_EQ(nodes::GridLineLE(-5, 0, 10), -10) << "below 0 it still goes down";
        EXPECT_EQ(nodes::GridLineGE(-5, 0, 10), 0);
        EXPECT_EQ(nodes::GridLineLE(-10, 0, 10), -10);

        EXPECT_EQ(nodes::GridLineLE(25, 3, 10), 23) << "lines at 3 + 10k";
        EXPECT_EQ(nodes::GridLineGE(25, 3, 10), 33);

        EXPECT_EQ(nodes::GridLineNearest(24, 0, 10), 20);
        EXPECT_EQ(nodes::GridLineNearest(26, 0, 10), 30);
        EXPECT_EQ(nodes::GridLineNearest(25, 0, 10), 20) << "a tie goes down";
        EXPECT_EQ(nodes::GridLineNearest(-6, 0, 10), -10);
        EXPECT_EQ(nodes::GridLineNearest(-5, 0, 10), -10) << "a tie goes down below 0 too";
    }

    TEST(NodeViewEdit, UndoAndRedoAMove)
    {
        nodes::NodeView view = MakeView();
        nodes::NodeViewEdit edit;
        edit.moves.push_back({ 1, { 300, 40 }, { 420, 80 } });
        nodes::ApplyNodeViewEdit(view, edit);
        EXPECT_EQ(view.nodes[1].pos.x, 420);
        nodes::ApplyNodeViewEdit(view, edit, /*undo*/ true);
        EXPECT_EQ(view.nodes[1].pos.x, 300);
        EXPECT_EQ(view.nodes[1].pos.y, 40);
    }

    TEST(NodeViewEdit, UndoAndRedoACollapse)
    {
        nodes::NodeView view = MakeView();
        nodes::NodeViewEdit edit;
        edit.collapses.push_back({ 1, false, true });
        nodes::ApplyNodeViewEdit(view, edit);
        EXPECT_TRUE(view.nodes[1].collapsed);
        nodes::ApplyNodeViewEdit(view, edit, true);
        EXPECT_FALSE(view.nodes[1].collapsed);
    }

    TEST(NodeViewEdit, AConnectRemembersTheInputsOldSource)
    {
        nodes::NodeView view = MakeView();
        view.nodes.resize(3);
        view.nodes[2].properties.resize(1);
        view.nodes[2].properties[0].output = true;

        const nodes::NodeViewEdit edit = nodes::ConnectEdit(view, { 2, 0 }, { 1, 0 });
        nodes::ApplyNodeViewEdit(view, edit);
        EXPECT_EQ(SourceOf(view, 1, 0), (nodes::PropertyEndpoint{ 2, 0 }));
        nodes::ApplyNodeViewEdit(view, edit, true);
        EXPECT_EQ(SourceOf(view, 1, 0), (nodes::PropertyEndpoint{ 0, 0 }));
    }

    TEST(NodeViewEdit, ConnectingWhatIsConnectedIsNoEdit)
    {
        const nodes::NodeView view = MakeView();
        EXPECT_TRUE(nodes::ConnectEdit(view, { 0, 0 }, { 1, 0 }).empty());
        EXPECT_TRUE(nodes::ConnectEdit(view, { 0, 0 }, { 0, 0 }).empty()) << "not an input";
    }

    TEST(NodeViewEdit, UndoingADisconnectBringsBackTheWireAndItsLanes)
    {
        nodes::NodeView view = MakeView();
        view.wireOverrides[nodes::WireKey(1, 0)].laneX = 160;

        const nodes::NodeViewEdit edit = nodes::DisconnectEdit(view, { 1, 0 });
        nodes::ApplyNodeViewEdit(view, edit);
        EXPECT_FALSE(SourceOf(view, 1, 0).valid());
        EXPECT_EQ(view.wireOverrides.count(nodes::WireKey(1, 0)), 0u);

        nodes::ApplyNodeViewEdit(view, edit, true);
        EXPECT_EQ(SourceOf(view, 1, 0), (nodes::PropertyEndpoint{ 0, 0 }));
        ASSERT_EQ(view.wireOverrides.count(nodes::WireKey(1, 0)), 1u);
        EXPECT_EQ(view.wireOverrides[nodes::WireKey(1, 0)].laneX, 160);
    }

    // Pulling a wire off one input and dropping it on another is one edit: a detach and
    // a connect, undone in reverse order.
    TEST(NodeViewEdit, AMovedWireUndoesInOneStep)
    {
        nodes::NodeView view = MakeView();
        nodes::NodeViewEdit edit;
        edit.rewires.push_back({ { 1, 0 }, { 0, 0 }, {} });
        edit.rewires.push_back({ { 1, 1 }, {}, { 0, 0 } });
        nodes::ApplyNodeViewEdit(view, edit);
        EXPECT_FALSE(SourceOf(view, 1, 0).valid());
        EXPECT_EQ(SourceOf(view, 1, 1), (nodes::PropertyEndpoint{ 0, 0 }));

        nodes::ApplyNodeViewEdit(view, edit, true);
        EXPECT_EQ(SourceOf(view, 1, 0), (nodes::PropertyEndpoint{ 0, 0 }));
        EXPECT_FALSE(SourceOf(view, 1, 1).valid());
    }

    TEST(NodeViewEdit, LaneEditsRestoreNoOverridesAsNone)
    {
        nodes::NodeView view = MakeView();
        nodes::NodeViewEdit edit;
        nodes::WireRouteOverrides moved;
        moved.laneX = 200;
        edit.lanes.push_back({ nodes::WireKey(1, 0), {}, moved });
        nodes::ApplyNodeViewEdit(view, edit);
        EXPECT_EQ(view.wireOverrides[nodes::WireKey(1, 0)].laneX, 200);
        nodes::ApplyNodeViewEdit(view, edit, true);
        EXPECT_EQ(view.wireOverrides.count(nodes::WireKey(1, 0)), 0u);
    }

    // ---- Adding and removing nodes ----

    // 0 Src: out. 1 Mid: in (from Src), out. 2 Out: in (from Mid), in (from Src), out.
    // 3 Extra: in (from Out). Lanes on three wires; all four selected, Mid clicked last.
    nodes::NodeView MakeGraph()
    {
        nodes::NodeView view;
        view.nodes.resize(4);
        for (int n = 0; n < 4; ++n) view.nodes[size_t(n)].stableID = ID{ uint64_t(n + 1) };
        view.nodes[0].properties.resize(1);
        view.nodes[0].properties[0].output = true;
        view.nodes[1].properties.resize(2);
        view.nodes[1].properties[0].input  = nodes::PropertyEndpoint{ 0, 0 };
        view.nodes[1].properties[1].output = true;
        view.nodes[2].properties.resize(3);
        view.nodes[2].properties[0].input  = nodes::PropertyEndpoint{ 1, 1 };
        view.nodes[2].properties[1].input  = nodes::PropertyEndpoint{ 0, 0 };
        view.nodes[2].properties[2].output = true;
        view.nodes[3].properties.resize(1);
        view.nodes[3].properties[0].input  = nodes::PropertyEndpoint{ 2, 2 };
        view.wireOverrides[nodes::WireKey(1, 0)].laneX = 50;
        view.wireOverrides[nodes::WireKey(2, 0)].laneX = 100;
        view.wireOverrides[nodes::WireKey(3, 0)].laneX = 200;
        view.ordering = { 0, 1, 2, 3 };
        for (const nodes::NodeModel& node : view.nodes) view.selectedNodeIDs.insert(node.stableID);
        view.lastClickedNodeID = view.nodes[1].stableID;
        return view;
    }

    // Each node's inputs' sources, in order: what the wires are.
    std::vector<nodes::PropertyEndpoint> Wires(const nodes::NodeView& view)
    {
        std::vector<nodes::PropertyEndpoint> out;
        for (const nodes::NodeModel& node : view.nodes)
            for (const nodes::NodeProperty& prop : node.properties)
                if (prop.input) out.push_back(*prop.input);
        return out;
    }

    std::vector<int> Sorted(std::vector<int> v) { std::sort(v.begin(), v.end()); return v; }

    TEST(NodeViewEdit, RemovingANodeTakesItsWiresAndMovesTheRestDown)
    {
        nodes::NodeView view = MakeGraph();
        const nodes::NodeView before = view;
        const int mid[] = { 1 };
        const nodes::NodeViewEdit edit = nodes::RemoveNodesEdit(view, mid);
        ASSERT_EQ(edit.nodes.size(), 1u);
        view.hoveredWire.part  = nodes::WireKey(3, 0);
        view.wireMenuWire = nodes::WireKey(3, 0);
        view.wireHandleCache.push_back(nodes::CachedWireHandle{ .wireKey = nodes::WireKey(3, 0) });
        nodes::ApplyNodeViewEdit(view, edit);
        EXPECT_FALSE(view.hoveredWire.part) << "they named wires by the old numbers";
        EXPECT_FALSE(view.wireMenuWire);
        EXPECT_TRUE(view.wireHandleCache.empty());

        ASSERT_EQ(view.nodes.size(), 3u);
        EXPECT_EQ(view.nodes[1].stableID, before.nodes[2].stableID);
        EXPECT_EQ(Wires(view), (std::vector<nodes::PropertyEndpoint>{ {}, { 0, 0 }, { 1, 2 } }))
            << "Out loses Mid's wire, keeps Src's; Extra's now comes from node 1";
        EXPECT_EQ(view.wireOverrides.size(), 1u) << "the lanes of Mid's wires go";
        EXPECT_EQ(view.wireOverrides[nodes::WireKey(2, 0)].laneX, 200) << "Extra's moved with it";
        EXPECT_EQ(Sorted(view.ordering), (std::vector<int>{ 0, 1, 2 }));
        EXPECT_EQ(view.selectedNodeIDs.count(before.nodes[1].stableID), 0u);
        EXPECT_EQ(view.selectedNodeIDs.size(), 3u);
        EXPECT_EQ(view.lastClickedNodeID, ID::Invalid());

        nodes::ApplyNodeViewEdit(view, edit, /*undo*/ true);
        ASSERT_EQ(view.nodes.size(), 4u);
        for (size_t n = 0; n < 4; ++n)
            EXPECT_EQ(view.nodes[n].stableID, before.nodes[n].stableID) << n;
        EXPECT_EQ(Wires(view), Wires(before));
        EXPECT_EQ(view.wireOverrides, before.wireOverrides);
        EXPECT_EQ(Sorted(view.ordering), (std::vector<int>{ 0, 1, 2, 3 }));
        EXPECT_EQ(view.ordering.back(), 1) << "back in front";

        nodes::ApplyNodeViewEdit(view, edit);   // redo
        EXPECT_EQ(Wires(view), (std::vector<nodes::PropertyEndpoint>{ {}, { 0, 0 }, { 1, 2 } }));
    }

    // Several at once, in any order, repeats and strays skipped; the wires between them come
    // back too.
    TEST(NodeViewEdit, RemovingSeveralNodesAndPuttingThemBack)
    {
        nodes::NodeView view = MakeGraph();
        const nodes::NodeView before = view;
        const int some[] = { 0, 2, 2, 9, -1 };
        const nodes::NodeViewEdit edit = nodes::RemoveNodesEdit(view, some);
        ASSERT_EQ(edit.nodes.size(), 2u);
        nodes::ApplyNodeViewEdit(view, edit);
        ASSERT_EQ(view.nodes.size(), 2u);
        EXPECT_EQ(view.nodes[0].stableID, before.nodes[1].stableID);
        EXPECT_EQ(view.nodes[1].stableID, before.nodes[3].stableID);
        EXPECT_EQ(Wires(view), (std::vector<nodes::PropertyEndpoint>{ {}, {} }));
        EXPECT_TRUE(view.wireOverrides.empty());
        EXPECT_EQ(Sorted(view.ordering), (std::vector<int>{ 0, 1 }));

        nodes::ApplyNodeViewEdit(view, edit, true);
        ASSERT_EQ(view.nodes.size(), 4u);
        for (size_t n = 0; n < 4; ++n)
            EXPECT_EQ(view.nodes[n].stableID, before.nodes[n].stableID) << n;
        EXPECT_EQ(Wires(view), Wires(before));
        EXPECT_EQ(view.wireOverrides, before.wireOverrides);
    }

    // A node added in the middle moves the ones after it up, wires and all.
    TEST(NodeViewEdit, AddingANodeMovesTheRestUp)
    {
        nodes::NodeView view = MakeGraph();
        const nodes::NodeView before = view;
        nodes::NodeModel added;
        added.stableID = ID{ 9 };
        added.properties.resize(1);
        added.properties[0].input = nodes::PropertyEndpoint{ 0, 0 };   // as numbered once it's in
        const nodes::NodeViewEdit edit = nodes::AddNodeEdit(view, added, 1);
        nodes::ApplyNodeViewEdit(view, edit);

        ASSERT_EQ(view.nodes.size(), 5u);
        EXPECT_EQ(view.nodes[1].stableID, added.stableID);
        EXPECT_EQ(Wires(view), (std::vector<nodes::PropertyEndpoint>{ { 0, 0 }, { 0, 0 }, { 2, 1 }, { 0, 0 }, { 3, 2 } }));
        EXPECT_EQ(view.wireOverrides[nodes::WireKey(2, 0)].laneX, 50);
        EXPECT_EQ(view.wireOverrides[nodes::WireKey(3, 0)].laneX, 100);
        EXPECT_EQ(view.wireOverrides[nodes::WireKey(4, 0)].laneX, 200);
        EXPECT_EQ(view.wireOverrides.count(nodes::WireKey(1, 0)), 0u);
        EXPECT_EQ(view.ordering, (std::vector<int>{ 0, 2, 3, 4, 1 })) << "the new one in front";

        nodes::ApplyNodeViewEdit(view, edit, true);
        EXPECT_EQ(view.nodes.size(), 4u);
        EXPECT_EQ(Wires(view), Wires(before));
        EXPECT_EQ(view.wireOverrides, before.wireOverrides);
        EXPECT_EQ(view.ordering, before.ordering);
    }

    // At -1 or past the end it goes last; with a rewire into it, wired in the same step.
    TEST(NodeViewEdit, AddingANodeLastAndWiringIt)
    {
        nodes::NodeView view = MakeGraph();
        nodes::NodeModel added;
        added.properties.resize(1);
        added.properties[0].input = nodes::PropertyEndpoint{};
        EXPECT_EQ(nodes::AddNodeEdit(view, added, 99).nodes[0].index, 4);
        EXPECT_EQ(nodes::AddNodeEdit(view, added, 4).nodes[0].index, 4);
        nodes::NodeViewEdit edit = nodes::AddNodeEdit(view, added);
        ASSERT_EQ(edit.nodes.size(), 1u);
        EXPECT_EQ(edit.nodes[0].index, 4);
        EXPECT_TRUE(edit.nodes[0].added);
        edit.rewires.push_back({ .input = { 4, 0 }, .from = {}, .to = { 2, 2 } });
        nodes::ApplyNodeViewEdit(view, edit);
        EXPECT_EQ(*view.nodes[4].properties[0].input, (nodes::PropertyEndpoint{ 2, 2 }));
        nodes::ApplyNodeViewEdit(view, edit, true);
        EXPECT_EQ(view.nodes.size(), 4u);
        EXPECT_EQ(Wires(view), Wires(MakeGraph()));
    }

    // A reroute on a wire: the wire runs into it and on out of it; undone, as it was.
    TEST(NodeViewEdit, ARerouteOnAWire)
    {
        nodes::NodeView view = MakeGraph();
        const nodes::NodeView before = view;
        view.nodes[1].properties[1].socketColor = { 0.2f, 0.4f, 0.6f, 1.0f };
        const nodes::NodeViewEdit edit = nodes::RerouteWireEdit(view, nodes::WireKey(2, 0), ID{ 42 }, { 240, 96 });
        ASSERT_EQ(edit.nodes.size(), 1u);
        nodes::ApplyNodeViewEdit(view, edit);

        ASSERT_EQ(view.nodes.size(), 5u);
        const nodes::NodeModel& reroute = view.nodes[4];
        EXPECT_TRUE(reroute.reroute);
        EXPECT_EQ(reroute.stableID, ID{ 42 });
        EXPECT_EQ(reroute.pos, (int2{ 240, 96 }));
        ASSERT_EQ(reroute.properties.size(), 1u);
        EXPECT_EQ(*reroute.properties[0].input, (nodes::PropertyEndpoint{ 1, 1 })) << "from the wire's output";
        EXPECT_TRUE(reroute.properties[0].output);
        EXPECT_EQ(reroute.properties[0].socketColor.b, 0.6f) << "in its color";
        EXPECT_EQ(*view.nodes[2].properties[0].input, (nodes::PropertyEndpoint{ 4, 0 })) << "on to the input";
        EXPECT_EQ(view.wireOverrides.count(nodes::WireKey(2, 0)), 0u) << "its lanes go";
        EXPECT_EQ(view.wireOverrides.size(), before.wireOverrides.size() - 1);

        nodes::ApplyNodeViewEdit(view, edit, true);
        EXPECT_EQ(view.nodes.size(), 4u);
        EXPECT_EQ(Wires(view), Wires(before));
        EXPECT_EQ(view.wireOverrides, before.wireOverrides);

        // A wire without lanes: no lane change.
        EXPECT_TRUE(nodes::RerouteWireEdit(view, nodes::WireKey(2, 1), ID{ 43 }, {}).lanes.empty());
    }

    TEST(NodeViewEdit, NoRerouteWhereThereIsNoWire)
    {
        nodes::NodeView view = MakeGraph();
        view.nodes[3].properties[0].input = nodes::PropertyEndpoint{};
        EXPECT_TRUE(nodes::RerouteWireEdit(view, nodes::WireKey(3, 0), ID{ 1 }, {}).empty()) << "an unwired input";
        EXPECT_TRUE(nodes::RerouteWireEdit(view, nodes::WireKey(0, 0), ID{ 1 }, {}).empty()) << "not an input";
        EXPECT_TRUE(nodes::RerouteWireEdit(view, nodes::WireKey(9, 0), ID{ 1 }, {}).empty()) << "no such node";
        EXPECT_TRUE(nodes::RerouteWireEdit(view, nodes::WireKey(2, 7), ID{ 1 }, {}).empty()) << "no such row";
        view.nodes[2].properties[0].input = nodes::PropertyEndpoint{ 9, 0 };
        EXPECT_TRUE(nodes::RerouteWireEdit(view, nodes::WireKey(2, 0), ID{ 1 }, {}).empty()) << "a source that isn't there";
        view.nodes[2].properties[0].input = nodes::PropertyEndpoint{ 1, 5 };
        EXPECT_TRUE(nodes::RerouteWireEdit(view, nodes::WireKey(2, 0), ID{ 1 }, {}).empty()) << "a source row that isn't there";
    }

    // A reroute taken out: what it fed takes from what fed it, the nodes after it move down;
    // undone, the reroute and its wires are back.
    TEST(NodeViewEdit, RemovingARerouteKeepsItsWireRunning)
    {
        // 0 Src: out. 1 R (reroute): in from Src, out. 2 A: in from R. 3 B: in from R.
        nodes::NodeView view;
        view.nodes.resize(4);
        view.nodes[0].properties.resize(1);
        view.nodes[0].properties[0].output = true;
        view.nodes[1].reroute = true;
        view.nodes[1].properties.push_back(nodes::NodeProperty{ .input = nodes::PropertyEndpoint{ 0, 0 }, .output = true });
        view.nodes[2].properties.push_back(nodes::NodeProperty{ .input = nodes::PropertyEndpoint{ 1, 0 } });
        view.nodes[3].properties.push_back(nodes::NodeProperty{ .input = nodes::PropertyEndpoint{ 1, 0 } });
        view.wireOverrides[nodes::WireKey(2, 0)].laneX = 80;
        view.ordering = { 0, 1, 2, 3 };
        const nodes::NodeView before = view;

        const nodes::NodeViewEdit edit = nodes::RemoveRerouteEdit(view, 1);
        nodes::ApplyNodeViewEdit(view, edit);
        ASSERT_EQ(view.nodes.size(), 3u);
        EXPECT_EQ(Wires(view), (std::vector<nodes::PropertyEndpoint>{ { 0, 0 }, { 0, 0 } })) << "A and B take from Src";
        EXPECT_TRUE(view.wireOverrides.empty()) << "its wires' lanes go";

        nodes::ApplyNodeViewEdit(view, edit, true);
        ASSERT_EQ(view.nodes.size(), 4u);
        EXPECT_TRUE(view.nodes[1].reroute);
        EXPECT_EQ(Wires(view), Wires(before));
        EXPECT_EQ(view.wireOverrides, before.wireOverrides);

        // Fed from a node after it: that one moves down too.
        nodes::NodeView later = before;
        later.nodes[1].properties[0].input = nodes::PropertyEndpoint{ 3, 1 };
        later.nodes[3].properties.push_back(nodes::NodeProperty{ .output = true });
        later.nodes[3].properties[0].input = nodes::PropertyEndpoint{};
        nodes::ApplyNodeViewEdit(later, nodes::RemoveRerouteEdit(later, 1));
        EXPECT_EQ(Wires(later), (std::vector<nodes::PropertyEndpoint>{ { 2, 1 }, {} })) << "A takes from B, now node 2";
    }

    TEST(NodeViewEdit, RemovingARerouteThatNothingFeeds)
    {
        nodes::NodeView view;
        view.nodes.resize(2);
        view.nodes[0].reroute = true;
        view.nodes[0].properties.push_back(nodes::NodeProperty{ .input = nodes::PropertyEndpoint{}, .output = true });
        view.nodes[1].properties.push_back(nodes::NodeProperty{ .input = nodes::PropertyEndpoint{ 0, 0 } });
        const nodes::NodeViewEdit edit = nodes::RemoveRerouteEdit(view, 0);
        EXPECT_TRUE(edit.rewires.empty());
        nodes::ApplyNodeViewEdit(view, edit);
        ASSERT_EQ(view.nodes.size(), 1u);
        EXPECT_FALSE(view.nodes[0].properties[0].input->valid()) << "what it fed is unwired";

        nodes::NodeView none;
        none.nodes.resize(1);
        EXPECT_TRUE(nodes::RemoveRerouteEdit(none, 0).empty()) << "not a reroute";
        EXPECT_TRUE(nodes::RemoveRerouteEdit(none, 1).empty());
        EXPECT_TRUE(nodes::RemoveRerouteEdit(none, -1).empty());
        none.nodes[0].reroute = true;
        EXPECT_FALSE(nodes::RemoveRerouteEdit(none, 0).empty()) << "a reroute without rows still goes";
    }

    TEST(NodeViewEdit, RemovingNothingIsNoEdit)
    {
        const nodes::NodeView view = MakeGraph();
        const int none[] = { 4, -1 };
        EXPECT_TRUE(nodes::RemoveNodesEdit(view, none).empty());
        EXPECT_TRUE(nodes::RemoveNodesEdit(view, {}).empty());
        EXPECT_FALSE(nodes::AddNodeEdit(view, nodes::NodeModel{}).empty());
    }

    TEST(NodeViewEdit, CommitAppliesAndReportsOnce)
    {
        nodes::NodeView view = MakeView();
        std::vector<nodes::NodeViewEdit> reported;
        view.onEdit = [&](const nodes::NodeViewEdit& e) { reported.push_back(e); };

        nodes::CommitNodeViewEdit(view, nodes::DisconnectEdit(view, { 1, 0 }));
        EXPECT_FALSE(SourceOf(view, 1, 0).valid());
        ASSERT_EQ(reported.size(), 1u);
        ASSERT_EQ(reported[0].rewires.size(), 1u);
        EXPECT_EQ(reported[0].rewires[0].from, (nodes::PropertyEndpoint{ 0, 0 }));

        nodes::CommitNodeViewEdit(view, nodes::NodeViewEdit{});
        EXPECT_EQ(reported.size(), 1u) << "an empty edit isn't reported";
    }
}
