// Wires between the same two nodes get their default corridor lanes spread apart
// (ComputeWireLaneOffsets and nodes::WireRouteOverrides::lane in gui_node_view_helpers).

#include <gtest/gtest.h>

#include <gui_nodes/gui_node_view_helpers.h>
#include <gui_nodes/gui_nodes.h>

#include <vector>

namespace
{
    using namespace tachyon;

    // Node 0 has `wires` outputs; node 1 has as many inputs, each wired to the matching output.
    nodes::NodeView WiredPair(int wires)
    {
        nodes::NodeView view;
        view.nodes.resize(2);
        view.nodes[0].properties.resize(size_t(wires));
        view.nodes[1].properties.resize(size_t(wires));
        for (int i = 0; i < wires; ++i)
        {
            view.nodes[0].properties[size_t(i)].output = true;
            view.nodes[1].properties[size_t(i)].input  = nodes::PropertyEndpoint{ 0, i };
        }
        return view;
    }

    std::vector<int32_t> Offsets(const nodes::NodeView& view, int wires)
    {
        const auto offsets = nodes::ComputeWireLaneOffsets(view);
        std::vector<int32_t> result;
        for (int i = 0; i < wires; ++i)
        {
            const auto it = offsets.find(nodes::WireKey(1, i));
            result.push_back(it != offsets.end() ? it->second.offset : 999);
        }
        return result;
    }

    TEST(NodeViewLaneOffset, SpreadsWiresBetweenTheSameNodes)
    {
        EXPECT_EQ(Offsets(WiredPair(1), 1), (std::vector<int32_t>{ 0 }));
        EXPECT_EQ(Offsets(WiredPair(2), 2), (std::vector<int32_t>{ 0, -1 }));
        EXPECT_EQ(Offsets(WiredPair(3), 3), (std::vector<int32_t>{ 1, 0, -1 }));
        EXPECT_EQ(Offsets(WiredPair(4), 4), (std::vector<int32_t>{ 1, 0, -1, -2 }));
        EXPECT_EQ(Offsets(WiredPair(5), 5), (std::vector<int32_t>{ 2, 1, 0, -1, -2 }));
    }

    // Wires running up (the target node above the source) take the lanes in reverse, so
    // they nest instead of crossing: the top wire turns first.
    TEST(NodeViewLaneOffset, WiresRunningUpTakeTheLanesInReverse)
    {
        nodes::NodeView view = WiredPair(3);
        view.nodes[0].pos = { 0, 200 };
        view.nodes[1].pos = { 300, 0 };
        EXPECT_EQ(Offsets(view, 3), (std::vector<int32_t>{ -1, 0, 1 }));
        view.nodes[1].pos = { 300, 400 };
        EXPECT_EQ(Offsets(view, 3), (std::vector<int32_t>{ 1, 0, -1 })) << "running down, as before";
    }

    TEST(NodeViewLaneOffset, WiresToDifferentNodesAreSeparateGroups)
    {
        nodes::NodeView view;
        view.nodes.resize(3);
        view.nodes[0].properties.resize(2);
        view.nodes[1].properties.resize(1);
        view.nodes[2].properties.resize(1);
        view.nodes[1].properties[0].input = nodes::PropertyEndpoint{ 0, 0 };
        view.nodes[2].properties[0].input = nodes::PropertyEndpoint{ 0, 1 };
        const auto offsets = nodes::ComputeWireLaneOffsets(view);
        EXPECT_EQ(offsets.at(nodes::WireKey(1, 0)).offset, 0);
        EXPECT_EQ(offsets.at(nodes::WireKey(2, 0)).offset, 0);
    }

    // An input still naming a removed node (the app erased from `nodes` directly) gets no
    // lane, and the others are unaffected.
    TEST(NodeViewLaneOffset, AWireFromARemovedNodeIsSkipped)
    {
        nodes::NodeView view = WiredPair(2);
        view.nodes[1].properties[1].input = nodes::PropertyEndpoint{ 7, 0 };
        const auto offsets = nodes::ComputeWireLaneOffsets(view);
        EXPECT_EQ(offsets.size(), 1u);
        EXPECT_EQ(offsets.at(nodes::WireKey(1, 0)).offset, 0);
    }

    TEST(NodeViewLaneOffset, MovesTheDefaultCorridorLaneByGridSteps)
    {
        constexpr int32_t grid = 20;
        const IntRect src{ 0,   0, 180, 80 };
        const IntRect tgt{ 300, 200, 180, 80 };
        const int2 outPt{ 174, 40 }, inPt{ 306, 240 };
        auto laneX = [&](int32_t offset) {
            nodes::WireRouteOverrides o;
            o.lane.offset = offset;
            return nodes::BuildWireRoute(outPt, inPt, src, tgt, grid, {}, o).points[1].x;
        };
        EXPECT_EQ(laneX(1),  laneX(0) + grid);
        EXPECT_EQ(laneX(-1), laneX(0) - grid);
        EXPECT_LE(laneX(-100), src.Max(0) + grid) << "stays in the corridor";
        EXPECT_GE(laneX(-100), src.Max(0));
    }

    TEST(NodeViewLaneOffset, APinnedLaneIgnoresTheOffset)
    {
        nodes::WireRouteOverrides o;
        o.laneX      = 240;
        o.lane.offset = 2;
        const auto route = nodes::BuildWireRoute({ 174, 40 }, { 306, 240 }, { 0, 0, 180, 80 }, { 300, 200, 180, 80 }, 20, {}, o);
        EXPECT_EQ(route.points[1].x, 240);
    }

    // A wire dragged over an input counts as connected: it takes its place in the group,
    // and the wire it would replace on that input drops out.
    TEST(NodeViewLaneOffset, ADraggedWireCountsAsConnected)
    {
        nodes::NodeView view = WiredPair(2);
        view.nodes[0].properties.resize(3);
        view.nodes[1].properties.resize(3);
        view.nodes[1].properties[2].input = nodes::PropertyEndpoint{};   // free input

        const auto offsets = nodes::ComputeWireLaneOffsets(view, nodes::PropertyEndpoint{ 0, 2 }, nodes::PropertyEndpoint{ 1, 2 });
        EXPECT_EQ(offsets.at(nodes::WireKey(1, 0)).offset,  1);
        EXPECT_EQ(offsets.at(nodes::WireKey(1, 1)).offset,  0);
        EXPECT_EQ(offsets.at(nodes::WireKey(1, 2)).offset, -1) << "the dragged wire";
    }

    TEST(NodeViewLaneOffset, ADraggedWireReplacesTheInputsWire)
    {
        nodes::NodeView view = WiredPair(2);
        view.nodes[0].properties.resize(3);
        // Output 2 dragged onto input 1, which output 1 feeds now.
        const auto offsets = nodes::ComputeWireLaneOffsets(view, nodes::PropertyEndpoint{ 0, 2 }, nodes::PropertyEndpoint{ 1, 1 });
        EXPECT_EQ(offsets.at(nodes::WireKey(1, 0)).offset,  0);
        EXPECT_EQ(offsets.at(nodes::WireKey(1, 1)).offset, -1);
        EXPECT_EQ(offsets.size(), 2u);
    }

    TEST(NodeViewLaneOffset, ADraggedWireFromAWiredOutputKeepsItsOtherWires)
    {
        nodes::NodeView view = WiredPair(2);
        view.nodes[1].properties.resize(3);
        view.nodes[1].properties[2].input = nodes::PropertyEndpoint{};
        // Output 0 (wired to input 0) dragged onto input 2: outputs fan out, so input 0 keeps it.
        const auto offsets = nodes::ComputeWireLaneOffsets(view, nodes::PropertyEndpoint{ 0, 0 }, nodes::PropertyEndpoint{ 1, 2 });
        EXPECT_EQ(offsets.at(nodes::WireKey(1, 0)).offset,  1);
        EXPECT_EQ(offsets.at(nodes::WireKey(1, 1)).offset,  0);
        EXPECT_EQ(offsets.at(nodes::WireKey(1, 2)).offset, -1);
    }
}
