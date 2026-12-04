#pragma once

#include <gui_nodes/gui_node_view_types.h>   // NodeModel, NodeView

#include <gui_core/gui_base_types.h>
#include <gui_core/gui_id.h>
#include <gui_core/gui_id_manager.h>

#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace tachyon
{
    class CustomDrawContext;
    struct LineStyle;
}

namespace tachyon::nodes
{
    /// @addtogroup controls_nodes
    /// @{


    /// The element a view last built for the node, frame or transition `stableID` names: its
    /// stable ID scoped to the view's canvas, so another view of the graph has its own.
    inline ID NodeElementID(const NodeViewState& view, ID stableID) { return IDManager::ScopedID(view.canvasID, stableID); }

    /// The node view's zoom (1 = 100%).
    float NodeViewZoom(ConstNodeViewRef view);
    /// Zooms by `factor` around `pivot` (pixels from the canvas centre), within the view's
    /// minZoom..maxZoom.
    void  ZoomNodeView(NodeViewRef view, float factor, int2 pivot = {});
    /// Centres the view on canvas point `center` at `zoom` (clamped to minZoom..maxZoom).
    void  SetNodeViewCenter(NodeViewRef view, float2 center, float zoom);
    /// Centres and zooms the view on all nodes.
    void  FrameAllNodes(NodeViewRef view);
    /// Centres and zooms the view on the nodes at `indices` (ones out of range skipped); none
    /// leaves the view as it is. Never past 100%, so a small group shows at its own size.
    void  FrameNodes(NodeViewRef view, std::span<const int> indices);
    /// Centres and zooms the view on the selected nodes, and in a state machine the states
    /// a selected transition joins; on all of them when none is selected (Home, the Fit button).
    void  FrameSelectedNodes(NodeViewRef view);
    /// Pans the view, at the same zoom, by as little as brings node `nodeIdx` inside it with
    /// `margin` pixels to spare; a node larger than the view shows its top-left.
    void  ScrollNodeIntoView(NodeViewRef view, int nodeIdx, int32_t margin);

    /// Infinite background dot grid for a pan/zoom canvas, drawn from a CustomDrawContext
    /// callback in the canvas's layout space (node.pos space): a dot on every grid point.
    /// `dotSize` is the dot's diameter; 2 gives one crisp pixel. The pitch doubles per
    /// zoom-out octave, so on-screen density stays roughly constant.
    ///
    ///   baseGridSize : pitch in layout pixels at 1:1 zoom. <= 0 draws nothing.
    ///   originOffset : a point the lattice passes through. Pass
    ///                  ElementRect().position - ElementInnerRect().position to align
    ///                  with children positioned relative to the border box.
    ///   clipCurrent  : optional extra clip in the CURRENT space. The scissor is the
    ///                  border box, so pass ElementInnerRect() to keep out of the padding.
    void RenderCanvasGrid(CustomDrawContext& ctx, int32_t baseGridSize,
                          color4f dotColor, float dotSize, int2 originOffset = {},
                          IntRect clipCurrent = {});

    // --- Canvas grid lattice ----------------------------------------------
    // Lines fall on origin + k*grid; snap to the line at-or-below / at-or-above /
    // nearest a value. grid must be > 0.

    /// `a` / `b` rounded toward negative infinity.
    constexpr int32_t FloorDiv(int32_t a, int32_t b)
    {
        int32_t q = a / b, r = a % b;
        if (r != 0 && ((r < 0) != (b < 0))) --q;
        return q;
    }
    /// The grid line (`origin` + k x `grid`) at or below `v`; `grid` must be > 0.
    constexpr int32_t GridLineLE(int32_t v, int32_t origin, int32_t grid)
    {
        return origin + FloorDiv(v - origin, grid) * grid;
    }
    /// The grid line (`origin` + k x `grid`) at or above `v`; `grid` must be > 0.
    constexpr int32_t GridLineGE(int32_t v, int32_t origin, int32_t grid)
    {
        const int32_t d = GridLineLE(v, origin, grid);
        return (d == v) ? d : d + grid;
    }
    /// The grid line (`origin` + k x `grid`) nearest `v`, ties going down; `grid` must be > 0.
    constexpr int32_t GridLineNearest(int32_t v, int32_t origin, int32_t grid)
    {
        const int32_t d = GridLineLE(v, origin, grid);
        return ((v - d) * 2 <= grid) ? d : d + grid;
    }

    /// Orthogonal route for a wire from an output socket (`outPt`, on `srcRect`'s right edge)
    /// to an input socket (`inPt`, on `tgtRect`'s left edge), with bends on the grid and clear
    /// of both bodies:
    ///   - a horizontal corridor between the bodies -> one vertical lane in it;
    ///   - else a vertical gap between them          -> detour through the gap;
    ///   - else (side-by-side)                       -> around the nearer outside edge.
    /// `grid` <= 0 or an empty rect gives a plain elbow. `overrides` pin interior lanes,
    /// clamped so they never cross a body; `overrides.lane` spreads the unpinned lanes of
    /// wires between the same two nodes so they nest.
    /// All coordinates share one space (node.pos space).
    WireRoute BuildWireRoute(int2 outPt, int2 inPt,
                             IntRect srcRect, IntRect tgtRect,
                             int32_t grid, int2 gridOrigin,
                             const WireRouteOverrides& overrides = {});

    /// A curved wire from `outPt` to `inPt`, leaving the output to the right and entering the
    /// input from the left. Its control points are half the horizontal distance out (at
    /// least `reach`), so a wire running backwards loops round. The route's points are the
    /// four a curved line is drawn from (WireCurvePoint), and it has no handles.
    WireRoute BuildCurvedWireRoute(int2 outPt, int2 inPt, int32_t reach);

    /// The point at `t` (0 to 1) along the curve the renderer draws for a line with points
    /// p0, p1, p2, p3: two quadratic Beziers, p0-p1-m and m-p2-p3, where m is halfway
    /// between p1 and p2.
    float2 WireCurvePoint(int2 p0, int2 p1, int2 p2, int2 p3, float t);

    /// Stable key for a wire, identified by its target (input) endpoint - each input carries
    /// at most one incoming wire. Keys the per-wire lane overrides and drag handles.
    constexpr uint32_t WireKey(int targetNode, int targetProp)
    {
        return ((uint32_t)targetNode << 16) | (uint32_t)(uint16_t)targetProp;
    }

    /// The input a WireKey names.
    constexpr PropertyEndpoint WireInput(uint32_t wireKey)
    {
        return { int(wireKey >> 16), int(wireKey & 0xFFFFu) };
    }

    /// The wire within `tolerance` of point `p` (the closest when several are); none when no
    /// wire is. Points and tolerance share the wires' space.
    std::optional<uint32_t> WireAt(std::span<const DrawnWire> wires, int2 p, float tolerance);

    // Edits: the node view makes its changes through these, so what it reports is what it did.

    /// Redoes `edit` (its `to` values), or with `undo` restores its `from` values.
    void ApplyNodeViewEdit(NodeViewRef view, const NodeViewEdit& edit, bool undo = false);
    /// Applies `edit` and reports it to view.graph.onEdit.
    void CommitNodeViewEdit(NodeViewRef view, const NodeViewEdit& edit);
    /// Releases the static IDs of the nodes, frames and transitions only the side of `edit`
    /// not in effect holds: done, what its undo would bring back; `undone`, what its redo
    /// would add. For the edit's step leaving the undo history (UndoHistory::Step::drop).
    void ReleaseNodeViewEditIDs(IDManager& ids, const NodeViewEdit& edit, bool undone);
    /// An edit that wires `output` into `input`; the input's old wire goes, the output keeps
    /// its others.
    NodeViewEdit ConnectEdit(ConstNodeViewRef view, PropertyEndpoint output, PropertyEndpoint input);
    /// An edit that removes the wire into `input`, with its lane overrides.
    NodeViewEdit DisconnectEdit(ConstNodeViewRef view, PropertyEndpoint input);
    /// An edit that adds `node` at `index` (-1, or past the end: last), drawn in front of the
    /// others. The nodes from `index` on move up one, and the wires, lanes and z-order with
    /// them. Its own inputs name nodes as they're numbered once it's in. To wire it to
    /// another node in the same step, add that Rewire to the edit (the node is added first):
    ///
    ///     NodeViewEdit edit = AddNodeEdit(view, std::move(node));
    ///     edit.rewires.push_back({ .input = { added, 0 }, .from = {}, .to = output });
    NodeViewEdit AddNodeEdit(ConstNodeViewRef view, NodeModel node, int index = -1);
    /// An edit that removes the nodes at `indices` (in any order; ones out of range and
    /// repeats are skipped), with every wire into or out of them and those wires' lanes. The
    /// nodes after each move down, and the wires, lanes and z-order with them; undone, all of
    /// it comes back. A removed node's stableID is the host's to keep while the edit can be
    /// undone.
    NodeViewEdit RemoveNodesEdit(ConstNodeViewRef view, std::span<const int> indices);
    /// An edit that puts a reroute (NodeModel::reroute) on the wire `wireKey` (the WireKey of
    /// its input): the wire then runs from its output into the new reroute, and on from it
    /// into the input. The reroute takes `stableID`, which the host keeps as for its other
    /// nodes, and `pos` (its square's top-left; a multiple of the grid puts the dot on a grid
    /// point). The wire's lane overrides go. Empty when there's no such wire.
    NodeViewEdit RerouteWireEdit(ConstNodeViewRef view, uint32_t wireKey, ID stableID, int2 pos);
    /// An edit that takes the reroute at `node` out, with its wire running on as it did
    /// through it: every input it fed then takes from the output that fed it (or nothing,
    /// when nothing did). The lanes of its wires go. Empty when `node` isn't a reroute.
    NodeViewEdit RemoveRerouteEdit(ConstNodeViewRef view, int node);
    /// An edit that adds `frame` at `index` (-1, or past the end: last, in front of the other
    /// frames, still behind every node). The frames from `index` on move up one.
    NodeViewEdit AddFrameEdit(ConstNodeViewRef view, NodeFrame frame, int index = -1);
    /// An edit that removes the frames at `indices` (in any order; ones out of range and
    /// repeats are skipped). The nodes in them stay. A removed frame's stableID is the host's
    /// to keep while the edit can be undone.
    NodeViewEdit RemoveFramesEdit(ConstNodeViewRef view, std::span<const int> indices);
    /// A frame round the nodes at `indices`, as the view last laid them out: a grid cell of
    /// room on each side, and the title bar above them. On the grid when snapToGrid is. Its
    /// stableID, title and color are the caller's to set. Empty (zero size) without nodes.
    ///
    ///     NodeFrame frame = FrameAroundNodes(view, selected);
    ///     frame.stableID = idManager.CreateStaticID();
    ///     frame.title    = "Lighting";
    ///     CommitNodeViewEdit(view, AddFrameEdit(view, std::move(frame)));
    NodeFrame FrameAroundNodes(ConstNodeViewRef view, std::span<const int> indices);
    /// An edit that puts the selected nodes and frames in `frame`: its place and size are set
    /// round them as FrameAroundNodes sets them (a collapsed frame counts at its open size),
    /// and it goes behind the selected frames so they stay in front of it. Its stableID,
    /// title and color are the caller's. Empty when nothing is selected.
    ///
    ///     CommitNodeViewEdit(view, GroupSelectionEdit(view, NodeFrame{
    ///         .stableID = idManager.CreateStaticID(), .title = "Group" }));
    NodeViewEdit GroupSelectionEdit(ConstNodeViewRef view, NodeFrame frame);
    /// The nodes (indices) frame `frame` holds, which move with it: those lying wholly inside
    /// it as the view last laid them out, or, collapsed, those it held when it collapsed.
    std::vector<int> NodesInFrame(ConstNodeViewRef view, int frame);
    /// An edit that collapses frame `frame` (or expands it), noting what it holds as it
    /// collapses (NodeFrame::members). Empty when it's that already, or there's no such frame.
    NodeViewEdit CollapseFrameEdit(ConstNodeViewRef view, int frame, bool collapse);
    /// The frame whose title bar holds `canvasPos` (node.pos space), the frontmost when
    /// several do; -1 when none does.
    int FrameTitleAtCanvasPos(ConstNodeViewRef view, float2 canvasPos);
    /// Starts renaming frame `frame` as a double-click on its title does: a field over the
    /// title bar, with the focus in it, from the next RenderNodeView. For a "Rename" menu item.
    void RenameFrame(NodeViewRef view, int frame);

    /// @name State machines (NodeViewKind::StateMachine)
    ///@{
    /// An edit that adds `transition` at `index` (-1, or past the end: last). Its stableID is
    /// the caller's, kept as a node's.
    ///
    ///     CommitNodeViewEdit(view, AddTransitionEdit(view, StateTransition{
    ///         .stableID = idManager.CreateStaticID(), .from = patrol, .to = chase, .label = "sees player" }));
    NodeViewEdit AddTransitionEdit(ConstNodeViewRef view, StateTransition transition, int index = -1);
    /// An edit that removes the transitions with these stableIDs (unknown ones are skipped).
    NodeViewEdit RemoveTransitionsEdit(ConstNodeViewRef view, std::span<const ID> transitions);
    /// An edit that makes `state` (a stableID; Invalid: none) the initial state. Empty when it
    /// is already.
    NodeViewEdit SetInitialStateEdit(ConstNodeViewRef view, ID state);
    /// Index of the transition with `stableID` in view.graph.transitions; -1 when there's none.
    int TransitionIndex(ConstNodeViewRef view, ID stableID);
    /// Index of the node with `stableID` in view.graph.nodes; -1 when there's none.
    int NodeIndex(ConstNodeViewRef view, ID stableID);
    /// Starts relabelling transition `transition` as a double-click on it does: a field on its
    /// arrow, with the focus in it, from the next RenderNodeView. For a "Rename" menu item.
    void RenameTransition(NodeViewRef view, int transition);
    /// Starts a transition from state `node` without a drag: it follows the pointer until a
    /// click on a state (the same one too) adds it; a click elsewhere or Escape drops it. The
    /// state's menu offers it ("Add transition"); for a key or a menu of the app's.
    void StartTransition(NodeViewRef view, int node);

    /// A transition's arrow, in node.pos space, between the states as last laid out.
    struct TransitionPath
    {
        int2  from {}, to {};     ///< where it leaves its state's edge and where its head touches the other's
        bool  loop = false;       ///< a state to itself: a curve over its top, shaped by c1 and c2 (as RenderLine draws four points)
        int2  c1 {}, c2 {};
        int2  labelAt {};         ///< half way along it (a loop's top)
        bool  valid = false;      ///< false: a state is missing, or not laid out yet
    };
    /// The arrow of `transition`: a straight line between the two states' edges, aimed from
    /// centre to centre; when the states are joined both ways, each arrow runs `gap` pixels to
    /// its own side, so the pair sits side by side. A loop rises `loopSize` above its state.
    TransitionPath StateTransitionPath(ConstNodeViewRef view, const StateTransition& transition, int32_t gap, int32_t loopSize);
    /// Where the middle of a label `size` big goes on `path`: half way along it and beside it,
    /// `margin` clear of the line, on the arrow's right as it runs, so the two of a pair both
    /// ways sit on opposite sides; over the top of a loop.
    int2 TransitionLabelCentre(const TransitionPath& path, int2 size, int32_t margin);
    /// The transition whose arrow passes within `tolerance` of `canvasPos` (node.pos space),
    /// the closest when several do, or whose label (view.state.transitionLabelBoxes) holds it; none
    /// when there's no such transition.
    std::optional<ID> TransitionAt(ConstNodeViewRef view, float2 canvasPos, float tolerance, int32_t gap, int32_t loopSize);
    ///@}

    /// Default lane offsets (grid steps) for wires between the same two nodes, so their
    /// lanes don't coincide: k wires, in input order, get (k-1)/2 counting down by one
    /// (one wire: 0; two: 0,-1; three: 1,0,-1; four: 1,0,-1,-2), so wires running down
    /// nest instead of crossing. Wires running up (target node above the source) get them
    /// in reverse, for the same reason. Also each wire's index in its group and the group's
    /// size, for the detour routes. Keyed by WireKey.
    /// A dragged wire (`pendingOut` -> `pendingIn`, both valid) counts as connected, under
    /// `pendingIn`'s key, replacing that input's wire.
    std::unordered_map<uint32_t, WireLane> ComputeWireLaneOffsets(ConstNodeViewRef view,
                                                                  PropertyEndpoint pendingOut = {},
                                                                  PropertyEndpoint pendingIn  = {});

    /// A wire being dragged from an output: routed as the connection it would make when it is
    /// over an input that accepts it (`inPt` on `tgtRect`), else to `cursor` as if an input
    /// sat there.
    WireRoute BuildPendingWireRoute(int2 outPt, IntRect srcRect, int2 cursor,
                                    std::optional<int2> inPt, IntRect tgtRect,
                                    int32_t grid, int2 gridOrigin, WireLane lane = {});
    /// A wire being dragged from an input: routed as the connection it would make when it is
    /// over an output that accepts it (`outPt` on `srcRect`), else from `cursor` as if an
    /// output sat there. Points run output to input, as BuildWireRoute's.
    WireRoute BuildPendingWireRouteToInput(int2 inPt, IntRect tgtRect, int2 cursor,
                                           std::optional<int2> outPt, IntRect srcRect,
                                           int32_t grid, int2 gridOrigin, WireLane lane = {});

    /// Whether a wire from output `out` to input `in` is allowed: never a same-node loop,
    /// otherwise the view's canConnect delegate decides (none: allowed). Endpoints are
    /// bounds-checked first, so the delegate can index view.graph.nodes directly.
    bool ConnectionAllowed(ConstNodeViewRef view, PropertyEndpoint out, PropertyEndpoint in);

    /// The first input of node `nodeIdx`, top to bottom, that a wire from `output` may
    /// connect to; invalid when there is none.
    PropertyEndpoint FirstInputAccepting(ConstNodeViewRef view, PropertyEndpoint output, int nodeIdx);
    /// The first output of node `nodeIdx`, top to bottom, that may feed `input`; invalid
    /// when there is none.
    PropertyEndpoint FirstOutputAccepting(ConstNodeViewRef view, PropertyEndpoint input, int nodeIdx);

    /// The node whose {pos, lastSize} rect holds `canvasPos` (node.pos space), the frontmost
    /// in view.graph.ordering when several do; -1 when none does. Only nodes in view.graph.ordering
    /// count, as the view keeps it after each frame.
    int NodeAtCanvasPos(ConstNodeViewRef view, float2 canvasPos);

    /// Wires `output` into `input` without reporting to view.graph.onEdit. An input has one source,
    /// so its previous wire is replaced; the output keeps its others.
    void ConnectSockets(NodeViewRef view, PropertyEndpoint output, PropertyEndpoint input);

    /// Moves `n` to the front (last) of a z-order list, keeping the others' order.
    void BringNodeToFront(std::vector<int>& ordering, int n);

    /// A screen point in node.pos space, for a canvas whose padding box is
    /// `canvasInnerRectScreen` (screen pixels) and whose pan/zoom is `viewTransform`
    /// (view.state.transform).
    float2 NodeViewScreenToCanvas(const float3x2& viewTransform, IntRect canvasInnerRectScreen, int2 screen);
    /// A screen point (as events have them) in node.pos space, through the pan/zoom and
    /// place the view was last drawn with.
    float2 NodeViewScreenToCanvas(ConstNodeViewRef view, int2 screen);
    /// A point in node.pos space on the screen, where the view last drew it: the other way
    /// round from NodeViewScreenToCanvas.
    float2 NodeViewCanvasToScreen(ConstNodeViewRef view, float2 canvasPos);
    /// A screen point in node.pos space, where the nodes' boxes are (NodeViewScreenToCanvas
    /// less the canvas's border and padding, as last laid out).
    float2 NodeViewScreenToNodePos(ConstNodeViewRef view, int2 screen);

    /// Stable IDs of nodes whose {pos, lastSize} rect lies fully inside the marquee, compared
    /// in node.pos space (canvas inner-rect relative, before the content transform).
    /// Nodes not laid out yet (zero lastSize) are skipped.
    ///
    ///   canvasInnerRectScreen : canvas padding box, SCREEN pixels.
    ///   viewTransform         : the pan/zoom part of the canvas's contentTransform
    ///                           (after T(innerSize/2)).
    ///   marqueeStartScreen,
    ///   marqueeCurrentScreen  : marquee corners, SCREEN pixels.
    std::unordered_set<ID> ComputeNodesInMarquee(
        std::span<const NodeModel> nodes,
        IntRect                    canvasInnerRectScreen,
        const float3x2&            viewTransform,
        int2                       marqueeStartScreen,
        int2                       marqueeCurrentScreen);
    /// @}
}
