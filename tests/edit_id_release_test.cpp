// What an edit gives back as it leaves the undo history: the static IDs that only the side
// of it not in effect holds. Done, the items its undo would bring back; undone, the items
// its redo would add. IDs both sides hold stay.

#include <gtest/gtest.h>

#include <gui_curves/gui_curve_types.h>
#include <gui_nodes/gui_node_view_helpers.h>
#include <gui_core/gui_id_manager.h>
#include <gui_curves/gui_curves.h>
#include <gui_nodes/gui_nodes.h>

#include <vector>

namespace tachyon
{
    namespace
    {
        curves::Curve KeysCurve(std::vector<ID> keys)
        {
            curves::Curve curve;
            for (ID key : keys) curve.keys.push_back({ .stableID = key });
            return curve;
        }

        // A preset swaps a curve's keys for new ones.
        TEST(EditIDRelease, ACurveEditGivesBackTheKeysOnlyOneSideHas)
        {
            IDManager ids;
            const ID before = ids.CreateStaticID(), after = ids.CreateStaticID(), both = ids.CreateStaticID();
            curves::CurveEdit edit;
            edit.changes.push_back({ .channel = 0, .from = KeysCurve({ before, both }), .to = KeysCurve({ after, both }) });

            IDManager undoneIDs = ids;
            curves::ReleaseCurveEditIDs(ids, edit, /*undone*/ false);
            EXPECT_FALSE(ids.IsStaticIDValid(before));
            EXPECT_TRUE(ids.IsStaticIDValid(after));
            EXPECT_TRUE(ids.IsStaticIDValid(both));

            curves::ReleaseCurveEditIDs(undoneIDs, edit, /*undone*/ true);
            EXPECT_TRUE(undoneIDs.IsStaticIDValid(before));
            EXPECT_FALSE(undoneIDs.IsStaticIDValid(after));
            EXPECT_TRUE(undoneIDs.IsStaticIDValid(both));
        }

        TEST(EditIDRelease, ANodeViewEditGivesBackItsNodesFramesAndTransitions)
        {
            IDManager ids;
            const ID node = ids.CreateStaticID(), frame = ids.CreateStaticID(), transition = ids.CreateStaticID();
            const ID addedNode = ids.CreateStaticID();
            nodes::NodeViewEdit edit;
            nodes::NodeModel removed;  removed.stableID = node;
            nodes::NodeModel added;    added.stableID   = addedNode;
            edit.nodes.push_back({ .index = 0, .added = false, .node = removed });
            edit.nodes.push_back({ .index = 3, .added = true,  .node = added });
            edit.frames.push_back({ .index = 0, .added = false, .frame = nodes::NodeFrame{ .stableID = frame } });
            edit.transitions.push_back({ .index = 0, .added = false, .transition = nodes::StateTransition{ .stableID = transition } });
            edit.initial = nodes::NodeViewEdit::Initial{ .from = node, .to = ID::Invalid() };   // names a state, holds nothing

            IDManager undoneIDs = ids;
            nodes::ReleaseNodeViewEditIDs(ids, edit, /*undone*/ false);
            EXPECT_FALSE(ids.IsStaticIDValid(node));
            EXPECT_FALSE(ids.IsStaticIDValid(frame));
            EXPECT_FALSE(ids.IsStaticIDValid(transition));
            EXPECT_TRUE(ids.IsStaticIDValid(addedNode));

            nodes::ReleaseNodeViewEditIDs(undoneIDs, edit, /*undone*/ true);
            EXPECT_EQ(undoneIDs.GetStaticIDCount(), 3u);
            EXPECT_FALSE(undoneIDs.IsStaticIDValid(addedNode));
        }
    }
}
