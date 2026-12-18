#include <gui_nodes/gui_nodes.h>
#include <cmath>
#include <algorithm>
#include <utility>
#include <vector>

//
// Node-view widget. RenderNodeView(app, context, NodeView&) renders one graph editor; the
// NodeView owns nodes, pan/zoom, z-order and drag state. Nothing is global.
//

namespace tachyon::nodes
{

    namespace
    {
        // A socket's tooltip: its pin's name, type and value, and a wired input's source.
        void ShowPinTooltip(GUIApplication& app, const NodeGraph& view, ID socketID, PropertyEndpoint pin, bool isOutput)
        {
            const NodeProperty& prop = view.nodes[size_t(pin.nodeIdx)].properties[size_t(pin.propIdx)];
            if (prop.name.empty() && prop.type.empty() && !prop.value)
                return;
            if (!app.BeginTooltip(socketID, GUIApplication::TooltipBox::Lines))
            {
                app.EndTooltip();
                return;
            }
            auto line = [&app](std::string_view text, StyleRef style) {
                if (!text.empty())
                    app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID(), .styleRef = style,
                                                      .flags = ElementFlags::NoInput }, text, LayoutOverride{});
            };
            // "Strength  float  0.75"
            app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID(), .styleRef = app.theme.tooltipRowStyleRef,
                                              .flags = ElementFlags::NoInput }, LayoutOverride{});
            VERIFY(app.elementStorage.BeginChildren());
            line(prop.name, app.theme.tooltipTextStyleRef);
            line(prop.type, app.theme.tooltipPinTypeStyleRef);
            if (prop.value)
                line(prop.value(), app.theme.tooltipPinValueStyleRef);
            VERIFY(app.elementStorage.EndChildren());
            // "from Source.Value"
            if (!isOutput && prop.input && prop.input->valid() && size_t(prop.input->nodeIdx) < view.nodes.size())
            {
                const NodeModel& source = view.nodes[size_t(prop.input->nodeIdx)];
                std::string from = "from " + source.title;
                if (size_t(prop.input->propIdx) < source.properties.size() && !source.properties[size_t(prop.input->propIdx)].name.empty())
                    from += "." + source.properties[size_t(prop.input->propIdx)].name;
                line(from, app.theme.tooltipNoteStyleRef);
            }
            app.EndTooltip();
        }


        // Drag payload types for socket-to-socket connections (must be unique): a wire dragged
        // from an output (its value the output), and one dragged from an input (the input).
        constexpr uint32_t kSocketPayload      = 0x534f434b; // "SOCK"
        constexpr uint32_t kInputSocketPayload = 0x534f4349; // "SOCI"

        constexpr uintptr_t EncodeEndpoint(PropertyEndpoint e)
        {
            return ((uintptr_t)(uint32_t)e.nodeIdx << 16) | (uint32_t)(uint16_t)e.propIdx;
        }

        constexpr PropertyEndpoint DecodeEndpoint(uintptr_t v)
        {
            return PropertyEndpoint{ (int)(int16_t)(v >> 16), (int)(int16_t)(v & 0xFFFF) };
        }

        // Pack a colour to an 8-bit-per-channel key, for the wire-colour cache.
        uint32_t PackColor(const tachyon::color4f& c)
        {
            auto q = [](float f) -> uint32_t
            {
                const int v = (int)(f * 255.0f + 0.5f);
                return (uint32_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
            };
            return (q(c.r) << 24) | (q(c.g) << 16) | (q(c.b) << 8) | q(c.a);
        }

        // Round a (possibly negative) coordinate to the nearest multiple of grid.
        constexpr int32_t SnapToGrid(int32_t v, int32_t grid)
        {
            if (grid <= 0) return v;
            const int32_t q = (v >= 0) ? (v + grid / 2) / grid
                                       : (v - grid / 2) / grid;
            return q * grid;
        }

        // Connects the dragged wire. Pulled off an input and dropped elsewhere, the detach
        // and the connect are one edit; dropped back where it was, nothing changed.
        void FinishConnection(NodeViewRef view, PropertyEndpoint output, PropertyEndpoint input)
        {
            const std::optional<PropertyEndpoint> detached = view.state.pendingConnection.detachedInput;
            view.state.pendingConnection = {};
            NodeViewEdit edit = ConnectEdit(view, output, input);
            ApplyNodeViewEdit(view, edit);
            if (detached && *detached == input)
                return;
            if (detached)
                edit.rewires.insert(edit.rewires.begin(), NodeViewEdit::Rewire{ *detached, output, PropertyEndpoint{} });
            if (view.graph.onEdit && !edit.empty())
                view.graph.onEdit(edit);
        }

        // Joins `from` to `to` (stableIDs) with a new transition as one edit, unless they're
        // joined that way already.
        void AddTransitionIfNew(NodeViewRef view, ID from, ID to, IDManager& ids)
        {
            const bool joined = std::any_of(view.graph.transitions.begin(), view.graph.transitions.end(),
                [&](const StateTransition& t) { return t.from == from && t.to == to; });
            if (!joined)
                CommitNodeViewEdit(view, AddTransitionEdit(view, StateTransition{ .stableID = ids.CreateStaticID(), .from = from, .to = to }));
        }

        // The state whose band holds `p` (node.pos space): the ring `band` wide round its box,
        // outside it, where a press starts a transition. The frontmost when several do; -1 for
        // none, or when `p` is in a state's box (that state's, to move it).
        int StateBandAt(ConstNodeViewRef view, float2 p, float band)
        {
            if (NodeAtCanvasPos(view, p) >= 0)
                return -1;
            for (auto it = view.graph.ordering.rbegin(); it != view.graph.ordering.rend(); ++it)
            {
                const int n = *it;
                if (n < 0 || n >= (int)view.graph.nodes.size()) continue;
                const NodeModel& node = view.graph.nodes[size_t(n)];
                if (node.hidden || node.lastSize.x <= 0 || node.lastSize.y <= 0) continue;
                const float x0 = float(node.pos.x) - band, y0 = float(node.pos.y) - band;
                const float x1 = float(node.pos.x + node.lastSize.x) + band, y1 = float(node.pos.y + node.lastSize.y) + band;
                if (p.x >= x0 && p.y >= y0 && p.x <= x1 && p.y <= y1)
                    return n;
            }
            return -1;
        }

        // A transition's label as registered this frame, and its size.
        // chip: node.pos space; state: Hover while it or its arrow is under the pointer, Selected
        // with its transition, so a label shows which arrow it belongs to.
        struct TransitionLabel { ID transition; TextID text; int2 size; IntRect chip; ElementState state; };

        // What a state machine marks its states with, beyond their own elements: the time in the
        // active state (its text and size; none while timeSize is 0), the halo round that state,
        // and a nested state's second box, stacked behind it, in its fill and edge.
        struct NestedBack { ID state; VisualColorStyleIndex fill; VisualBoxStyleIndex edge; };
        struct StateMarks
        {
            TextID                  timeText {};
            int2                    timeSize {};
            VisualColorStyleIndex   activeHalo {};
            VisualColorStyleIndex   canvas {};       // under the time's pill
            std::vector<NestedBack> nested;
        };

        // A state machine's marks and arrows, in the canvas's own draw (content-box space:
        // node.pos + gridOrigin), under the states. The states are the nodes, drawn as nodes are.
        //   - the initial state: a dot and a short arrow into its left edge
        //   - the state the machine is in: a ring round it in a soft halo, and its time under it,
        //     over the arrows
        //   - a state holding a machine: a second box stacked behind it
        //   - a state whose edge is hovered (or being drawn from): a ring round it
        //   - each transition: an arrow, lit hovered, in the accent selected, its label on it
        //   - a transition being drawn: dashed, to the state under the pointer, or the pointer
        void DrawStateMachine(CustomDrawContext& ctx, const Styles& styles, const StyleManager& sm, ConstNodeViewRef view,
                              int2 gridOrigin, std::span<const TransitionLabel> labels, const StateMarks& marks, int32_t gap, int32_t loop,
                              bool canvasHovered, int2 pointer, ID pointedState, ID bandLit, int32_t band)
        {
            auto box = [&](const NodeModel& node) {
                return IntRect{ node.pos.x + gridOrigin.x, node.pos.y + gridOrigin.y, node.lastSize.x, node.lastSize.y };
            };
            const int32_t ring = sm.Px(3);
            auto around = [&](IntRect r, int32_t by) { return IntRect{ r.x - by, r.y - by, r.w + 2 * by, r.h + 2 * by }; };
            // An arrowhead with its tip on `tip`, pointing away from `from`.
            auto head = [&](float2 tip, float2 from, VisualColorStyleIndex color) {
                float2 d{ tip.x - from.x, tip.y - from.y };
                const float length = std::sqrt(d.x * d.x + d.y * d.y);
                if (length <= 0.0f) return;
                d = { d.x / length, d.y / length };
                const float l = sm.Px(10.0f), w = sm.Px(5.0f);
                const float2 base{ tip.x - d.x * l, tip.y - d.y * l };
                ctx.RenderTriangle(tip, { base.x - d.y * w, base.y + d.x * w }, { base.x + d.y * w, base.y - d.x * w }, color);
            };
            auto f = [](int2 p) { return float2{ float(p.x), float(p.y) }; };

            for (const NestedBack& nested : marks.nested)
            {
                const int n = NodeIndex(view, nested.state);
                if (n < 0) continue;
                const NodeModel& node = view.graph.nodes[size_t(n)];
                if (node.hidden || node.lastSize.x <= 0 || node.lastSize.y <= 0) continue;
                const int32_t o = sm.Px(4);
                const IntRect b = box(node);
                const IntRect back{ b.x - o, b.y - o, b.w, b.h };
                const BoxCorners* r = nullptr;
                if (const VisualBoxStyle* s = sm.GetVisualBoxStyle(nested.edge, ElementState::None)) r = &s->borderRadius;
                ctx.RenderQuad(back, nested.fill, r ? float(r->topLeft) : 0.0f);
                ctx.RenderBox(back, nested.edge);
            }
            for (const NodeModel& node : view.graph.nodes)
            {
                if (node.hidden || node.lastSize.x <= 0 || node.lastSize.y <= 0) continue;
                const IntRect b = box(node);
                if (node.stableID == view.graph.activeState)
                {
                    const int32_t halo = sm.Px(3);
                    const VisualBoxStyle* active = sm.GetVisualBoxStyle(styles.nodeStateActiveStyleRef.visualBoxStyleIndex, ElementState::None);
                    const float radius = active ? float(active->borderRadius.topLeft) : 0.0f;
                    ctx.RenderQuad(around(b, ring + halo), marks.activeHalo, radius + float(halo));
                    ctx.RenderBox(around(b, ring), styles.nodeStateActiveStyleRef.visualBoxStyleIndex);
                }
                // The band a transition is drawn from, along its middle: faint while the pointer
                // is on the state or round it, lit on the band itself.
                if (node.stableID == pointedState)
                    ctx.RenderBox(around(b, band / 2), styles.nodeStateEdgeStyleRef.visualBoxStyleIndex,
                                  node.stableID == bandLit ? ElementState::Hover : ElementState::None);
                if (node.stableID == view.graph.initialState)
                {
                    const int32_t reach = sm.Px(28), radius = sm.Px(4);
                    const int2 into{ b.x, b.y + b.h / 2 };
                    const int2 start{ b.x - reach, into.y };
                    ctx.RenderDisc(start, float(radius), styles.nodeInitialStateColor);
                    ctx.RenderLine(start, { into.x - sm.Px(8), into.y }, LineStyle{ .colorStyleIndex = styles.nodeInitialStateColor, .lineWidth = sm.Px(2.0f) });
                    head(f(into), f(start), styles.nodeInitialStateColor);
                }
            }

            const std::optional<ID> hovered = view.state.hoveredTransition.Shown(canvasHovered);
            for (const StateTransition& t : view.graph.transitions)
            {
                TransitionPath path = StateTransitionPath(view, t, gap, loop);
                if (!path.valid) continue;
                for (int2* p : { &path.from, &path.to, &path.c1, &path.c2, &path.labelAt })
                    *p = *p + gridOrigin;
                const bool selected = view.state.selectedTransitionIDs.contains(t.stableID);
                const bool lit = hovered == t.stableID;
                const VisualColorStyleIndex color = selected ? styles.nodeTransitionSelectedColor
                                                  : lit      ? styles.nodeTransitionHoverColor : styles.nodeTransitionColor;
                const LineStyle style{ .colorStyleIndex = color, .lineWidth = sm.Px(lit || selected ? 3.0f : 2.0f) };
                // The line stops short of the tip, under the head.
                if (path.loop)
                {
                    ctx.RenderLine(path.from, path.c1, path.c2, path.to, style);
                    head(f(path.to), f(path.c2), color);
                }
                else
                {
                    ctx.RenderLine(path.from, path.to, style);
                    head(f(path.to), f(path.from), color);
                }
            }
            // The labels over every arrow: beside their own, as laid out (node.pos space), the
            // text centred in each.
            for (const TransitionLabel& label : labels)
            {
                const IntRect chip{ label.chip.x + gridOrigin.x, label.chip.y + gridOrigin.y, label.chip.w, label.chip.h };
                ctx.RenderBox(chip, styles.nodeTransitionLabelStyleRef.visualBoxStyleIndex, label.state);
                ctx.RenderText(label.text, IntRect{ chip.x + (chip.w - label.size.x) / 2, chip.y + (chip.h - label.size.y) / 2,
                                                    label.size.x, label.size.y });
            }
            // How long the machine has been in its state, in a pill under it, over the arrows as
            // the labels are.
            if (const int active = NodeIndex(view, view.graph.activeState); active >= 0 && marks.timeSize.x > 0)
            {
                const NodeModel& node = view.graph.nodes[size_t(active)];
                if (!node.hidden && node.lastSize.x > 0 && node.lastSize.y > 0)
                {
                    const IntRect b = box(node);
                    const int2 pad{ sm.Px(6), sm.Px(2) };
                    const IntRect pill{ b.x + (b.w - marks.timeSize.x) / 2 - pad.x, b.y + b.h + ring + sm.Px(5),
                                        marks.timeSize.x + 2 * pad.x, marks.timeSize.y + 2 * pad.y };
                    const VisualBoxStyle* pillStyle = sm.GetVisualBoxStyle(styles.nodeStateTimeStyleRef.visualBoxStyleIndex, ElementState::None);
                    ctx.RenderQuad(pill, marks.canvas, pillStyle ? float(pillStyle->borderRadius.topLeft) : 0.0f);   // no arrow through it
                    ctx.RenderBox(pill, styles.nodeStateTimeStyleRef.visualBoxStyleIndex);
                    ctx.RenderText(marks.timeText, IntRect{ pill.x + pad.x, pill.y + pad.y, marks.timeSize.x, marks.timeSize.y });
                }
            }

            // The transition being drawn: dashed, to the state under the pointer, or to it.
            if (view.state.transitionDrag.Phase() == GesturePhase::Dragging || view.state.transitionPicking)
            {
                const int from = NodeIndex(view, view.state.transitionFrom);
                if (from < 0) return;
                const IntRect a = box(view.graph.nodes[size_t(from)]);
                const float2 ca{ float(a.x) + float(a.w) * 0.5f, float(a.y) + float(a.h) * 0.5f };
                float2 to = f(pointer);
                const int target = NodeAtCanvasPos(view, float2{ float(pointer.x - gridOrigin.x), float(pointer.y - gridOrigin.y) });
                if (target >= 0 && target != from)
                {
                    // Onto the edge of the state it would join: where the line from that state's
                    // centre towards this one leaves it.
                    const IntRect b = box(view.graph.nodes[size_t(target)]);
                    const float2 cb{ float(b.x) + float(b.w) * 0.5f, float(b.y) + float(b.h) * 0.5f };
                    const float2 d{ ca.x - cb.x, ca.y - cb.y };
                    float t = 1.0f;
                    if (d.x > 0.0f) t = std::min(t, (float(b.x + b.w) - cb.x) / d.x);
                    if (d.x < 0.0f) t = std::min(t, (float(b.x) - cb.x) / d.x);
                    if (d.y > 0.0f) t = std::min(t, (float(b.y + b.h) - cb.y) / d.y);
                    if (d.y < 0.0f) t = std::min(t, (float(b.y) - cb.y) / d.y);
                    t = std::clamp(t, 0.0f, 1.0f);
                    to = { cb.x + d.x * t, cb.y + d.y * t };
                }
                const LineStyle dashed{ .colorStyleIndex = styles.nodeTransitionHoverColor, .lineWidth = sm.Px(2.0f), .dashSize = sm.Px(5.0f) };
                const int2 tip{ int32_t(std::lround(to.x)), int32_t(std::lround(to.y)) };
                ctx.RenderLine({ int32_t(std::lround(ca.x)), int32_t(std::lround(ca.y)) }, tip, dashed);
                head(to, ca, styles.nodeTransitionHoverColor);
            }
        }

        // The dragged wire was released nowhere: pulled off an input, it is a disconnect.
        void CancelConnection(NodeViewRef view)
        {
            const PendingConnection pending = view.state.pendingConnection;
            view.state.pendingConnection = {};
            if (pending.detachedInput && view.graph.onEdit)
            {
                NodeViewEdit edit;
                edit.rewires.push_back({ *pending.detachedInput, pending.source, PropertyEndpoint{} });
                view.graph.onEdit(edit);
            }
        }

    }


    void NodeText(GUIApplication& app, Context& context, std::string_view text)
    {
        const Styles& styles = GetStyles(app, context);
        // Alignment is baked into the style (text-align); flex-grow makes the
        // text box span the row body so centre/right are visible. context.rowTextAlign
        // is set by RenderNodeView from the row's sockets before renderBody runs.
        StyleRef style = styles.nodeTextLeftStyleRef;
        switch (context.rowTextAlign)
        {
            case TextAlign::Center: style = styles.nodeTextCenterStyleRef; break;
            case TextAlign::End:    style = styles.nodeTextRightStyleRef;  break;
            default:                style = styles.nodeTextLeftStyleRef;   break;
        }
        app.Text(text, style, LayoutOverride{}.FlexGrow(1));
    }


    static void EmitNodeViewOverlays(GUIApplication& app, Context& context, NodeViewRef view, ID canvasID);

    void RenderNodeView(GUIApplication& app, Context& context, NodeViewRef view)
    {
        const Styles& styles = GetStyles(app, context);
        // Coordinate spaces inside the node-view (read this before touching marquee math):
        //
        //   SCREEN     : absolute pixels on the OS window. Mouse events (event.state.screenPos)
        //                and ElementRect rects (event.rect->innerRect.position/size) are here.
        //   CANVAS_LAY : "canvas-local LAYOUT" - pixels relative to the canvas's inner-rect
        //                top-left, pre-contentTransform. This is the space `node.pos` lives in.
        //                In custom-draws it is the default (DrawSpace::Local) space:
        //                ctx.GetElementRect(ref) returns CANVAS_LAY, Render* takes CANVAS_LAY
        //                input (the framework applies the canvas pan/zoom at draw), and
        //                ctx.ScreenToCurrent(screenPos) converts a SCREEN input into CANVAS_LAY.
        //
        // Event handlers (which have no custom-draw context) convert by hand using
        // view.state.transform plus the canvas-center offset in canvas.contentTransform
        // (= T(innerSize/2) * view.state.transform):
        //
        //   CANVAS_LAY = view.state.transform.Inverse()(SCREEN - innerRect.position - innerSize/2)
        //   SCREEN     = innerRect.position + innerSize/2 + view.state.transform(CANVAS_LAY)
        //
        // A drag that ended without a Drop on us (e.g. released in empty space) leaves
        // a stale pending wire; clear it.
        if (view.state.pendingConnection.IsActive() && !app.guiStateManager.Drag().IsDragging())
            CancelConnection(view);
        view.state.pendingConnection.target = {};

        // A state machine: its nodes are states, without fields, and transitions join them.
        const bool    stateMachine    = view.graph.kind == NodeViewKind::StateMachine;
        const int32_t transitionGap   = app.styleManager.Px(6);    // a pair both ways: each this far to its side
        const int32_t transitionLoop  = app.styleManager.Px(24);   // how far a loop rises over its state
        const float   transitionReach = float(app.styleManager.Px(7)) / std::max(NodeViewZoom(view), 0.01f);   // node.pos units
        const float   stateBand       = float(app.styleManager.Px(12)) / std::max(NodeViewZoom(view), 0.01f);   // node.pos units
        if (view.state.renamingTransition && TransitionIndex(view, *view.state.renamingTransition) < 0)
            view.state.renamingTransition.reset();
        std::erase_if(view.state.selectedTransitionIDs, [view](ID id) { return TransitionIndex(view, id) < 0; });
        // The graph edited through another view of it: what this one kept by node index (the
        // wire hovered, its menu, the wires' grab handles) may name other nodes now, and nodes
        // it selected may be gone.
        if (view.state.seenRevision != view.graph.revision)
        {
            view.state.seenRevision = view.graph.revision;
            view.state.hoveredWire = {};
            view.state.wireMenuWire.reset();
            view.state.wireHandleCache.clear();
            std::erase_if(view.state.selectedNodeIDs, [view](ID id) { return NodeIndex(view, id) < 0; });
            if (NodeIndex(view, view.state.lastClickedNodeID) < 0)
                view.state.lastClickedNodeID = ID::Invalid();
        }

        ID canvasID = app.idManager.AllocateDynamicID();
        view.state.canvasID = canvasID;
        // The canvas places its nodes by pan and zoom (view.state.transform), never by scrolling: a
        // scroll (a field bringing its caret into view) would move the nodes away from what the
        // canvas draws itself, its wires and arrows. Whatever scrolled it is undone here.
        {
            auto& scrolling = app.guiStateManager.GetScrollManagement();
            const auto handle = scrolling.GetScrollOffsetHandle(canvasID);
            if (scrolling.IsScrollOffsetHandleValid(handle) && scrolling.GetScrollOffset(handle) != int2{ 0, 0 })
                scrolling.SetScrollOffset(handle, int2{ 0, 0 });
        }
        const ID wireMenuID   = app.idManager.AllocateDynamicID("wire-menu");     // owns the wire context menu
        const ID canvasMenuID = app.idManager.AllocateDynamicID("canvas-menu");   // the canvas's (onCanvasContextMenu)
        const ID nodeMenuID   = app.idManager.AllocateDynamicID("node-menu");     // a node's (onNodeContextMenu)
        const ID frameMenuID  = app.idManager.AllocateDynamicID("frame-menu");    // a frame's (onFrameContextMenu)
        const ID transitionMenuID = app.idManager.AllocateDynamicID("transition-menu");   // a transition's

        // Opens one of the view's context menus at `screen`; the others close.
        auto openMenu = [&app, view](ID menuID, int2 screen, std::optional<uint32_t> wire,
                                      std::optional<float2> canvasPos, std::optional<ID> node,
                                      std::optional<ID> frame = std::nullopt, std::optional<ID> transition = std::nullopt)
        {
            view.state.wireMenuWire   = wire;
            view.state.canvasMenuPos  = canvasPos;
            view.state.nodeMenuNode   = node;
            view.state.frameMenuFrame = frame;
            view.state.transitionMenuTransition = transition;
            app.OpenContextMenu(menuID, screen);
        };

        // The open context menus, before anything else: what one of their items does (add
        // or remove nodes, rewire) is done before this frame's nodes and wires are built.
        // The menu a right click on a wire opened.
        if (view.state.wireMenuWire)
        {
            if (app.BeginContextMenu(wireMenuID))
            {
                const PropertyEndpoint input = WireInput(*view.state.wireMenuWire);
                app.MenuItem("Delete wire", [view, input] { CommitNodeViewEdit(view, DisconnectEdit(view, input)); });
                // A reroute where it was clicked, its dot on the grid point nearest when
                // snapping. Its ID is the app's to release, as for its own nodes.
                app.MenuItem("Add reroute here", [&styles, &app, view, wire = *view.state.wireMenuWire] {
                    const int32_t grid = std::max(1, styles.nodeGridSize);
                    const int2 at{ int32_t(std::lround(view.state.wireMenuPos.x)) - grid, int32_t(std::lround(view.state.wireMenuPos.y)) - grid };
                    const int2 pos = view.graph.snapToGrid ? int2{ GridLineNearest(at.x, 0, grid), GridLineNearest(at.y, 0, grid) } : at;
                    const ID reroute = app.idManager.CreateStaticID();
                    const NodeViewEdit edit = RerouteWireEdit(view, wire, reroute, pos);
                    if (edit.empty())
                        app.idManager.ReleaseStaticID(reroute);   // the wire is gone
                    else
                        CommitNodeViewEdit(view, edit);
                });
            }
            else
                view.state.wireMenuWire.reset();
            app.EndContextMenu();
        }
        // The app's menus for the canvas and for a node, built by it while open.
        if (view.state.canvasMenuPos)
        {
            if (app.BeginContextMenu(canvasMenuID))
            {
                if (view.state.onCanvasContextMenu)
                    view.state.onCanvasContextMenu(*view.state.canvasMenuPos);
            }
            else
                view.state.canvasMenuPos.reset();
            app.EndContextMenu();
        }
        if (view.state.nodeMenuNode)
        {
            // By its stableID: an edit may have moved it to another index meanwhile, or removed it.
            const auto it = std::find_if(view.graph.nodes.begin(), view.graph.nodes.end(),
                                         [&](const NodeModel& node) { return node.stableID == *view.state.nodeMenuNode; });
            const bool there = it != view.graph.nodes.end();
            const bool open  = there && app.BeginContextMenu(nodeMenuID);
            const int  node  = there ? int(it - view.graph.nodes.begin()) : -1;
            // A reroute's menu is its own: take it out, its wire running on as it did through
            // it. The app's node menu is for its nodes.
            if (open && it->reroute)
                app.MenuItem("Remove reroute", [view, node] { CommitNodeViewEdit(view, RemoveRerouteEdit(view, node)); });
            else
            {
                // A state's own first: a transition from it, as a drag from its band draws.
                if (open && view.graph.kind == NodeViewKind::StateMachine)
                    app.MenuItem("Add transition", [view, node] { StartTransition(view, node); });
                if (open && view.state.onNodeContextMenu)
                    view.state.onNodeContextMenu(node);
            }
            if (there)
                app.EndContextMenu();
            if (!open)
                view.state.nodeMenuNode.reset();
        }
        if (view.state.frameMenuFrame)
        {
            // By its stableID, as a node's.
            const auto it = std::find_if(view.graph.frames.begin(), view.graph.frames.end(),
                                         [&](const NodeFrame& frame) { return frame.stableID == *view.state.frameMenuFrame; });
            const bool there = it != view.graph.frames.end();
            const bool open  = there && app.BeginContextMenu(frameMenuID);
            if (open && view.state.onFrameContextMenu)
                view.state.onFrameContextMenu(int(it - view.graph.frames.begin()));
            if (there)
                app.EndContextMenu();
            if (!open)
                view.state.frameMenuFrame.reset();
        }
        // A transition's: relabel it, delete it, and the app's items after.
        if (view.state.transitionMenuTransition)
        {
            const int  t    = TransitionIndex(view, *view.state.transitionMenuTransition);
            const bool open = t >= 0 && app.BeginContextMenu(transitionMenuID);
            if (open)
            {
                app.MenuItem("Rename", [view, t] { RenameTransition(view, t); });
                app.MenuItem("Delete transition", [view, id = *view.state.transitionMenuTransition] {
                    const ID only[] = { id };
                    CommitNodeViewEdit(view, RemoveTransitionsEdit(view, only));
                });
                if (view.state.onTransitionContextMenu)
                    view.state.onTransitionContextMenu(t);
            }
            if (t >= 0)
                app.EndContextMenu();
            if (!open)
                view.state.transitionMenuTransition.reset();
        }

        // Its shortcuts while the focus is on the canvas.
        app.ClaimCommandMode(canvasID, view.state.commandMode);

        // ---- Canvas: pan/zoom + focus capture. Everything below renders as
        //      children of this element under the view's content transform.
        tachyon::Element canvas
        {
            .id = canvasID,
            .eventHandler = [&styles, &app, view, canvasID, wireMenuID, canvasMenuID, nodeMenuID, frameMenuID, transitionMenuID, openMenu,
                             stateMachine, transitionGap, transitionLoop, transitionReach, stateBand](ElementEvent&& event)->bool
            {
                switch (event.type)
                {
                    case tachyon::EventType::MouseDown:
                    {
                        // The middle button (or Alt + left) drags the view; a middle click
                        // that doesn't move removes the wire under the mouse, at the release.
                        if (const MouseButtons panButton = PanDragButton(event.state); panButton != MouseButtons::None)
                        {
                            view.state.pan.Press(event, app.elementStorage, app.guiStateManager, view.state.transform,
                                           { .button = panButton, .focusID = canvasID, .capture = false });
                            return true;
                        }
                        // A right click opens a menu, at the release.
                        if (view.state.menuPress.Press(event, app.elementStorage, app.guiStateManager, {},
                                                 { .button = MouseButtons::Right, .focusID = canvasID, .capture = false }))
                            return true;
                        if (!event.state.LeftDown())
                            return false;
                        TakeFocus(app.guiStateManager, canvasID);
                        // A transition from a menu, waiting for a state: a press off the states drops it.
                        if (view.state.transitionPicking)
                        {
                            view.state.transitionPicking = false;
                            view.state.transitionFrom    = ID::Invalid();
                            return true;
                        }
                        // The band round a state: a transition drawn from it.
                        if (stateMachine)
                            if (const int s = StateBandAt(view, NodeViewScreenToNodePos(view, event.state.screenPos), stateBand); s >= 0)
                            {
                                view.state.transitionDrag.Press(event, app.elementStorage, app.guiStateManager, {}, { .focus = false });
                                view.state.transitionFrom    = view.graph.nodes[size_t(s)].stableID;
                                view.state.transitionPointer = event.state.screenPos;
                                return true;
                            }
                        // A state machine's arrow: selected (Shift adds it, Ctrl toggles it); a
                        // double-click relabels it.
                        if (stateMachine)
                            if (const std::optional<ID> t = TransitionAt(view, NodeViewScreenToNodePos(view, event.state.screenPos),
                                                                         transitionReach, transitionGap, transitionLoop))
                            {
                                const bool shift = (event.state.modifiers & KeyModifier::Shift)   != KeyModifier::None;
                                const bool ctrl  = (event.state.modifiers & KeyModifier::Control) != KeyModifier::None;
                                // A double-click relabels it, as does a slow second click on the
                                // one transition selected. An arrow can't be dragged: the press does.
                                const DoubleClickTracker::Result clicks = view.state.transitionClicks.Update(*t);
                                const bool doubleClick = clicks.sameAsPrevious && clicks.elapsedMs < DoubleClickMilliseconds();
                                const bool slowClick   = !shift && !ctrl && clicks.IsSlowSecondClick() &&
                                                         view.state.selectedTransitionIDs.size() == 1 &&
                                                         view.state.selectedTransitionIDs.contains(*t);
                                if (doubleClick || slowClick)
                                {
                                    view.state.transitionClicks.Reset();
                                    RenameTransition(view, TransitionIndex(view, *t));
                                    return true;
                                }
                                if (shift)
                                    view.state.selectedTransitionIDs.insert(*t);
                                else if (ctrl)
                                {
                                    if (!view.state.selectedTransitionIDs.erase(*t)) view.state.selectedTransitionIDs.insert(*t);
                                }
                                else
                                {
                                    view.state.selectedTransitionIDs = { *t };
                                    view.state.selectedNodeIDs.clear();
                                    view.state.selectedFrameIDs.clear();
                                }
                                return true;
                            }
                        // Begin marquee. Only SCREEN positions are captured here; the
                        // screen->CANVAS_LAY conversion is done from the LIVE canvas rect each
                        // MouseMove (see screenToCanvasLay below).
                        if (view.state.marquee.Press(event, app.elementStorage, app.guiStateManager,
                                               { view.state.selectedNodeIDs, view.state.selectedFrameIDs,
                                                 (event.state.modifiers & KeyModifier::Shift)   != KeyModifier::None,
                                                 (event.state.modifiers & KeyModifier::Control) != KeyModifier::None },
                                               { .focus = false, .capture = false }))
                            view.state.marqueeCurrentScreen = event.state.screenPos;
                        return true;
                    }
                    case tachyon::EventType::MouseMove:
                    {
                        if (view.state.transitionPicking)
                            view.state.transitionPointer = event.state.screenPos;
                        // A transition being drawn follows the pointer.
                        if (view.state.transitionDrag.IsPressed(event.id))
                        {
                            view.state.transitionDrag.Move(event, app.styleManager.Px(kDragStartDistance));
                            view.state.transitionPointer = event.state.screenPos;
                            return true;
                        }
                        // A right press moved past the drag distance opens no menu at its release.
                        if (view.state.menuPress.IsPressed(event.id))
                        {
                            view.state.menuPress.Move(event, app.styleManager.Px(kDragStartDistance));
                            return true;
                        }
                        if (view.state.pan.IsPressed(event.id) && (event.state.buttons & view.state.pan.drag.button) != MouseButtons::None)
                        {
                            // Pans from the first move; past the drag distance the release isn't a click.
                            view.state.pan.Move(event, app.styleManager.Px(kDragStartDistance));
                            app.guiStateManager.Interaction().SetFocusID(canvasID);
                            tachyon::float3x2 translate = tachyon::float3x2::Translate(event.state.screenDelta);
                            view.state.transform = translate * view.state.transform;
                            return true;
                        }
                        if (view.state.marquee.IsPressed(event.id))
                        {
                            view.state.marqueeCurrentScreen = event.state.screenPos;
                            if (view.state.marquee.Move(event, app.styleManager.Px(kDragStartDistance)))
                            {
                                // Select nodes fully inside the marquee (CANVAS_LAY), using the
                                // live canvas rect in case the panel moved since MouseDown.
                                std::unordered_set<ID> hit = ComputeNodesInMarquee(
                                    view.graph.nodes,
                                    event.rect->innerRect,
                                    view.state.transform,
                                    view.state.marquee.drag.pressScreen,
                                    view.state.marqueeCurrentScreen);
                                std::erase_if(hit, [view](ID id) {   // not what a collapsed frame hides
                                    return std::any_of(view.graph.nodes.begin(), view.graph.nodes.end(),
                                                       [id](const NodeModel& node) { return node.hidden && node.stableID == id; });
                                });
                                // The frames wholly inside it too, compared the same way, as they're
                                // drawn: a collapsed one by its box, a hidden one not at all.
                                std::unordered_set<ID> framesHit;
                                {
                                    const float2 a = NodeViewScreenToCanvas(view.state.transform, event.rect->innerRect, view.state.marquee.drag.pressScreen);
                                    const float2 b = NodeViewScreenToCanvas(view.state.transform, event.rect->innerRect, view.state.marqueeCurrentScreen);
                                    const float2 lo{ std::min(a.x, b.x), std::min(a.y, b.y) }, hi{ std::max(a.x, b.x), std::max(a.y, b.y) };
                                    for (size_t f = 0; f < view.graph.frames.size() && f < view.state.frameBoxes.size(); ++f)
                                    {
                                        const IntRect box = view.state.frameBoxes[f];
                                        if (box.w > 0 && float(box.x) >= lo.x && float(box.y) >= lo.y
                                            && float(box.x + box.w) <= hi.x && float(box.y + box.h) <= hi.y)
                                            framesHit.insert(view.graph.frames[f].stableID);
                                    }
                                }

                                // Shift adds what it holds, Ctrl toggles it; else it's the selection.
                                auto apply = [&](std::unordered_set<ID>& selection, const std::unordered_set<ID>& base,
                                                 const std::unordered_set<ID>& inside)
                                {
                                    const NodeViewState::MarqueeStart& start = view.state.marquee.before;
                                    if (start.shift || start.ctrl)
                                    {
                                        selection = base;
                                        for (ID id : inside)
                                            if (!start.ctrl || !selection.erase(id)) selection.insert(id);
                                    }
                                    else
                                        selection = inside;
                                };
                                apply(view.state.selectedNodeIDs, view.state.marquee.before.nodes, hit);
                                apply(view.state.selectedFrameIDs, view.state.marquee.before.frames, framesHit);
                            }
                            return true;
                        }
                        // A state's band, or a state machine's arrow, under the pointer, for their
                        // hover looks.
                        if (stateMachine)
                            view.state.stateEdgeHover.Track(AnyHeld(view.state.marquee, view.state.pan, view.state.transitionDrag), [&] {
                                const int s = StateBandAt(view, NodeViewScreenToNodePos(view, event.state.screenPos), stateBand);
                                return s >= 0 ? view.graph.nodes[size_t(s)].stableID : ID::Invalid();
                            });
                        if (stateMachine)
                            view.state.hoveredTransition.Track(AnyHeld(view.state.marquee, view.state.pan, view.state.transitionDrag), [&] {
                                return TransitionAt(view, NodeViewScreenToNodePos(view, event.state.screenPos),
                                                    transitionReach, transitionGap, transitionLoop);
                            });
                        return false;
                    }
                    case tachyon::EventType::MouseUp:
                    {
                        // A transition let go over a state (or back over its own) joins them,
                        // unless they're joined that way already.
                        if (view.state.transitionDrag.IsPressed(event.id))
                        {
                            if (view.state.transitionDrag.Release(event) == PointerDrag::Ended::Drag)
                            {
                                const int target = NodeAtCanvasPos(view, NodeViewScreenToNodePos(view, event.state.screenPos));
                                if (target >= 0 && !view.graph.nodes[size_t(target)].hidden)
                                    AddTransitionIfNew(view, view.state.transitionFrom, view.graph.nodes[size_t(target)].stableID, app.idManager);
                            }
                            view.state.transitionFrom = ID::Invalid();
                            return true;
                        }
                        // A middle click that didn't drag the view: the wire under the mouse goes.
                        const MouseButtons panButton = view.state.pan.drag.button;
                        if (const PointerDrag::Ended panned = view.state.pan.Release(event); panned != PointerDrag::Ended::No)
                        {
                            if (panned == PointerDrag::Ended::Click && panButton == MouseButtons::Middle && view.state.hoveredWire.part)
                            {
                                CommitNodeViewEdit(view, DisconnectEdit(view, WireInput(*view.state.hoveredWire.part)));
                                view.state.hoveredWire.Clear();
                            }
                            return true;
                        }
                        // A right click: on a wire it offers to delete it; on a node or the
                        // empty canvas it opens the app's menu for it, if there is one. A node
                        // passes its right presses here.
                        if (view.state.menuPress.Release(event) == PointerDrag::Ended::Click)
                        {
                            // A node under the pointer, a reroute too, comes before a wire: the
                            // wire hovered last can reach into it (a lane handle at a reroute).
                            const float2 at = NodeViewScreenToCanvas(view.state.transform,
                                IntRect{ .position = event.rect->innerRect.position, .size = view.state.lastInnerSize }, event.state.screenPos);
                            const int n = NodeAtCanvasPos(view, at);
                            // A state machine's arrow: its menu, the transition selected.
                            if (stateMachine && n < 0)
                                if (const std::optional<ID> t = TransitionAt(view, NodeViewScreenToNodePos(view, event.state.screenPos), transitionReach, transitionGap, transitionLoop))
                                {
                                    if (!view.state.selectedTransitionIDs.contains(*t))
                                        view.state.selectedTransitionIDs = { *t };
                                    openMenu(transitionMenuID, event.state.screenPos, std::nullopt, std::nullopt, std::nullopt, std::nullopt, *t);
                                    return true;
                                }
                            if (n < 0 && view.state.hoveredWire.part)
                            {
                                openMenu(wireMenuID, event.state.screenPos, view.state.hoveredWire.part, std::nullopt, std::nullopt);
                                view.state.wireMenuPos = at;
                                return true;
                            }
                            if (n >= 0)
                            {
                                // A reroute has a menu of its own (Remove reroute).
                                if (!view.state.onNodeContextMenu && !view.graph.nodes[size_t(n)].reroute)
                                    return false;
                                const ID id = view.graph.nodes[size_t(n)].stableID;
                                if (!view.state.selectedNodeIDs.contains(id))
                                    view.state.selectedNodeIDs = { id };
                                view.state.lastClickedNodeID = id;
                                openMenu(nodeMenuID, event.state.screenPos, std::nullopt, std::nullopt, id);
                                return true;
                            }
                            // On a frame's title, its menu, the frame selected as a node is.
                            if (const int f = FrameTitleAtCanvasPos(view, at); f >= 0 && view.state.onFrameContextMenu)
                            {
                                const ID id = view.graph.frames[size_t(f)].stableID;
                                if (!view.state.selectedFrameIDs.contains(id))
                                {
                                    view.state.selectedNodeIDs.clear();
                                    view.state.selectedFrameIDs = { id };
                                }
                                openMenu(frameMenuID, event.state.screenPos, std::nullopt, std::nullopt, std::nullopt, id);
                                return true;
                            }
                            if (view.state.onCanvasContextMenu)
                            {
                                openMenu(canvasMenuID, event.state.screenPos, std::nullopt, at, std::nullopt);
                                return true;
                            }
                        }
                        if (const PointerDrag::Ended ended = view.state.marquee.Release(event); ended != PointerDrag::Ended::No)
                        {
                            // Bare click on empty background - clear selection.
                            if (ended == PointerDrag::Ended::Click && !view.state.marquee.before.shift && !view.state.marquee.before.ctrl)
                            {
                                view.state.selectedNodeIDs.clear();
                                view.state.selectedFrameIDs.clear();
                                view.state.selectedTransitionIDs.clear();
                            }
                            return true;
                        }
                        return false;
                    }
                    case tachyon::EventType::MouseScroll:
                    {
                        // The wheel zooms or scrolls the view, as GetWheelMode says; a pinch zooms.
                        const WheelNavigation nav = NavigateByWheel(event.state, app.GetWheelMode(), 1.1f);
                        if (!nav.Any()) return false;
                        app.guiStateManager.Interaction().SetFocusID(canvasID);
                        if (nav.zoom != 1.0f)
                        {
                            const int2 innerSize{ event.rect->innerRect.w, event.rect->innerRect.h };
                            ZoomNodeView(view, nav.zoom, event.state.screenPos - event.rect->innerRect.position
                                                         - int2{ innerSize.x / 2, innerSize.y / 2 });
                        }
                        const float step = float(app.styleManager.Px(40));   // a notch scrolls this far
                        if (nav.pan.x != 0.0f || nav.pan.y != 0.0f)
                            view.state.transform = tachyon::float3x2::Translate(tachyon::float2{ -nav.pan.x * step, -nav.pan.y * step }) * view.state.transform;
                        return true;
                    }
                    // A new wire over the empty canvas, when the app takes it there
                    // (onWireDroppedOnCanvas). Over a node that refuses it, the event comes
                    // up here too: that isn't empty canvas.
                    case tachyon::EventType::DragEnter:
                    case tachyon::EventType::DragOver:
                    case tachyon::EventType::Drop:
                    {
                        const bool fromInput = event.state.dragPayloadType == kInputSocketPayload;
                        if (event.state.dragPayloadType != kSocketPayload && !fromInput) return false;
                        if (!view.state.onWireDroppedOnCanvas || view.state.pendingConnection.detachedInput) return false;
                        // Through the transform the canvas was drawn with (centred for lastInnerSize).
                        const float2 at = NodeViewScreenToCanvas(view.state.transform, IntRect{ .position = event.rect->innerRect.position, .size = view.state.lastInnerSize },
                                                                 event.state.screenPos);
                        if (NodeAtCanvasPos(view, at) >= 0) return false;
                        if (event.type == tachyon::EventType::Drop)
                        {
                            view.state.pendingConnection = {};
                            view.state.onWireDroppedOnCanvas(DecodeEndpoint(event.state.dragPayloadValue), !fromInput, at);
                        }
                        return true;
                    }
                    case tachyon::EventType::KeyDown:
                    {
                        // Escape during a marquee or a pan puts the selection or the view back.
                        if (view.state.transitionDrag.Cancel(event, app.guiStateManager)
                            || (view.state.transitionPicking && IsDragCancelKey(event.state)))
                        {
                            view.state.transitionPicking = false;
                            view.state.transitionFrom    = ID::Invalid();
                            return true;
                        }
                        if (view.state.marquee.Cancel(event, app.guiStateManager))
                        {
                            view.state.selectedNodeIDs  = view.state.marquee.before.nodes;
                            view.state.selectedFrameIDs = view.state.marquee.before.frames;
                            return true;
                        }
                        if (view.state.pan.Cancel(event, app.guiStateManager, view.state.transform))
                            return true;
                        // With the canvas focused, the keys do what the mouse does: Home frames the
                        // selected nodes, or all of them; the arrows move the selected nodes a grid step (Shift: four), or pan
                        // the view when none is selected; + and - zoom; Ctrl+A selects every node,
                        // Escape none; Enter collapses or expands the selected ones.
                        if (app.guiStateManager.Interaction().GetFocusedID() != canvasID)
                            return false;
                        const KeyCode key   = event.state.lastKey;
                        const bool    shift = (event.state.modifiers & KeyModifier::Shift)   != KeyModifier::None;
                        const bool    ctrl  = (event.state.modifiers & KeyModifier::Control) != KeyModifier::None;
                        // The Menu key or Shift+F10: the selected node's menu (the one clicked last,
                        // else the first), below it; else the canvas's, at its centre.
                        if (key == KeyCode::Application || key == KeyCode::Menu || (key == KeyCode::F10 && shift))
                        {
                            int selected = -1;
                            for (int i = 0; i < (int)view.graph.nodes.size(); ++i)
                                if (view.state.selectedNodeIDs.contains(view.graph.nodes[size_t(i)].stableID)
                                    && (selected < 0 || view.graph.nodes[size_t(i)].stableID == view.state.lastClickedNodeID))
                                    selected = i;
                            if (selected >= 0 && (view.state.onNodeContextMenu || view.graph.nodes[size_t(selected)].reroute))
                            {
                                const NodeModel& node = view.graph.nodes[size_t(selected)];
                                const float2 below = NodeViewCanvasToScreen(view, float2{ float(node.pos.x), float(node.pos.y + node.lastSize.y) });
                                openMenu(nodeMenuID, int2{ int32_t(below.x), int32_t(below.y) }, std::nullopt, std::nullopt, node.stableID);
                                return true;
                            }
                            // No node selected but a frame: the frame's, under its title bar.
                            if (selected < 0 && view.state.onFrameContextMenu)
                                for (const NodeFrame& frame : view.graph.frames)
                                    if (view.state.selectedFrameIDs.contains(frame.stableID))
                                    {
                                        const int32_t bar = 2 * std::max(1, view.state.gridSize);
                                        const float2 below = NodeViewCanvasToScreen(view, float2{ float(frame.pos.x), float(frame.pos.y + bar) });
                                        openMenu(frameMenuID, int2{ int32_t(below.x), int32_t(below.y) }, std::nullopt, std::nullopt, std::nullopt, frame.stableID);
                                        return true;
                                    }
                            if (selected < 0 && view.state.onCanvasContextMenu)
                            {
                                const int2 centre = view.state.lastCanvasRect.position + int2{ view.state.lastCanvasRect.w / 2, view.state.lastCanvasRect.h / 2 };
                                openMenu(canvasMenuID, centre, std::nullopt, NodeViewScreenToCanvas(view, centre), std::nullopt);
                                return true;
                            }
                            return false;
                        }
                        int2 dir{};
                        switch (key)
                        {
                            case KeyCode::Left:  dir = { -1, 0 }; break;
                            case KeyCode::Right: dir = { +1, 0 }; break;
                            case KeyCode::Up:    dir = { 0, -1 }; break;
                            case KeyCode::Down:  dir = { 0, +1 }; break;
                            default: break;
                        }
                        if (dir.x != 0 || dir.y != 0)
                        {
                            if (!view.state.selectedNodeIDs.empty())
                            {
                                const int32_t grid = std::max<int32_t>(1, styles.nodeGridSize) * (shift ? 4 : 1);
                                NodeViewEdit edit;
                                for (int i = 0; i < (int)view.graph.nodes.size(); ++i)
                                    if (view.state.selectedNodeIDs.count(view.graph.nodes[i].stableID))
                                        edit.moves.push_back({ i, view.graph.nodes[i].pos, view.graph.nodes[i].pos + int2{ dir.x * grid, dir.y * grid } });
                                CommitNodeViewEdit(view, edit);
                            }
                            else
                            {
                                const float pan = float(app.styleManager.Px(shift ? 200 : 40));
                                view.state.transform = tachyon::float3x2::Translate(tachyon::float2{ -float(dir.x) * pan, -float(dir.y) * pan }) * view.state.transform;
                            }
                            return true;
                        }
                        switch (key)
                        {
                            case KeyCode::Home:
                                FrameSelectedNodes(view);
                                return true;
                            case KeyCode::F2:
                            {
                                // Renames the one frame or transition selected.
                                const auto& frames      = view.state.selectedFrameIDs;
                                const auto& transitions = view.state.selectedTransitionIDs;
                                if (!view.state.selectedNodeIDs.empty() || frames.size() + transitions.size() != 1)
                                    return false;
                                if (frames.size() == 1)
                                {
                                    for (int f = 0; f < (int)view.graph.frames.size(); ++f)
                                        if (view.graph.frames[size_t(f)].stableID == *frames.begin())
                                            RenameFrame(view, f);
                                }
                                else
                                    RenameTransition(view, TransitionIndex(view, *transitions.begin()));
                                return true;
                            }
                            case KeyCode::Plus: case KeyCode::Equals: case KeyCode::KeyPadPlus:
                                ZoomNodeView(view, 1.1f);
                                return true;
                            case KeyCode::Minus: case KeyCode::KeyPadMinus:
                                ZoomNodeView(view, 1.0f / 1.1f);
                                return true;
                            case KeyCode::Escape:
                                if (view.state.selectedNodeIDs.empty() && view.state.selectedFrameIDs.empty())
                                    return false;
                                view.state.selectedNodeIDs.clear();
                                view.state.selectedFrameIDs.clear();
                                return true;
                            case KeyCode::KeyA:
                                if (!ctrl)
                                    return false;
                                // All that shows: what a collapsed frame hides leaves the
                                // selection again as the frame is built.
                                for (const NodeModel& node : view.graph.nodes)
                                    view.state.selectedNodeIDs.insert(node.stableID);
                                for (size_t f = 0; f < view.graph.frames.size(); ++f)
                                    if (f >= view.state.frameBoxes.size() || view.state.frameBoxes[f].w > 0)
                                        view.state.selectedFrameIDs.insert(view.graph.frames[f].stableID);
                                return true;
                            case KeyCode::Return: case KeyCode::Return2: case KeyCode::KeyPadEnter:
                            {
                                NodeViewEdit edit;
                                for (int i = 0; i < (int)view.graph.nodes.size(); ++i)
                                    if (view.state.selectedNodeIDs.count(view.graph.nodes[i].stableID) && !view.graph.nodes[i].reroute)   // a dot doesn't collapse
                                        edit.collapses.push_back({ i, view.graph.nodes[i].collapsed, !view.graph.nodes[i].collapsed });
                                // And the selected frames.
                                for (int f = 0; f < (int)view.graph.frames.size(); ++f)
                                    if (view.state.selectedFrameIDs.contains(view.graph.frames[size_t(f)].stableID))
                                        for (const auto& change : CollapseFrameEdit(view, f, !view.graph.frames[size_t(f)].collapsed).frameChanges)
                                            edit.frameChanges.push_back(change);
                                if (edit.collapses.empty() && edit.frameChanges.empty())
                                    return false;
                                CommitNodeViewEdit(view, edit);
                                return true;
                            }
                            default:
                                return false;
                        }
                    }
                    default: break;
                }
                return false;
            },
            .textID   = TextID::Invalid,
            .styleRef = styles.nodeViewStyleRef,
            .state    = ElementState::None
        };

        auto canvasRes = app.elementStorage.Add(std::move(canvas), LayoutOverride{}.Auto());
        VERIFY(canvasRes.status);
        const tachyon::float3x2 effective =
            tachyon::float3x2::Translate(tachyon::float2{ (float)(view.state.lastInnerSize.x / 2),
                                                  (float)(view.state.lastInnerSize.y / 2) })
            * view.state.transform;
        app.elementStorage.SetContentTransform(canvasRes.ref, effective);
        VERIFY(app.windowRegistry.Add(canvasRes.ref));
        VERIFY(app.elementStorage.BeginChildren());

        const int nodeCount = (int)view.graph.nodes.size();

        // Z-order: last == front. Keep stable across frames; if the node count
        // changed (nodes added / removed), rebuild from scratch.
        if ((int)view.graph.ordering.size() != nodeCount)
        {
            view.graph.ordering.clear();
            view.graph.ordering.reserve(nodeCount);
            for (int i = 0; i < nodeCount; ++i) view.graph.ordering.push_back(i);
        }

        // The colors the app gives (sockets, nodes, frames) as styles: one slot per color shown
        // this frame, numbered as they first come, so the slots are reused from frame to frame
        // and a color being picked changes one in place rather than adding a style a frame.
        constexpr uint32_t kPaletteSize = 4096;
        // Under the canvas: each node view has its own.
        const bool pushedPalette = app.idManager.PushParent(canvasID);
        const ID paletteID = app.idManager.AllocateRangedID(kPaletteSize, "node-view-palette");
        if (pushedPalette)
            (void)app.idManager.PopParent();
        view.state.wireColorStyles.clear();
        auto appColor = [&](tachyon::color4f c) -> tachyon::VisualColorStyleIndex
        {
            const uint32_t key = PackColor(c);
            if (const auto it = view.state.wireColorStyles.find(key); it != view.state.wireColorStyles.end())
                return it->second;
            const uint32_t slot = uint32_t(view.state.wireColorStyles.size());
            const tachyon::VisualColorStyleIndex style = slot < kPaletteSize
                ? app.AppColorStyle(app.idManager.GetSubID(paletteID, slot), c)
                : app.styleManager.RegisterColorStyle(tachyon::ColorStyle::Create(c));   // past the palette: rare
            view.state.wireColorStyles.emplace(key, style);
            return style;
        };
        for (const auto& cnode : view.graph.nodes)
            for (const auto& cprop : cnode.properties)
                (void)appColor(cprop.socketColor);

        // Socket box size, from the .node-socket CSS width; dot and border insets derive from it.
        const int kSocketSize = styles.socketSize;

        // This frame's socket refs for the wire pass. Index: [nodeIdx][propIdx * 2 + isOutput]
        NodeLists<ElementRef>& socketRefs = view.state.socketRefs;
        socketRefs.first.resize(size_t(nodeCount) + 1);
        socketRefs.first[0] = 0;
        for (int n = 0; n < nodeCount; ++n)
            socketRefs.first[size_t(n) + 1] = socketRefs.first[size_t(n)] + uint32_t(view.graph.nodes[n].properties.size() * 2);
        socketRefs.items.assign(socketRefs.first.back(), ElementRef::Invalid());   // not ElementRef{}: that's the root

        // This frame's node refs; the wire pass routes around the node bodies.
        std::vector<ElementRef>& nodeRefs = view.state.nodeRefs;
        nodeRefs.assign(static_cast<size_t>(nodeCount), ElementRef::Invalid());

        // Outputs that drive at least one input, by WireKey of the output's endpoint.
        std::vector<uint32_t>& drivenOutputs = view.state.drivenOutputs;
        drivenOutputs.clear();
        for (const auto& cnode : view.graph.nodes)
            for (const auto& cprop : cnode.properties)
                if (cprop.input.has_value() && cprop.input->valid())
                    drivenOutputs.push_back(WireKey(cprop.input->nodeIdx, cprop.input->propIdx));
        std::sort(drivenOutputs.begin(), drivenOutputs.end());
        // The node's color behind a pin, looked up once for every socket.
        const tachyon::color4f pinBackground = app.theme.GetColor("--bg-raised");

        // -------- Helper: emit one socket Element (circle + drag/drop handler) --------
        // `pinShown` false: the pin shows only while it's hovered or a drop target (a reroute's
        // edges, while the reroute isn't hovered or selected).
        auto emitSocket = [&](int n, int propIdx, bool isOutput, bool readonly,
                              LayoutOverride&& layout, bool pinShown = true) -> ElementRef
        {
            ID sockID = app.idManager.AllocateDynamicID("node-sock");

            PropertyEndpoint self { n, propIdx };

            Element sockElem
            {
                .id = sockID,
                .eventHandler = [&app, view, self, isOutput, readonly, sockID](ElementEvent&& event)->bool
                {
                    if (readonly) return false;

                    if (isOutput)
                    {
                        switch (event.type)
                        {
                            case EventType::MouseDown:
                            {
                                if (!event.state.LeftPressed() || PanDragButton(event.state) != MouseButtons::None) return false;
                                // Arm the drag; pendingConnection activates only once it passes the threshold.
                                view.state.pendingConnection = {};
                                view.state.pendingConnection.press.Press(event, app.elementStorage, app.guiStateManager, {}, { .focus = false, .capture = false });
                                app.guiStateManager.Drag().Begin(
                                    sockID, kSocketPayload, EncodeEndpoint(self),
                                    event.state.screenPos, std::any(),
                                    DragVisualizer{});
                                return true;
                            }
                            case EventType::MouseMove:
                            {
                                if ((event.state.buttons & MouseButtons::Left) == MouseButtons::None) break;
                                app.guiStateManager.Drag().UpdateFromInput(event.state);
                                // Post-threshold: the pending wire is real and tracks the cursor.
                                if (app.guiStateManager.Drag().GetDraggedID() == sockID)
                                {
                                    view.state.pendingConnection.press.Move(event, 0);
                                    view.state.pendingConnection.source        = self;
                                    view.state.pendingConnection.currentScreen = event.state.screenPos;
                                    return true;
                                }
                                return false;
                            }
                            case EventType::MouseUp:
                            {
                                // Cancel (e.g. released on the source); a target's Drop clears it too.
                                CancelConnection(view);
                                return true;
                            }
                            // A wire dragged from an input connects here when it may.
                            case EventType::DragEnter:
                            case EventType::DragOver:
                            {
                                if (event.state.dragPayloadType != kInputSocketPayload) return false;
                                return ConnectionAllowed(view, self, DecodeEndpoint(event.state.dragPayloadValue));
                            }
                            case EventType::Drop:
                            {
                                if (event.state.dragPayloadType != kInputSocketPayload) return false;
                                const PropertyEndpoint in = DecodeEndpoint(event.state.dragPayloadValue);
                                if (!ConnectionAllowed(view, self, in)) return false;
                                FinishConnection(view, self, in);
                                return true;
                            }
                            default: break;
                        }
                        return false;
                    }
                    else
                    {
                        switch (event.type)
                        {
                            case EventType::MouseDown:
                            {
                                // A wired input re-drags its wire from the source output (rewire
                                // elsewhere, or disconnect in empty space); an unwired one starts a
                                // new wire towards an output. Either starts on the first real move,
                                // so a plain click is harmless.
                                if (!event.state.LeftPressed() || PanDragButton(event.state) != MouseButtons::None) return false;
                                auto& prop = view.graph.nodes[self.nodeIdx].properties[self.propIdx];
                                const bool wired = prop.input.has_value() && prop.input->valid();
                                view.state.pendingConnection = {};
                                view.state.pendingConnection.press.Press(event, app.elementStorage, app.guiStateManager, {}, { .focus = false, .capture = false });
                                app.guiStateManager.Drag().Begin(
                                    sockID, wired ? kSocketPayload : kInputSocketPayload, EncodeEndpoint(wired ? *prop.input : self),
                                    event.state.screenPos, std::any(), DragVisualizer{});
                                return true;
                            }
                            case EventType::MouseMove:
                            {
                                if ((event.state.buttons & MouseButtons::Left) == MouseButtons::None) break;
                                app.guiStateManager.Drag().UpdateFromInput(event.state);
                                if (app.guiStateManager.Drag().GetDraggedID() != sockID) return false;
                                // First post-threshold move: a wired input is detached from its
                                // source and the loose end handed to the dragged wire, which
                                // starts at the source output and follows the cursor. An unwired
                                // one's wire starts here.
                                if (!view.state.pendingConnection.IsActive())
                                {
                                    auto& prop = view.graph.nodes[self.nodeIdx].properties[self.propIdx];
                                    if (prop.input.has_value() && prop.input->valid())
                                    {
                                        view.state.pendingConnection.source        = *prop.input;
                                        view.state.pendingConnection.detachedInput = self;
                                        prop.input = PropertyEndpoint{};
                                    }
                                    else
                                    {
                                        view.state.pendingConnection.source    = self;
                                        view.state.pendingConnection.fromInput = true;
                                    }
                                    view.state.pendingConnection.press.Move(event, 0);
                                }
                                view.state.pendingConnection.currentScreen = event.state.screenPos;
                                return true;
                            }
                            case EventType::MouseUp:
                            {
                                // Ends a detach drag or an armed click; a socket drop is handled by its Drop.
                                CancelConnection(view);
                                return true;
                            }
                            case EventType::DragEnter:
                            case EventType::DragOver:
                            {
                                if (event.state.dragPayloadType != kSocketPayload) return false;
                                // false refuses the drop here.
                                return ConnectionAllowed(view, DecodeEndpoint(event.state.dragPayloadValue), self);
                            }
                            case EventType::Drop:
                            {
                                if (event.state.dragPayloadType != kSocketPayload) return false;
                                PropertyEndpoint src = DecodeEndpoint(event.state.dragPayloadValue);
                                if (!ConnectionAllowed(view, src, self)) return false;  // delegate-gated
                                FinishConnection(view, src, self);
                                return true;
                            }
                            default: break;
                        }
                        return false;
                    }
                },
                .styleRef = styles.nodeSocketStyleRef,
                .state    = app.guiStateManager.GetCurrentState(sockID)
            };
            auto res = app.elementStorage.Add(std::move(sockElem), std::move(layout));
            VERIFY(res.status);
            VERIFY(app.windowRegistry.Add(res.ref));

            // Highlight rules:
            //  - OUTPUT: on hover, and while a wire dragged from an input hovers it and may
            //    connect (IsDropTargetFor is live; GetDropTargetID is only set on release).
            //  - INPUT, mid-drag: while the drag hovers it and the connection is allowed.
            //  - INPUT, at rest: on hover when it has a connection to drag out.
            const tachyon::color4f dotColor = view.graph.nodes[n].properties[propIdx].socketColor;
            const bool hovered = (app.guiStateManager.GetCurrentState(sockID) & ElementState::Hover) != ElementState::None;
            bool highlight;
            if (isOutput)
            {
                const bool dropTarget = app.guiStateManager.Drag().IsDropTargetFor(sockID, kInputSocketPayload) &&
                                        ConnectionAllowed(view, self, view.state.pendingConnection.source);
                if (dropTarget)
                    view.state.pendingConnection.target = self;
                highlight = hovered || dropTarget;
            }
            else
            {
                const auto& p = view.graph.nodes[n].properties[propIdx];
                const bool connected = p.input.has_value() && p.input->valid();
                const bool dropTarget = app.guiStateManager.Drag().IsDropTargetFor(sockID, kSocketPayload) &&
                                        ConnectionAllowed(view, view.state.pendingConnection.source, self);
                if (dropTarget)
                    view.state.pendingConnection.target = self;
                highlight = dropTarget || (!readonly && connected && hovered && !view.state.pendingConnection.IsActive());
            }

            // A pin on the node's edge: filled when connected, a ring when not, with an
            // outline in the node's color. The hit region is the full element rect.
            const auto& socketProp = view.graph.nodes[n].properties[propIdx];
            const bool  connected  = isOutput ? std::binary_search(drivenOutputs.begin(), drivenOutputs.end(), WireKey(n, propIdx))
                                              : socketProp.input.has_value() && socketProp.input->valid();
            if (pinShown || highlight)
            {
                // The radii worked out here: the callback holds only what it draws, small
                // enough for std::function to keep without an allocation for every socket.
                const float ring = app.styleManager.Px(2.0f);
                const float pin  = (highlight ? app.styleManager.Px(1.0f) : 0.0f) + (float)kSocketSize - app.styleManager.Px(2.0f);
                const float back = highlight ? pin + app.styleManager.Px(6.0f) : pin + 2.0f * ring;   // the halo, or the outline
                const float hole = connected ? 0.0f : pin - 2.0f * ring;
                VERIFY(app.elementStorage.AddCustomDraw(res.ref,
                    [dotColor, nodeColor = pinBackground, pin, back, hole, highlight](tachyon::CustomDrawContext& ctx)
                    {
                        const auto inner = ctx.ElementInnerRect();
                        // Socket centre. Rows are two grid cells tall and the socket is
                        // centred in the row, so this lands on the mid-row grid line.
                        const tachyon::float2 center{ inner.w * 0.5f, inner.h * 0.5f };
                        // A soft white halo behind a highlighted pin, else an outline in the node's color.
                        ctx.RenderDot(center, back, highlight ? tachyon::color4f{ 1.0f, 1.0f, 1.0f, 0.5f } : nodeColor);
                        ctx.RenderDot(center, pin, dotColor);
                        if (hole > 0.0f)   // not connected: a ring
                            ctx.RenderDot(center, hole, nodeColor);
                    }));
            }

            ShowPinTooltip(app, view.graph, sockID, self, isOutput);
            return res.ref;
        };

        // .node top chrome (border + padding); the header absorbs it so rows start on the grid.
        int32_t nodeTopChromeV = 0;
        // Socket centre depth inside the node's left/right border-box edge (chrome + half
        // a socket). Offsetting by it centres the dot on the border; overflow:visible
        // lets the outside half still hit-test.
        int32_t socketInsetL = kSocketSize / 2;
        int32_t socketInsetR = kSocketSize / 2;
        // .node bottom chrome; the last row gives it back so the bottom lands on the grid.
        int32_t nodeBottomChromeV = 0;
        // .node left chrome: where its rows start, which a stand-in's sockets are placed from.
        int32_t nodeLeftChrome = 0;
        if (const tachyon::LayoutStyle* nodeLS = app.styleManager.GetLayoutStyle(styles.nodeStyleRef.layoutStyleIndex))
        {
            nodeLeftChrome    = nodeLS->borderWidths.left + nodeLS->padding.left;
            nodeTopChromeV    = nodeLS->borderWidths.top + nodeLS->padding.top;
            nodeBottomChromeV = nodeLS->borderWidths.bottom + nodeLS->padding.bottom;
            socketInsetL  += nodeLS->borderWidths.left  + nodeLS->padding.left;
            socketInsetR  += nodeLS->borderWidths.right + nodeLS->padding.right;
        }
        // A state's border (.node-state), top and bottom alike: its header fills the rest.
        int32_t nodeBorderV = 0;
        if (const tachyon::LayoutStyle* stateLS = app.styleManager.GetLayoutStyle(styles.nodeStateStyleRef.layoutStyleIndex))
            nodeBorderV = stateLS->borderWidths.top;
        // A state's edge in its own color: the border and corners its style has.
        BoxEdges   stateEdgeWidths = BoxEdges(uint16_t(std::max(1, app.styleManager.Px(1))));
        BoxCorners stateEdgeRadius {};
        if (const VisualBoxStyle* stateBox = app.styleManager.GetVisualBoxStyle(styles.nodeStateStyleRef.visualBoxStyleIndex, ElementState::None))
        {
            stateEdgeWidths = stateBox->borderWidths;
            stateEdgeRadius = stateBox->borderRadius;
        }
        // A node's own color over its body (--node-bg), `amount` of the way: opaque, as the
        // body is under it. A node without a color of its own has the accent.
        const tachyon::color4f nodeBody = app.theme.GetColor("--node-bg", tachyon::color4f{ 0.12f, 0.14f, 0.16f, 1.0f });
        const tachyon::color4f accentColor = app.theme.GetColor("--accent", tachyon::color4f{ 0.42f, 0.61f, 1.0f, 1.0f });
        auto OverNodeBody = [&nodeBody](tachyon::color4f color, float amount) {
            auto mix = [amount](float a, float b) { return a + (b - a) * amount; };
            return tachyon::color4f{ mix(nodeBody.r, color.r), mix(nodeBody.g, color.g), mix(nodeBody.b, color.b), 1.0f };
        };

        // A field over a title or a label being renamed, the focus in it (view.state.renameText).
        // Enter keeps the new text, as does going elsewhere; Escape keeps the old one. True
        // once it's done, with `keep` saying which. The key is taken: the focus goes back to
        // the canvas, where Enter would otherwise collapse a frame and Escape clear the selection.
        auto renameField = [&](const char* name, StyleRef style, IntRect rect, bool& keep) -> bool
        {
            const ID fieldID = app.idManager.AllocateDynamicID(name);
            const ID focused = app.guiStateManager.Interaction().GetFocusedID();
            keep = view.state.renameFocused && focused != fieldID;
            bool cancel = false;
            if (app.inputManager && view.state.renameFocused && focused == fieldID)
            {
                const auto& events = app.inputManager->GetRecordedEvents();
                for (size_t e = 0; e < events.size(); ++e)
                {
                    if (events[e].type != EventType::KeyDown || events[e].consumed) continue;
                    switch (events[e].state.lastKey)
                    {
                        case KeyCode::Return: case KeyCode::Return2: case KeyCode::KeyPadEnter:
                            keep = true; app.inputManager->ConsumeEvent(e); break;
                        case KeyCode::Escape:
                            cancel = true; app.inputManager->ConsumeEvent(e); break;
                        default: break;
                    }
                }
            }
            if (cancel || keep)
            {
                keep = keep && !cancel;
                if (focused == fieldID)
                    app.guiStateManager.Interaction().SetFocusID(canvasID);
                return true;
            }
            if (!view.state.renameFocused)
            {
                // Without scrolling to it: it opens where it was asked for, and the canvas's
                // scroll would move the nodes away from what the canvas draws itself (wires,
                // arrows), which its pan and zoom place instead.
                app.guiStateManager.Interaction().SetFocusIDNoScroll(fieldID);
                view.state.renameFocused = true;
            }
            app.Field(fieldID, view.state.renameText, TextEditBehavior::ContinuousUpdate, style,
                  LayoutOverride{}.FixedSize(Pixels{ rect.w }, Pixels{ rect.h }).Absolute(rect.x, rect.y));
            return false;
        };

        // ---- State machine: the transitions' labels, and the field relabelling one ----
        std::vector<TransitionLabel> transitionLabels;
        // The time in the active state, its text and size; and each nested state's stacked
        // box behind it, in the state's colors.
        StateMarks stateMarks;
        if (stateMachine && view.graph.activeStateTime >= 0.0f && view.graph.activeState != ID::Invalid())
        {
            char time[32];
            std::snprintf(time, sizeof(time), "%.2f s", double(view.graph.activeStateTime));
            stateMarks.timeText = app.textSystem->RegisterText(app.idManager.AllocateDynamicID("state-time"), time, styles.nodeStateTimeStyleRef, ElementState::None);
            const TextMeasurement m = app.textSystem->MeasureText(stateMarks.timeText, TextWrapContext{});
            stateMarks.timeSize = { m.maxWidth, m.maxHeight };
        }
        if (stateMachine)
        {
            tachyon::color4f halo = app.theme.GetColor("--ok", tachyon::color4f{ 0.31f, 0.77f, 0.54f, 1.0f });
            halo.a *= 0.18f;
            stateMarks.activeHalo = app.styleManager.RegisterColorStyle(tachyon::ColorStyle::Create(halo));
            stateMarks.canvas = app.styleManager.RegisterColorStyle(tachyon::ColorStyle::Create(
                app.theme.GetColor("--bg-canvas", tachyon::color4f{ 0.05f, 0.06f, 0.07f, 1.0f })));
        }
        const int2    labelPad{ app.styleManager.Px(6), app.styleManager.Px(1) };   // the chip round a label's text
        const int32_t labelMargin = app.styleManager.Px(4);                     // between a label and its arrow
        view.state.transitionLabelBoxes.clear();
        if (stateMachine)
        {
            // The transition under the pointer last frame, its arrow or its label.
            const std::optional<ID> hoveredTransition =
                view.state.hoveredTransition.Shown(app.guiStateManager.Interaction().GetHoveredID() == canvasID);
            for (const StateTransition& t : view.graph.transitions)
            {
                if (t.label.empty() || view.state.renamingTransition == t.stableID)
                    continue;
                ElementState labelState = ElementState::None;
                if (hoveredTransition == t.stableID)                labelState |= ElementState::Hover;
                if (view.state.selectedTransitionIDs.contains(t.stableID)) labelState |= ElementState::Selected;
                [[maybe_unused]] const bool pushedLabel = app.idManager.PushParent(IDManager::ScopedID(canvasID, t.stableID));
                const ID labelID = app.idManager.AllocateDynamicID("transition-label");
                if (pushedLabel)
                    (void)app.idManager.PopParent();
                const TextID text = app.textSystem->RegisterText(labelID, t.label, styles.nodeTransitionLabelStyleRef, labelState);
                const TextMeasurement m = app.textSystem->MeasureText(text, TextWrapContext{});
                const TransitionPath path = StateTransitionPath(view, t, transitionGap, transitionLoop);
                if (!path.valid)
                    continue;
                const int2 size{ m.maxWidth + 2 * labelPad.x, m.maxHeight + 2 * labelPad.y };
                const int2 centre = TransitionLabelCentre(path, size, labelMargin);
                const IntRect chip{ centre.x - size.x / 2, centre.y - size.y / 2, size.x, size.y };
                transitionLabels.push_back({ t.stableID, text, { m.maxWidth, m.maxHeight }, chip, labelState });
                view.state.transitionLabelBoxes.push_back({ t.stableID, chip });
            }
            if (view.state.renamingTransition)
            {
                const int t = TransitionIndex(view, *view.state.renamingTransition);
                const StateTransition& transition = view.graph.transitions[size_t(t)];
                const TransitionPath path = StateTransitionPath(view, transition, transitionGap, transitionLoop);
                // Exactly where the label is: its chip round the text as typed so far (an
                // empty one a few characters wide), growing as it's typed.
                const TextID measured = app.textSystem->RegisterText(app.idManager.AllocateDynamicID("transition-rename-measure"),
                                                                 view.state.renameText.empty() ? std::string("    ") : view.state.renameText,
                                                                 styles.nodeTransitionLabelStyleRef, ElementState::None);
                const TextMeasurement m = app.textSystem->MeasureText(measured, TextWrapContext{});
                const int2 size{ m.maxWidth + 2 * labelPad.x, m.maxHeight + 2 * labelPad.y };
                const int2 centre = TransitionLabelCentre(path, size, labelMargin);
                bool keep = false;
                if (renameField("transition-rename", styles.nodeTransitionRenameStyleRef,
                                IntRect{ centre.x - size.x / 2, centre.y - size.y / 2, size.x, size.y }, keep))
                {
                    if (keep && view.state.renameText != transition.label)
                    {
                        StateTransition relabelled = transition;
                        relabelled.label = view.state.renameText;
                        CommitNodeViewEdit(view, NodeViewEdit{ .transitionChanges = { { t, transition, relabelled } } });
                    }
                    view.state.renamingTransition.reset();
                }
            }
        }

        // ---- Frames: behind the wires and the nodes ----
        // Their boxes are drawn in the canvas's own pass, before the wires; here are the parts
        // that take the mouse, emitted first so wires and nodes win the hits: the title (a
        // drag moves the frame and what's inside it, a double-click renames it) and the right
        // and bottom edges and the corner between (a drag resizes it). The rest of the box
        // takes no input, so a marquee or a pan starts inside it as anywhere on the canvas.
        view.state.gridSize = styles.nodeGridSize;
        const int32_t frameGrid = std::max(1, styles.nodeGridSize);
        const int32_t frameBar  = 2 * frameGrid;   // the title bar: one row pitch, as a node's header
        struct DrawnFrame { ElementRef title; int2 size; ElementState state; tachyon::VisualColorStyleIndex fill, band; VisualBoxStyleIndex edge; };
        // A frame's edge while nothing lights it: its color, or the theme's for one without.
        BoxCorners frameRadius {};
        if (const VisualBoxStyle* frameBox = app.styleManager.GetVisualBoxStyle(styles.nodeFrameStyleRef.visualBoxStyleIndex, ElementState::None))
            frameRadius = frameBox->borderRadius;
        const BoxEdges frameEdgeWidths = BoxEdges(uint16_t(std::max(1, app.styleManager.Px(1))));
        // An edge's color is a palette slot, so its outline is one box style per slot.
        auto frameEdge = [&](tachyon::color4f c) {
            const tachyon::color4f clamped{ std::clamp(c.r, 0.0f, 1.0f), std::clamp(c.g, 0.0f, 1.0f),
                                            std::clamp(c.b, 0.0f, 1.0f), std::clamp(c.a, 0.0f, 1.0f) };
            return app.styleManager.RegisterOutline(frameEdgeWidths, frameRadius, appColor(clamped));
        };
        const VisualBoxStyleIndex neutralFrameEdge = frameEdge(app.theme.GetColor("--frame-border", tachyon::color4f{ 0.56f, 0.59f, 0.65f, 0.28f }));
        std::vector<DrawnFrame> drawnFrames;
        // Nodes inside a collapsed frame: which frame (-1: none), and, for those with wires
        // crossing its edge, the box and their sockets on it (property, output, row).
        std::vector<int>&           nodeHiddenBy = view.state.nodeHiddenBy;
        std::vector<IntRect>&       hiddenBox    = view.state.hiddenBox;
        NodeLists<NodeHiddenPort>&  hiddenPorts  = view.state.hiddenPorts;
        nodeHiddenBy.assign(size_t(nodeCount), -1);
        hiddenBox.assign(size_t(nodeCount), IntRect{});
        hiddenPorts.items.clear();
        hiddenPorts.first.assign(size_t(nodeCount) + 1, 0);
        {
            // Frames gone (the app's own edit, an undo) drop out of the selection and the drag.
            std::erase_if(view.state.selectedFrameIDs, [view](ID id) {
                return std::none_of(view.graph.frames.begin(), view.graph.frames.end(), [id](const NodeFrame& f) { return f.stableID == id; });
            });
            auto frameIndex = [view](ID id) {
                for (int f = 0; f < (int)view.graph.frames.size(); ++f)
                    if (view.graph.frames[size_t(f)].stableID == id) return f;
                return -1;
            };
            if (view.state.frameDrag.press.IsHeld() && frameIndex(view.state.frameDrag.frameID) < 0)
                view.state.frameDrag = {};
            if (view.state.renamingFrame && frameIndex(*view.state.renamingFrame) < 0)
                view.state.renamingFrame.reset();

            const int32_t minWidth = 6 * frameGrid, minHeight = 2 * frameBar;
            const int32_t grip = app.styleManager.Px(6);
            const bool    snap = styles.nodeGridSize > 0 && view.graph.snapToGrid;
            const int     frameCount = (int)view.graph.frames.size();
            for (NodeFrame& frame : view.graph.frames)
            {
                // On the grid when nodes are, whole cells big, and never smaller than a title
                // bar over a row.
                if (snap)
                {
                    frame.pos  = { SnapToGrid(frame.pos.x, frameGrid), SnapToGrid(frame.pos.y, frameGrid) };
                    frame.size = { SnapToGrid(frame.size.x, frameGrid), SnapToGrid(frame.size.y, frameGrid) };
                }
                frame.size = { std::max(frame.size.x, minWidth), std::max(frame.size.y, minHeight) };
            }
            // What a collapsed frame holds is fixed as it collapses; one the app collapsed by
            // setting the flag notes it now. Expanded, it goes by what lies inside it again.
            for (int f = 0; f < frameCount; ++f)
            {
                NodeFrame& frame = view.graph.frames[size_t(f)];
                if (!frame.collapsed)
                    frame.members.reset();
                else if (!frame.members)
                {
                    frame.collapsed = false;
                    frame.members = CollapseFrameEdit(view, f, true).frameChanges[0].to.members;
                    frame.collapsed = true;
                }
            }

            // What the collapsed frames hide: the frames and nodes each holds, the outermost
            // one standing for them (the largest first). A member is found by its stableID in
            // the nodes and frames sorted by it, not by a search of the members for each node.
            std::vector<int> frameHiddenBy(size_t(frameCount), -1);
            const bool anyCollapsed = std::any_of(view.graph.frames.begin(), view.graph.frames.end(), [](const NodeFrame& f) { return f.collapsed; });
            if (anyCollapsed)
            {
                auto byID = [](std::vector<std::pair<ID, int>>& table, const auto& items) {
                    table.clear();
                    for (int i = 0; i < (int)items.size(); ++i)
                        table.push_back({ items[size_t(i)].stableID, i });
                    std::sort(table.begin(), table.end());
                };
                byID(view.state.nodesByID, view.graph.nodes);
                byID(view.state.framesByID, view.graph.frames);
                auto find = [](const std::vector<std::pair<ID, int>>& table, ID id) {
                    const auto it = std::lower_bound(table.begin(), table.end(), std::pair<ID, int>{ id, INT_MIN });
                    return it != table.end() && it->first == id ? it->second : -1;
                };
                std::vector<int> byArea(static_cast<size_t>(frameCount));
                for (int f = 0; f < frameCount; ++f) byArea[size_t(f)] = f;
                std::stable_sort(byArea.begin(), byArea.end(), [view](int a, int b) {
                    const int2 sa = view.graph.frames[size_t(a)].size, sb = view.graph.frames[size_t(b)].size;
                    return int64_t(sa.x) * sa.y > int64_t(sb.x) * sb.y;
                });
                for (const int f : byArea)
                {
                    const NodeFrame& outer = view.graph.frames[size_t(f)];
                    if (!outer.collapsed || !outer.members || frameHiddenBy[size_t(f)] >= 0) continue;
                    for (const ID member : *outer.members)
                    {
                        if (const int n = find(view.state.nodesByID, member); n >= 0)
                        {
                            if (nodeHiddenBy[size_t(n)] < 0)
                                nodeHiddenBy[size_t(n)] = f;
                        }
                        else if (const int other = find(view.state.framesByID, member); other >= 0 && other != f && frameHiddenBy[size_t(other)] < 0)
                            frameHiddenBy[size_t(other)] = f;
                    }
                }
            }
            for (int n = 0; n < nodeCount; ++n)
            {
                NodeModel& node = view.graph.nodes[size_t(n)];
                node.hidden = nodeHiddenBy[size_t(n)] >= 0;
                if (node.hidden)
                    view.state.selectedNodeIDs.erase(node.stableID);   // what can't be seen isn't selected
            }

            // A collapsed frame's rows: an input for each wire coming in from outside it, an
            // output for each output inside it feeding a node outside, in node order.
            std::vector<std::vector<PropertyEndpoint>>& portsIn  = view.state.framePortsIn;
            std::vector<std::vector<PropertyEndpoint>>& portsOut = view.state.framePortsOut;
            for (auto* ports : { &portsIn, &portsOut })
            {
                ports->resize(size_t(frameCount));
                for (std::vector<PropertyEndpoint>& list : *ports)
                    list.clear();
            }
            for (int n = 0; n < nodeCount; ++n)
            {
                const int inside = nodeHiddenBy[size_t(n)];
                const auto& props = view.graph.nodes[size_t(n)].properties;
                for (int p = 0; p < (int)props.size(); ++p)
                {
                    const auto& source = props[size_t(p)].input;
                    if (!source || !source->valid() || source->nodeIdx >= nodeCount ||
                        size_t(source->propIdx) >= view.graph.nodes[size_t(source->nodeIdx)].properties.size()) continue;
                    const int from = nodeHiddenBy[size_t(source->nodeIdx)];
                    if (inside >= 0 && from != inside)
                        portsIn[size_t(inside)].push_back({ n, p });
                    if (from >= 0 && from != inside)
                    {
                        auto& outs = portsOut[size_t(from)];
                        if (std::find(outs.begin(), outs.end(), *source) == outs.end())
                            outs.push_back(*source);
                    }
                }
            }
            for (auto& outs : portsOut)
                std::sort(outs.begin(), outs.end(), [](PropertyEndpoint a, PropertyEndpoint b) {
                    return a.nodeIdx != b.nodeIdx ? a.nodeIdx < b.nodeIdx : a.propIdx < b.propIdx;
                });

            view.state.frameBoxes.assign(size_t(frameCount), IntRect{});
            for (int f = 0; f < frameCount; ++f)
            {
                NodeFrame& frame = view.graph.frames[size_t(f)];
                if (frameHiddenBy[size_t(f)] >= 0)
                    continue;   // inside a collapsed frame: not shown

                // Collapsed: a node-like box, no wider than a wide node, a row per port.
                const int rows = int(std::max(portsIn[size_t(f)].size(), portsOut[size_t(f)].size()));
                const IntRect box = frame.collapsed
                    ? IntRect{ frame.pos.x, frame.pos.y, std::min(frame.size.x, 16 * frameGrid), frameBar + rows * frameBar + (rows > 0 ? frameGrid : 0) }
                    : IntRect{ frame.pos.x, frame.pos.y, frame.size.x, frame.size.y };
                view.state.frameBoxes[size_t(f)] = box;
                if (frame.collapsed)
                {
                    // Where each hidden node's crossing sockets go: on the box's edges, by row.
                    for (int r = 0; r < (int)portsIn[size_t(f)].size(); ++r)
                    {
                        const PropertyEndpoint e = portsIn[size_t(f)][size_t(r)];
                        hiddenBox[size_t(e.nodeIdx)] = box;
                        hiddenPorts.items.push_back({ e.nodeIdx, e.propIdx, false, r });
                    }
                    for (int r = 0; r < (int)portsOut[size_t(f)].size(); ++r)
                    {
                        const PropertyEndpoint e = portsOut[size_t(f)][size_t(r)];
                        hiddenBox[size_t(e.nodeIdx)] = box;
                        hiddenPorts.items.push_back({ e.nodeIdx, e.propIdx, true, r });
                    }
                }

                const ID frameID = frame.stableID;
                [[maybe_unused]] const bool pushed = app.idManager.PushParent(IDManager::ScopedID(canvasID, frameID));
                const ID titleID = app.idManager.AllocateDynamicID("frame-title");
                const ID gripIDs[3] = { app.idManager.AllocateDynamicID("frame-right"), app.idManager.AllocateDynamicID("frame-bottom"),
                                        app.idManager.AllocateDynamicID("frame-corner") };

                // The box shows the title's and the grips' hover, and its selection.
                ElementState state = app.guiStateManager.GetCurrentState(titleID) & (ElementState::Hover | ElementState::Active);
                for (const ID g : gripIDs)
                    state |= app.guiStateManager.GetCurrentState(g) & ElementState::Hover;
                if (view.state.selectedFrameIDs.contains(frameID))
                    state |= ElementState::Selected;

                // A press on the title or a grip: what it moves, as it is now.
                auto press = [&app, view, frameID, frameIndex](const ElementEvent& event, FrameEdges edges)
                {
                    const int index = frameIndex(frameID);
                    if (index < 0) return;
                    FrameDrag& drag = view.state.frameDrag;
                    drag = FrameDrag{ .frameID = frameID, .edges = edges };
                    // The canvas has the focus already; the moves, release and Escape come here.
                    drag.press.Press(event, app.elementStorage, app.guiStateManager, {}, { .atOnce = edges != FrameEdges::None, .focus = false });
                    drag.frames.push_back({ index, view.graph.frames[size_t(index)] });
                    if (edges == FrameEdges::None)
                    {
                        // A move takes the frames it holds along (wholly inside it, or, collapsed,
                        // the ones it held then), and the nodes any of them holds.
                        const NodeFrame& outer = view.graph.frames[size_t(index)];
                        for (int other = 0; other < (int)view.graph.frames.size(); ++other)
                        {
                            const NodeFrame& inner = view.graph.frames[size_t(other)];
                            const bool held = outer.collapsed && outer.members
                                ? std::find(outer.members->begin(), outer.members->end(), inner.stableID) != outer.members->end()
                                : inner.pos.x >= outer.pos.x && inner.pos.y >= outer.pos.y
                                  && inner.pos.x + inner.size.x <= outer.pos.x + outer.size.x
                                  && inner.pos.y + inner.size.y <= outer.pos.y + outer.size.y;
                            if (other != index && held)
                                drag.frames.push_back({ other, inner });
                        }
                        std::unordered_set<int> nodes;
                        for (const auto& [moved, before] : drag.frames)
                            for (const int n : NodesInFrame(view, moved))
                                if (nodes.insert(n).second)
                                    drag.nodes.push_back({ n, view.graph.nodes[size_t(n)].pos });
                    }
                };
                // The frames and nodes as they were at the press: Escape, or before a move.
                auto restore = [view]
                {
                    for (const auto& [index, before] : view.state.frameDrag.frames)
                        if (index < (int)view.graph.frames.size()) view.graph.frames[size_t(index)] = before;
                    for (const auto& [index, pos] : view.state.frameDrag.nodes)
                        if (index < (int)view.graph.nodes.size()) view.graph.nodes[size_t(index)].pos = pos;
                };
                // The drag let go: one edit, from the frames and nodes as they were to as they are.
                auto finish = [view]
                {
                    NodeViewEdit edit;
                    for (const auto& [index, before] : view.state.frameDrag.frames)
                        if (index < (int)view.graph.frames.size() && !(view.graph.frames[size_t(index)] == before))
                            edit.frameChanges.push_back({ index, before, view.graph.frames[size_t(index)] });
                    for (const auto& [index, pos] : view.state.frameDrag.nodes)
                        if (index < (int)view.graph.nodes.size() && !(view.graph.nodes[size_t(index)].pos == pos))
                            edit.moves.push_back({ index, pos, view.graph.nodes[size_t(index)].pos });
                    view.state.frameDrag = {};
                    CommitNodeViewEdit(view, edit);
                };

                // Collapsed, a node's box under the title: its header in the frame's tint, and a
                // row per port, the input's name at the left, the output's at the right.
                if (frame.collapsed)
                {
                    const ID boxID = app.idManager.AllocateDynamicID("frame-box");
                    auto boxRes = app.elementStorage.Add(Element{ .id = boxID, .styleRef = styles.nodeStyleRef, .flags = ElementFlags::NoInput, .state = state },
                                                     LayoutOverride{}.FixedSize(Pixels{ box.w }, Pixels{ box.h }).Absolute(box.x, box.y));
                    VERIFY(boxRes.status);
                    VERIFY(app.windowRegistry.Add(boxRes.ref));
                    VERIFY(app.elementStorage.BeginChildren());
                    tachyon::VisualColorStyleIndex tint{};
                    if (frame.color.a > 0.0f)
                        tint = appColor(tachyon::color4f{ frame.color.r, frame.color.g, frame.color.b, frame.color.a * 0.32f });
                    auto headerRes = app.elementStorage.Add(Element{ .id = app.idManager.AllocateDynamicID("frame-box-header"),
                                                                 .styleRef = styles.nodeHeaderStyleRef, .flags = ElementFlags::NoInput,
                                                                 .state = state, .colorStyleIndex = tint },
                                                        LayoutOverride{}.Height(Pixels{ std::max(1, frameBar - nodeTopChromeV) }));
                    VERIFY(headerRes.status);
                    VERIFY(app.windowRegistry.Add(headerRes.ref));
                    // A port's name: its node's title, and its pin's name when it has one. Built
                    // in the view's string, which Text has copied by the next one.
                    auto portName = [view](const std::vector<PropertyEndpoint>& ports, int r) -> std::string_view {
                        std::string& text = view.state.portText;
                        text.clear();
                        if (r >= (int)ports.size())
                            return text;
                        const PropertyEndpoint e = ports[size_t(r)];
                        const NodeModel& node = view.graph.nodes[size_t(e.nodeIdx)];
                        const std::string& pin = node.properties[size_t(e.propIdx)].name;
                        text = node.title;
                        if (!pin.empty())
                            text.append(".").append(pin);
                        return text;
                    };
                    for (int r = 0; r < rows; ++r)
                    {
                        const ID rowID = app.idManager.AllocateDynamicID("frame-port-row");
                        auto rowRes = app.elementStorage.Add(Element{ .id = rowID, .styleRef = styles.nodeFramePortsStyleRef, .flags = ElementFlags::NoInput },
                                                         LayoutOverride{}.Height(Pixels{ frameBar }));
                        VERIFY(rowRes.status);
                        VERIFY(app.windowRegistry.Add(rowRes.ref));
                        VERIFY(app.elementStorage.BeginChildren());
                        app.Text(app.idManager.AllocateDynamicID("frame-port-in"), portName(portsIn[size_t(f)], r), styles.nodeFramePortStyleRef, LayoutOverride{}.FlexGrow(1));
                        app.Text(app.idManager.AllocateDynamicID("frame-port-out"), portName(portsOut[size_t(f)], r), styles.nodeFramePortOutStyleRef, LayoutOverride{}.FlexGrow(1));
                        VERIFY(app.elementStorage.EndChildren());
                    }
                    VERIFY(app.elementStorage.EndChildren());
                }

                Element title
                {
                    .id = titleID,
                    .eventHandler = [&app, view, canvasID, frameID, titleID, frameIndex, press, restore, finish,
                                     frameGrid, snap, chevron = app.styleManager.Px(28)](ElementEvent&& event) -> bool
                    {
                        FrameDrag& drag = view.state.frameDrag;
                        switch (event.type)
                        {
                            case EventType::MouseDown:
                            {
                                // A right press is the canvas's: a pan, or this frame's menu.
                                if (!event.state.LeftPressed() || PanDragButton(event.state) != MouseButtons::None) return false;
                                TakeFocus(app.guiStateManager, canvasID);
                                const int index = frameIndex(frameID);
                                if (index < 0) return false;
                                // The chevron at the title's left collapses or expands it.
                                if (NodeViewScreenToCanvas(view, event.state.screenPos).x < float(view.graph.frames[size_t(index)].pos.x + chevron))
                                {
                                    CommitNodeViewEdit(view, CollapseFrameEdit(view, index, !view.graph.frames[size_t(index)].collapsed));
                                    return true;
                                }
                                const DoubleClickTracker::Result clicks = view.state.frameDoubleClick.Update(frameID);
                                if (clicks.sameAsPrevious && clicks.elapsedMs < DoubleClickMilliseconds())
                                {
                                    view.state.frameDoubleClick.Reset();
                                    RenameFrame(view, index);
                                    return true;
                                }
                                // Selected as a node is: Shift adds it, Ctrl toggles it, a plain
                                // click on one not selected selects it alone.
                                const bool shift = (event.state.modifiers & KeyModifier::Shift)   != KeyModifier::None;
                                const bool ctrl  = (event.state.modifiers & KeyModifier::Control) != KeyModifier::None;
                                // A slow second click on the one thing selected renames it, on the
                                // release: the press may still become a move.
                                const bool renameOnRelease = !shift && !ctrl && clicks.IsSlowSecondClick() &&
                                                             view.state.selectedNodeIDs.empty() &&
                                                             view.state.selectedFrameIDs.size() == 1 &&
                                                             view.state.selectedFrameIDs.contains(frameID);
                                if (shift)
                                    view.state.selectedFrameIDs.insert(frameID);
                                else if (ctrl)
                                {
                                    if (!view.state.selectedFrameIDs.erase(frameID)) view.state.selectedFrameIDs.insert(frameID);
                                }
                                else if (!view.state.selectedFrameIDs.contains(frameID))
                                {
                                    view.state.selectedNodeIDs.clear();
                                    view.state.selectedFrameIDs = { frameID };
                                }
                                press(event, FrameEdges::None);
                                drag.renameOnRelease = renameOnRelease;
                                return true;
                            }
                            case EventType::MouseMove:
                            {
                                if (!drag.press.IsPressed(titleID) || drag.frames.empty()) return false;
                                if (!drag.press.Move(event, app.styleManager.Px(kDragStartDistance))) return true;
                                // Everything moves by the frame's own step, so what's inside keeps
                                // its place in it, on the grid when the frame is.
                                const int2 raw   = drag.press.drag.LocalDelta(event, app.elementStorage);
                                const int2 start = drag.frames[0].second.pos;
                                const int2 to    = snap ? int2{ SnapToGrid(start.x + raw.x, frameGrid), SnapToGrid(start.y + raw.y, frameGrid) }
                                                        : int2{ start.x + raw.x, start.y + raw.y };
                                const int2 delta { to.x - start.x, to.y - start.y };
                                for (const auto& [index, before] : drag.frames)
                                    if (index < (int)view.graph.frames.size())
                                        view.graph.frames[size_t(index)].pos = { before.pos.x + delta.x, before.pos.y + delta.y };
                                for (const auto& [index, pos] : drag.nodes)
                                    if (index < (int)view.graph.nodes.size())
                                        view.graph.nodes[size_t(index)].pos = { pos.x + delta.x, pos.y + delta.y };
                                return true;
                            }
                            case EventType::MouseUp:
                            {
                                if (!drag.press.IsPressed(titleID)) return false;
                                if (drag.press.Release(event) == PointerDrag::Ended::Drag)
                                    finish();
                                else
                                {
                                    if (drag.renameOnRelease)
                                        RenameFrame(view, frameIndex(frameID));
                                    view.state.frameDrag = {};
                                }
                                return true;
                            }
                            case EventType::KeyDown:
                                if (!drag.press.Cancel(event, app.guiStateManager)) return false;
                                restore();
                                view.state.frameDrag = {};
                                return true;
                            default: break;
                        }
                        return false;
                    },
                    .styleRef = styles.nodeFrameTitleStyleRef,
                    .state    = state,
                };
                // The chevron before the title: down while expanded, right while collapsed.
                if (view.state.renamingFrame != frameID)
                    title.textID = app.textSystem->RegisterText(titleID, frame.collapsed ? app.theme.treeArrowRight : app.theme.treeArrowDown,
                                                            frame.title, styles.nodeFrameTitleStyleRef, state);
                auto titleRes = app.elementStorage.Add(std::move(title),
                    LayoutOverride{}.FixedSize(Pixels{ box.w }, Pixels{ frameBar }).Absolute(frame.pos.x, frame.pos.y));
                VERIFY(titleRes.status);
                VERIFY(app.windowRegistry.Add(titleRes.ref));

                // With a menu for frames, a "..." button at the title bar's end opens it under the
                // button, the frame selected as a right click does.
                if (view.state.onFrameContextMenu && view.state.renamingFrame != frameID)
                {
                    const int32_t size = std::min(app.styleManager.Px(18), frameBar);
                    const int32_t pad  = (frameBar - size) / 2;
                    if (box.w > 2 * size)
                    {
                        const ID menuButtonID = app.idManager.AllocateDynamicID("frame-menu-button");
                        app.Button(menuButtonID, "...", [&app, view, frameID, menuButtonID, frameMenuID, openMenu] {
                            if (!view.state.selectedFrameIDs.contains(frameID))
                            {
                                view.state.selectedNodeIDs.clear();
                                view.state.selectedFrameIDs = { frameID };
                            }
                            const IntRect at = app.elementStorage.ElementRectOnScreen(app.elementStorage.FindElementRefByID(menuButtonID));
                            openMenu(frameMenuID, int2{ at.x, at.y + at.h }, std::nullopt, std::nullopt, std::nullopt, frameID);
                        }, styles.nodeFrameMenuStyleRef,
                        LayoutOverride{}.FixedSize(Pixels{ size }, Pixels{ size })
                                        .Absolute(frame.pos.x + box.w - pad - size, frame.pos.y + pad));
                        app.SetTooltip("Frame menu");
                    }
                }

                if (view.state.renamingFrame == frameID)
                {
                    bool keep = false;
                    if (renameField("frame-rename", styles.nodeFrameRenameStyleRef, IntRect{ frame.pos.x, frame.pos.y, box.w, frameBar }, keep))
                    {
                        if (keep && view.state.renameText != frame.title)
                        {
                            NodeFrame renamed = frame;
                            renamed.title = view.state.renameText;
                            CommitNodeViewEdit(view, NodeViewEdit{ .frameChanges = { { f, frame, renamed } } });
                        }
                        view.state.renamingFrame.reset();
                    }
                }

                // The edges: the right one below the title bar, the bottom one, and the corner.
                const IntRect gripRects[3] = {
                    { frame.pos.x + frame.size.x - grip, frame.pos.y + frameBar, grip, frame.size.y - frameBar - 2 * grip },
                    { frame.pos.x, frame.pos.y + frame.size.y - grip, frame.size.x - 2 * grip, grip },
                    { frame.pos.x + frame.size.x - 2 * grip, frame.pos.y + frame.size.y - 2 * grip, 2 * grip, 2 * grip },
                };
                const FrameEdges gripEdges[3] = { FrameEdges::Right, FrameEdges::Bottom, FrameEdges::Corner };
                const MouseCursor gripCursors[3] = { MouseCursor::EwResize, MouseCursor::NsResize, MouseCursor::NwseResize };
                for (int g = 0; g < (frame.collapsed ? 0 : 3); ++g)   // collapsed, it keeps its size for when it opens
                {
                    const IntRect r = gripRects[g];
                    if (r.w <= 0 || r.h <= 0) continue;
                    const ID gripID = gripIDs[g];
                    const FrameEdges edges = gripEdges[g];
                    Element gripElement
                    {
                        .id = gripID,
                        .eventHandler = [&app, view, canvasID, gripID, edges, press, restore, finish,
                                         frameGrid, snap, minWidth, minHeight](ElementEvent&& event) -> bool
                        {
                            FrameDrag& drag = view.state.frameDrag;
                            switch (event.type)
                            {
                                case EventType::MouseDown:
                                    if (!event.state.LeftPressed() || PanDragButton(event.state) != MouseButtons::None) return false;
                                    TakeFocus(app.guiStateManager, canvasID);
                                    press(event, edges);
                                    return true;
                                case EventType::MouseMove:
                                {
                                    if (!drag.press.IsPressed(gripID) || drag.frames.empty() || !drag.press.Move(event, 0)) return false;
                                    const int2 d = drag.press.drag.LocalDelta(event, app.elementStorage);
                                    const NodeFrame& start = drag.frames[0].second;
                                    int2 size = start.size;
                                    if ((uint8_t(edges) & uint8_t(FrameEdges::Right))  != 0) size.x += d.x;
                                    if ((uint8_t(edges) & uint8_t(FrameEdges::Bottom)) != 0) size.y += d.y;
                                    if (snap)
                                        size = { SnapToGrid(size.x, frameGrid), SnapToGrid(size.y, frameGrid) };
                                    const int index = drag.frames[0].first;
                                    if (index < (int)view.graph.frames.size())
                                        view.graph.frames[size_t(index)].size = { std::max(size.x, minWidth), std::max(size.y, minHeight) };
                                    return true;
                                }
                                case EventType::MouseUp:
                                    if (!drag.press.IsPressed(gripID)) return false;
                                    if (drag.press.Release(event) != PointerDrag::Ended::No)
                                        finish();
                                    return true;
                                case EventType::KeyDown:
                                    if (!drag.press.Cancel(event, app.guiStateManager)) return false;
                                    restore();
                                    view.state.frameDrag = {};
                                    return true;
                                default: break;
                            }
                            return false;
                        },
                        .styleRef = app.theme.emptyHorzStyleRef,
                        .state    = app.guiStateManager.GetCurrentState(gripID),
                    };
                    auto gripRes = app.elementStorage.Add(std::move(gripElement), LayoutOverride{}.FixedSize(Pixels{ r.w }, Pixels{ r.h }).Absolute(r.x, r.y));
                    VERIFY(gripRes.status);
                    VERIFY(app.windowRegistry.Add(gripRes.ref));
                    // The resize cursor while hovered or dragged.
                    if ((app.guiStateManager.GetCurrentState(gripID) & ElementState::Hover) != ElementState::None || view.state.frameDrag.press.IsPressed(gripID))
                        app.guiStateManager.Cursor().Request(gripCursors[g]);
                }
                if (pushed)
                    (void)app.idManager.PopParent();

                // Its tint, when it has one: faint over the box, stronger over the title bar.
                // Collapsed, its box is an element of its own, over the wires as a node is.
                if (frame.collapsed)
                    continue;
                tachyon::VisualColorStyleIndex fill{}, band{};
                VisualBoxStyleIndex edge = neutralFrameEdge;
                if (frame.color.a > 0.0f)
                {
                    const tachyon::color4f c = frame.color;
                    fill = appColor(tachyon::color4f{ c.r, c.g, c.b, c.a * styles.nodeTints.frameFill });
                    band = appColor(tachyon::color4f{ c.r, c.g, c.b, c.a * styles.nodeTints.frameBand });
                    edge = frameEdge(tachyon::color4f{ c.r, c.g, c.b, c.a * styles.nodeTints.frameBorder });
                }
                drawnFrames.push_back({ titleRes.ref, frame.size, state, fill, band, edge });
            }
        }
        // The hidden nodes' sockets, gathered by frame, grouped by node (each places its own
        // socket, so their order within a node doesn't matter; std::sort needs no buffer).
        std::sort(hiddenPorts.items.begin(), hiddenPorts.items.end(),
                  [](const NodeHiddenPort& a, const NodeHiddenPort& b) { return a.node < b.node; });
        for (const NodeHiddenPort& port : hiddenPorts.items)
            ++hiddenPorts.first[size_t(port.node) + 1];
        for (size_t n = 1; n < hiddenPorts.first.size(); ++n)
            hiddenPorts.first[n] += hiddenPorts.first[n - 1];

        std::optional<uint32_t> handleHoveredWire;   // the wire whose lane handle is under the mouse

        // ---- Interior wire-segment drag handles ----
        // Invisible grab bands over draggable wire segments, from last frame's route pass
        // (view.state.wireHandleCache, node.pos space). Emitted before the nodes so nodes win hits,
        // but above the canvas so a grab never starts a marquee. Uses mouse capture, not
        // DnD, so the requested resize cursor sticks.
        {
            // One ranged ID over the handle cache, scoped to the canvas; handle = sub-ID at its slot.
            [[maybe_unused]] bool pushedHandles = app.idManager.PushParent(canvasID);
            const int kGrab = app.styleManager.Px(5);   // grab-band half thickness (node.pos space)
            const ID handleRange = view.state.wireHandleCache.empty() ? ID::Invalid()
                : app.idManager.AllocateRangedID((uint32_t)view.state.wireHandleCache.size(), "wire-handle");
            for (size_t hi = 0; hi < view.state.wireHandleCache.size(); ++hi)
            {
                const CachedWireHandle& wh = view.state.wireHandleCache[hi];
                const int32_t xLo = std::min(wh.a.x, wh.b.x), xHi = std::max(wh.a.x, wh.b.x);
                const int32_t yLo = std::min(wh.a.y, wh.b.y), yHi = std::max(wh.a.y, wh.b.y);
                int32_t rx, ry, rw, rh;
                if (wh.vertical) { rx = wh.a.x - kGrab; ry = yLo; rw = 2 * kGrab; rh = yHi - yLo; }
                else             { rx = xLo; ry = wh.a.y - kGrab; rw = xHi - xLo; rh = 2 * kGrab; }
                if (rw <= 0 || rh <= 0) continue;

                const ID handleID = app.idManager.GetSubID(handleRange, (uint32_t)hi);
                if ((app.guiStateManager.GetCurrentState(handleID) & ElementState::Hover) != ElementState::None)
                    handleHoveredWire = wh.wireKey;

                const bool dragging = view.state.wireDrag.press.IsHeld() &&
                                      view.state.wireDrag.wireKey == wh.wireKey &&
                                      view.state.wireDrag.role == wh.role;
                const int32_t startValue = wh.vertical ? wh.a.x : wh.a.y;

                Element handle
                {
                    .id = handleID,
                    .eventHandler = [&app, view, canvasID, wireKey = wh.wireKey,
                                     role = wh.role, vertical = wh.vertical, startValue]
                                    (ElementEvent&& event) -> bool
                    {
                        auto& drag = view.state.wireDrag;
                        const bool mine = drag.wireKey == wireKey && drag.role == role;
                        // The wire's lanes as they were before the drag (Escape puts them back).
                        auto restoreLanes = [&]
                        {
                            if (drag.press.before == WireRouteOverrides{}) view.graph.wireOverrides.erase(wireKey);
                            else                                             view.graph.wireOverrides[wireKey] = drag.press.before;
                        };
                        switch (event.type)
                        {
                            case EventType::MouseDown:
                            {
                                if (!event.state.LeftPressed() || PanDragButton(event.state) != MouseButtons::None) return false;
                                const auto lanes = view.graph.wireOverrides.find(wireKey);
                                drag = WireSegmentDrag{ .wireKey = wireKey, .role = role, .vertical = vertical, .startValue = startValue };
                                // The canvas has the focus; Escape comes here with the capture.
                                drag.press.Press(event, app.elementStorage, app.guiStateManager,
                                                 lanes != view.graph.wireOverrides.end() ? lanes->second : WireRouteOverrides{},
                                                 { .atOnce = true, .focusID = canvasID });
                                return true;
                            }
                            case EventType::MouseMove:
                            {
                                if (!mine || !drag.press.Move(event, 0)) return false;
                                // The handle is inside the canvas: its layout space is node.pos space.
                                const int2 d = drag.press.drag.LocalDelta(event, app.elementStorage);
                                const int32_t newVal = drag.startValue + (vertical ? d.x : d.y);
                                WireRouteOverrides& o = view.graph.wireOverrides[wireKey];
                                switch (role)
                                {
                                    case WireHandle::LaneX:  o.laneX  = newVal; break;
                                    case WireHandle::ExitX:  o.exitX  = newVal; break;
                                    case WireHandle::EntryX: o.entryX = newVal; break;
                                    case WireHandle::LaneY:  o.laneY  = newVal; break;
                                    default: break;
                                }
                                return true;
                            }
                            case EventType::MouseUp:
                            {
                                if (mine && drag.press.Release(event) != PointerDrag::Ended::No)
                                {
                                    const auto lanes = view.graph.wireOverrides.find(wireKey);
                                    const WireRouteOverrides after = lanes != view.graph.wireOverrides.end() ? lanes->second : WireRouteOverrides{};
                                    NodeViewEdit edit;
                                    if (!(after == drag.press.before))
                                        edit.lanes.push_back({ wireKey, drag.press.before, after });
                                    drag = {};
                                    CommitNodeViewEdit(view, edit);
                                }
                                return true;
                            }
                            case EventType::KeyDown:
                                if (mine && drag.press.Cancel(event, app.guiStateManager))
                                {
                                    restoreLanes();
                                    drag = {};
                                    return true;
                                }
                                return false;
                            default: break;
                        }
                        return false;
                    },
                    .styleRef = app.theme.emptyHorzStyleRef,
                    .state    = app.guiStateManager.GetCurrentState(handleID)
                };
                auto hres = app.elementStorage.Add(std::move(handle),
                    LayoutOverride{}.FixedSize(Pixels{ rw }, Pixels{ rh }).Absolute(rx, ry));
                VERIFY(hres.status);
                VERIFY(app.windowRegistry.Add(hres.ref));

                // Resize cursor while hovered or dragged (style cursor is Default, so it isn't overridden).
                const ElementState hstate = app.guiStateManager.GetCurrentState(handleID);
                if (dragging || (hstate & ElementState::Hover) != ElementState::None)
                    app.guiStateManager.Cursor().Request(
                        wh.vertical ? MouseCursor::EwResize : MouseCursor::NsResize);
            }
            [[maybe_unused]] bool poppedHandles = app.idManager.PopParent();
        }

        // ---- Virtual layout ----
        // A node far out of view stands in as its box (its last size) and its sockets: no
        // header, rows or renderBody. In view means in the canvas's area grown by half of
        // it each way, in node.pos space. Two tab targets of one ranged ID per stand-in keep
        // its place in the tab order: Tab lands on the first, Shift+Tab on the second, and
        // the node is then laid out and the focus moved onto its first or last control.
        const bool virtualize = view.state.virtualizeLayout && view.state.lastInnerSize.x > 0 && view.state.lastInnerSize.y > 0;
        tachyon::float2 inViewMin{}, inViewMax{};
        if (virtualize)
        {
            const tachyon::float3x2 toCanvas = view.state.transform.Inverse();
            const float w = float(view.state.lastInnerSize.x), h = float(view.state.lastInnerSize.y);
            inViewMin = inViewMax = toCanvas.TransformPoint(tachyon::float2{ -w, -h });
            for (const tachyon::float2 corner : { tachyon::float2{ w, -h }, tachyon::float2{ -w, h }, tachyon::float2{ w, h } })
            {
                const tachyon::float2 c = toCanvas.TransformPoint(corner);
                inViewMin = { std::min(inViewMin.x, c.x), std::min(inViewMin.y, c.y) };
                inViewMax = { std::max(inViewMax.x, c.x), std::max(inViewMax.y, c.y) };
            }
        }
        const ID standInRange = nodeCount > 0 ? app.idManager.AllocateRangedID(uint32_t(nodeCount) * 2, "node-stand-in") : ID::Invalid();
        int  enteredNode = -1;      // the node a stand-in's tab target took the focus into
        bool enteredFromAfter = false;
        if (standInRange != ID::Invalid())
        {
            const ID focused = app.guiStateManager.Interaction().GetFocusedID();
            for (int n = 0; n < nodeCount && enteredNode < 0; ++n)
                if (focused == app.idManager.GetSubID(standInRange, uint32_t(2 * n)))
                    enteredNode = n;
                else if (focused == app.idManager.GetSubID(standInRange, uint32_t(2 * n + 1)))
                    enteredNode = n, enteredFromAfter = true;
        }

        // ---- Render each node (back to front) ----
        for (int orderIdx = 0; orderIdx < nodeCount; ++orderIdx)
        {
            const int n = view.graph.ordering[orderIdx];
            NodeModel& node = view.graph.nodes[n];

            // Inside a collapsed frame: not shown. One with wires crossing the frame's edge
            // stands in as the frame's box, taking no input, its crossing sockets on the box's
            // edges, so those wires end there; the others aren't drawn. Its size stays as it was.
            if (node.hidden)
            {
                if (hiddenPorts[size_t(n)].empty())
                    continue;
                const IntRect box = hiddenBox[size_t(n)];
                auto res = app.elementStorage.Add(Element{ .id = IDManager::ScopedID(canvasID, node.stableID), .styleRef = app.theme.emptyHorzStyleRef, .flags = ElementFlags::NoInput },
                                              LayoutOverride{}.FixedSize(Pixels{ box.w }, Pixels{ box.h }).Absolute(box.x, box.y));
                VERIFY(res.status);
                VERIFY(app.windowRegistry.Add(res.ref));
                nodeRefs[n] = res.ref;
                VERIFY(app.elementStorage.BeginChildren());
                [[maybe_unused]] const bool pushedHidden = app.idManager.PushParent(IDManager::ScopedID(canvasID, node.stableID));
                const int32_t pitch = 2 * std::max(1, styles.nodeGridSize);
                for (const NodeHiddenPort& port : hiddenPorts[size_t(n)])
                    socketRefs[n][port.prop * 2 + (port.output ? 1 : 0)] = emitSocket(n, port.prop, port.output, /*readonly=*/true,
                        LayoutOverride{}.FixedSize(Pixels{ kSocketSize }, Pixels{ kSocketSize })
                                       .Absolute(port.output ? box.w - kSocketSize / 2 : -kSocketSize / 2,
                                                 pitch + port.row * pitch + pitch / 2 - kSocketSize / 2));
                if (pushedHidden)
                    (void)app.idManager.PopParent();
                VERIFY(app.elementStorage.EndChildren());
                continue;
            }

            // Snap the node's top-left onto the grid.
            const int32_t grid = styles.nodeGridSize;
            if (grid > 0 && view.graph.snapToGrid)
                node.pos = { SnapToGrid(node.pos.x, grid), SnapToGrid(node.pos.y, grid) };
            // Width: last frame's content width rounded UP to whole grid cells (minimum on the first frame).
            const int32_t minNodeWidth = (grid > 0) ? grid * 6 : app.styleManager.Px(120);
            int32_t nodeWidth = minNodeWidth;
            if (grid > 0 && node.lastSize.x > 0)
                nodeWidth = std::max(minNodeWidth, ((node.lastSize.x + grid - 1) / grid) * grid);
            // A reroute is a square one row pitch (two grid cells) wide, its dot in the middle.
            const int32_t reroutePitch = grid > 0 ? 2 * grid : app.styleManager.Px(24);

            // Outer .node element: click-drag moves the node, double-click toggles collapse.
            // Its ID is its stable ID's in this canvas: a dynamic ID would change with z-order
            // reshuffles, and another view of the graph has its own element for the node.
            const ID outerID   = node.stableID;
            const ID elementID = IDManager::ScopedID(canvasID, outerID);
            // Laid out whole: in view, holding the focus, tabbed into, or never laid out (its
            // size unknown); a reroute or a collapsed node is no more than its stand-in.
            const bool standIn = virtualize && !node.reroute && !node.collapsed
                && node.lastSize.x > 0 && node.lastSize.y > 0
                && n != enteredNode && outerID != view.state.focusedNodeID
                && (float(node.pos.x + node.lastSize.x) < inViewMin.x || float(node.pos.x) > inViewMax.x
                    || float(node.pos.y + node.lastSize.y) < inViewMin.y || float(node.pos.y) > inViewMax.y);
            ElementState outerState = app.guiStateManager.GetCurrentState(elementID);
            if (view.state.selectedNodeIDs.count(outerID)) outerState |= ElementState::Selected;
            Element outer
            {
                .id = elementID,
                // Fits std::function's small buffer: the element's ID is worked out, not kept.
                .eventHandler = [&app, view, n, grid = styles.nodeGridSize, outerID, canvasID](ElementEvent&& event)->bool
                {
                    switch (event.type)
                    {
                        case EventType::MouseDown:
                        {
                            if (!event.state.LeftPressed() || PanDragButton(event.state) != MouseButtons::None) return false;
                            // A title or label being renamed is left: the focus goes back to the
                            // canvas, so its field keeps what was typed and closes.
                            if (view.state.renamingFrame || view.state.renamingTransition)
                                TakeFocus(app.guiStateManager, canvasID);

                            // A state: a click finishes a transition started from a menu; a
                            // double-click opens the machine it holds (states don't collapse).
                            // Transitions start on the band round it, the canvas's.
                            if (view.graph.kind == NodeViewKind::StateMachine)
                            {
                                if (view.state.transitionPicking)
                                {
                                    AddTransitionIfNew(view, view.state.transitionFrom, outerID, app.idManager);
                                    view.state.transitionPicking = false;
                                    view.state.transitionFrom    = ID::Invalid();
                                    return true;
                                }
                                if ((event.state.modifiers & (KeyModifier::Shift | KeyModifier::Control)) == KeyModifier::None)
                                    view.state.selectedTransitionIDs.clear();
                                if (view.state.nodeDoubleClick.IsDoubleClick(outerID))
                                {
                                    if (view.graph.nodes[n].subMachine && view.state.onOpenState)
                                        view.state.onOpenState(n);
                                    return true;
                                }
                            }
                            else if (view.state.nodeDoubleClick.IsDoubleClick(outerID) && !view.graph.nodes[n].reroute)
                            {
                                NodeViewEdit edit;
                                edit.collapses.push_back({ n, view.graph.nodes[n].collapsed, !view.graph.nodes[n].collapsed });
                                CommitNodeViewEdit(view, edit);
                                return true;
                            }

                            const bool shift = (event.state.modifiers & KeyModifier::Shift)   != KeyModifier::None;
                            const bool ctrl  = (event.state.modifiers & KeyModifier::Control) != KeyModifier::None;
                            const bool alreadySelected = view.state.selectedNodeIDs.count(outerID) > 0;

                            if (shift)
                            {
                                view.state.selectedNodeIDs.insert(outerID);
                            }
                            else if (ctrl)
                            {
                                if (alreadySelected) view.state.selectedNodeIDs.erase(outerID);
                                else                 view.state.selectedNodeIDs.insert(outerID);
                            }
                            else if (!alreadySelected)
                            {
                                view.state.selectedNodeIDs.clear();
                                view.state.selectedFrameIDs.clear();
                                view.state.selectedNodeIDs.insert(outerID);
                            }
                            view.state.lastClickedNodeID = outerID;

                            // Bring to front in `ordering` (last slot draws on top).
                            BringNodeToFront(view.graph.ordering, n);
                            // Snapshot start positions of all moving nodes, always including
                            // the dragged one (ctrl-click may have just deselected it).
                            for (auto& other : view.graph.nodes)
                            {
                                if (view.state.selectedNodeIDs.count(other.stableID) || other.stableID == outerID)
                                    other.startPos = other.pos;
                            }
                            // The moves, the release and Escape come here wherever the pointer goes.
                            view.state.nodeDrag.Press(event, app.elementStorage, app.guiStateManager, {}, { .focus = false });
                            return true;
                        }
                        case EventType::MouseUp:
                        {
                            // The whole drag is one edit, to the grid-snapped positions; a click moves nothing.
                            if (view.state.nodeDrag.Release(event) != PointerDrag::Ended::Drag) return true;
                            NodeViewEdit edit;
                            for (int i = 0; i < (int)view.graph.nodes.size(); ++i)
                            {
                                const NodeModel& other = view.graph.nodes[i];
                                if (i != n && !view.state.selectedNodeIDs.count(other.stableID)) continue;
                                const int2 to = grid > 0 && view.graph.snapToGrid ? int2{ SnapToGrid(other.pos.x, grid), SnapToGrid(other.pos.y, grid) } : other.pos;
                                if (to.x != other.startPos.x || to.y != other.startPos.y)
                                    edit.moves.push_back({ i, other.startPos, to });
                            }
                            CommitNodeViewEdit(view, edit);
                            return true;
                        }
                        // A wire dropped on the node connects to its first input that takes it,
                        // or one dragged from an input to its first output that may feed it.
                        case EventType::DragEnter:
                        case EventType::DragOver:
                        case EventType::Drop:
                        {
                            const bool fromInput = event.state.dragPayloadType == kInputSocketPayload;
                            if (event.state.dragPayloadType != kSocketPayload && !fromInput) return false;
                            const PropertyEndpoint dragged = DecodeEndpoint(event.state.dragPayloadValue);
                            const PropertyEndpoint here    = fromInput ? FirstOutputAccepting(view, dragged, n)
                                                                       : FirstInputAccepting(view, dragged, n);
                            if (!here.valid()) return false;
                            if (event.type == EventType::Drop)
                                FinishConnection(view, fromInput ? here : dragged, fromInput ? dragged : here);
                            else
                                view.state.pendingConnection.target = here;
                            return true;
                        }
                        case EventType::MouseMove:
                        {
                            if (view.state.transitionPicking)
                                view.state.transitionPointer = event.state.screenPos;
                            // Inside a state is off its band.
                            if (view.graph.kind == NodeViewKind::StateMachine)
                                view.state.stateEdgeHover.Track(AnyHeld(view.state.nodeDrag, view.state.marquee, view.state.transitionDrag), [] { return ID::Invalid(); });
                            if (!view.state.nodeDrag.IsPressed(IDManager::ScopedID(canvasID, outerID))) return false;
                            if (!view.state.nodeDrag.Move(event, app.styleManager.Px(kDragStartDistance))) return true;

                            // The node is inside the canvas: its layout space is node.pos space.
                            const int2 idelta = view.state.nodeDrag.drag.LocalDelta(event, app.elementStorage);
                            // Move every node in the selection by the same delta;
                            // always include the dragged node (see MouseDown). Onto the grid here
                            // already, as the next layout would put them: what's drawn from their
                            // places meanwhile (a state machine's arrows) lands where they do.
                            const int32_t snap = view.graph.snapToGrid ? grid : 0;
                            for (auto& other : view.graph.nodes)
                            {
                                if (!view.state.selectedNodeIDs.count(other.stableID) && other.stableID != outerID)
                                    continue;
                                other.pos = { other.startPos.x + idelta.x, other.startPos.y + idelta.y };
                                if (snap > 0)
                                    other.pos = { SnapToGrid(other.pos.x, snap), SnapToGrid(other.pos.y, snap) };
                            }
                            return true;
                        }
                        case EventType::KeyDown:
                        {
                            // Escape during a move puts the nodes back.
                            if (!view.state.nodeDrag.Cancel(event, app.guiStateManager)) return false;
                            for (auto& other : view.graph.nodes)
                                if (view.state.selectedNodeIDs.count(other.stableID) || other.stableID == outerID)
                                    other.pos = other.startPos;
                            return true;
                        }
                        default: break;
                    }
                    return false;
                },
                .styleRef = node.reroute ? styles.nodeRerouteStyleRef : stateMachine ? styles.nodeStateStyleRef : styles.nodeStyleRef,
                .flags    = ElementFlags::PropagatesDescendantState,
                .state    = outerState
            };
            // MinWidth (not Fixed): shrink-wraps content, floored at the grid-snapped width.
            auto outerRes = app.elementStorage.Add(std::move(outer), node.reroute
                ? LayoutOverride{}.FixedSize(Pixels{ reroutePitch }, Pixels{ reroutePitch }).Absolute(node.pos.x, node.pos.y)
                : standIn ? LayoutOverride{}.FixedSize(Pixels{ node.lastSize.x }, Pixels{ node.lastSize.y }).Absolute(node.pos.x, node.pos.y)
                : LayoutOverride{}.MinWidth(Pixels{ nodeWidth }).Absolute(node.pos.x, node.pos.y));
            VERIFY(outerRes.status);
            VERIFY(app.windowRegistry.Add(outerRes.ref));
            nodeRefs[n] = outerRes.ref;

            // Cache the node's laid-out size for marquee hit-testing.
            VERIFY(app.elementStorage.AddPostLayout(outerRes.ref,
                [view, n, stableID = node.stableID](tachyon::PostLayoutContext& ctx)
                {
                    // The app may change view.graph.nodes after this build and before layout.
                    NodeModel* target = size_t(n) < view.graph.nodes.size() && view.graph.nodes[size_t(n)].stableID == stableID
                        ? &view.graph.nodes[size_t(n)] : nullptr;
                    if (!target)
                    {
                        auto it = std::find_if(view.graph.nodes.begin(), view.graph.nodes.end(),
                                               [&](const NodeModel& m) { return m.stableID == stableID; });
                        if (it == view.graph.nodes.end())
                            return;
                        target = &*it;
                    }
                    target->lastSize = ctx.ElementRect().size;
                }));
            VERIFY(app.elementStorage.BeginChildren());

            // Scope this node's dynamic IDs under its stable ID (BeginChildren doesn't push
            // an ID parent), so they don't change when z-order reshuffles the nodes.
            [[maybe_unused]] bool pushed = app.idManager.PushParent(elementID);

            // A stand-in: its sockets where its rows would put them (the first and last pitch
            // of each), and its two tab targets.
            if (standIn)
            {
                const int32_t pitch = 2 * grid;
                int32_t rowTop = pitch;   // below the header slot
                for (int p = 0; p < (stateMachine ? 0 : (int)node.properties.size()); ++p)
                {
                    const NodeProperty& prop = node.properties[size_t(p)];
                    const int32_t span = prop.rowSpan > 0 ? prop.rowSpan : 1;
                    if (prop.input.has_value())
                        socketRefs[n][p * 2 + 0] = emitSocket(n, p, /*isOutput=*/false, /*readonly=*/false,
                            LayoutOverride{}.FixedSize(Pixels{ kSocketSize }, Pixels{ kSocketSize })
                                           .Absolute(-socketInsetL + nodeLeftChrome, rowTop + pitch / 2 - kSocketSize / 2));
                    if (prop.output)
                        socketRefs[n][p * 2 + 1] = emitSocket(n, p, /*isOutput=*/true, /*readonly=*/false,
                            LayoutOverride{}.FixedSize(Pixels{ kSocketSize }, Pixels{ kSocketSize })
                                           .Absolute(nodeWidth - socketInsetR + nodeLeftChrome, rowTop + pitch * span - pitch / 2 - kSocketSize / 2));
                    rowTop += pitch * span;
                }
                app.tabChainManager.RegisterTabTarget(app.idManager.GetSubID(standInRange, uint32_t(2 * n)));
                app.tabChainManager.RegisterTabTarget(app.idManager.GetSubID(standInRange, uint32_t(2 * n + 1)));
                [[maybe_unused]] bool poppedStandIn = app.idManager.PopParent();
                VERIFY(app.elementStorage.EndChildren());
                continue;
            }
            // Tabbed into: note its controls, to move the focus onto the first (or last).
            if (n == enteredNode)
                app.tabChainManager.BeginSpan();

            // A reroute: its first row's sockets on the square's left and right edges, their
            // pins showing while the reroute is hovered or selected (drag a wire in or out
            // there), and the dot between, in the color of the wire through it; the rest of
            // the square moves it.
            if (node.reroute)
            {
                const bool selected = view.state.selectedNodeIDs.count(outerID) > 0;
                const bool hovered  = (outerState & ElementState::Hover) != ElementState::None;
                const int16_t y = static_cast<int16_t>(reroutePitch / 2 - kSocketSize / 2);
                if (!node.properties.empty() && node.properties[0].input.has_value())
                    socketRefs[n][0] = emitSocket(n, 0, /*isOutput=*/false, /*readonly=*/false,
                        LayoutOverride{}.FixedSize(Pixels{ kSocketSize }, Pixels{ kSocketSize }).Absolute(-kSocketSize / 2, y), /*pinShown=*/hovered || selected);
                if (!node.properties.empty() && node.properties[0].output)
                    socketRefs[n][1] = emitSocket(n, 0, /*isOutput=*/true, /*readonly=*/false,
                        LayoutOverride{}.FixedSize(Pixels{ kSocketSize }, Pixels{ kSocketSize }).Absolute(reroutePitch - kSocketSize / 2, y), /*pinShown=*/hovered || selected);
                const NodeProperty* row = node.properties.empty() ? nullptr : &node.properties[0];
                const PropertyEndpoint source = row && row->input ? *row->input : PropertyEndpoint{};
                const tachyon::color4f wireColor = source.valid() && source.nodeIdx < nodeCount
                    && source.propIdx < (int)view.graph.nodes[size_t(source.nodeIdx)].properties.size()
                    ? view.graph.nodes[size_t(source.nodeIdx)].properties[size_t(source.propIdx)].socketColor
                    : row ? row->socketColor : tachyon::color4f{ 0.9f, 0.9f, 0.9f, 1.0f };
                VERIFY(app.elementStorage.AddCustomDraw(outerRes.ref,
                    [wireColor, selected, hovered, ringColor = app.theme.GetColor("--accent"), backColor = app.theme.GetColor("--bg-raised"),
                     dot = float(kSocketSize) - app.styleManager.Px(2.0f), ring = app.styleManager.Px(2.0f)](tachyon::CustomDrawContext& ctx)
                    {
                        const auto inner = ctx.ElementInnerRect();
                        const tachyon::float2 center{ inner.w * 0.5f, inner.h * 0.5f };
                        const float size = dot + (hovered ? ring : 0.0f);
                        ctx.RenderDot(center, size + 2.0f * ring, selected ? ringColor : backColor);
                        ctx.RenderDot(center, size, wireColor);
                    }));
                [[maybe_unused]] bool poppedReroute = app.idManager.PopParent();
                VERIFY(app.elementStorage.EndChildren());
                continue;
            }

            // ---- Header: [category square] title ... category ----
            // Static title bar: NoInput throughout so clicks reach the node. It's the node's color
            // over the body: a node's tinted, the line under it stronger; a state's, all of it,
            // filled, and its edge stronger again unless the state's border shows a hover or a
            // selection.
            const tachyon::color4f ownColor = node.categoryColor.a > 0.0f ? node.categoryColor : accentColor;
            ID headerID = app.idManager.AllocateDynamicID("node-header");
            Element header
            {
                .id       = headerID,
                .styleRef = stateMachine ? styles.nodeHeaderStateStyleRef : styles.nodeHeaderStyleRef,
                .flags    = ElementFlags::NoInput,
                .state    = outerState
            };
            header.colorStyleIndex = appColor(OverNodeBody(ownColor, stateMachine ? styles.nodeTints.state : styles.nodeTints.header));
            if (stateMachine)
            {
                const tachyon::color4f edge = OverNodeBody(ownColor, styles.nodeTints.stateBorder);
                const VisualBoxStyleIndex outline = app.styleManager.RegisterOutline(stateEdgeWidths, stateEdgeRadius,
                    appColor(tachyon::color4f{ edge.r, edge.g, edge.b, 1.0f }));
                if ((outerState & (ElementState::Hover | ElementState::Active | ElementState::Focused | ElementState::Selected)) == ElementState::None)
                    VERIFY(app.elementStorage.AddCustomDraw(outerRes.ref, [outline](tachyon::CustomDrawContext& ctx) {
                        ctx.RenderBox(ctx.ElementRect(), outline);
                    }));
                // A nested machine's second box, behind it, in its colors.
                if (node.subMachine)
                    stateMarks.nested.push_back({ node.stableID, header.colorStyleIndex, outline });
            }
            // Top chrome + header == one row pitch (2*grid), so rows start on a grid line.
            const int32_t rowPitch = 2 * grid;
            LayoutOverride headerLayout = LayoutOverride{}.Auto();
            // A state is its header alone: one row pitch, its border included.
            if (stateMachine && rowPitch > 2 * nodeBorderV)
                headerLayout = LayoutOverride{}.Height(Pixels{ rowPitch - 2 * nodeBorderV });
            else if (rowPitch > nodeTopChromeV)
                headerLayout = LayoutOverride{}.Height(Pixels{ rowPitch - nodeTopChromeV });
            auto headerRes = app.elementStorage.Add(std::move(header), std::move(headerLayout));
            VERIFY(headerRes.status);
            VERIFY(app.windowRegistry.Add(headerRes.ref));
            if (!stateMachine)
            {
                // The line under the header, over the border the style draws there.
                const VisualColorStyleIndex line = appColor(OverNodeBody(ownColor, styles.nodeTints.headerLine));
                VERIFY(app.elementStorage.AddCustomDraw(headerRes.ref, [line, width = std::max(1, app.styleManager.Px(1))](tachyon::CustomDrawContext& ctx) {
                    const IntRect r = ctx.ElementRect();
                    ctx.RenderQuad(IntRect{ r.x, r.y + r.h - width, r.w, width }, line);
                }));
            }
            VERIFY(app.elementStorage.BeginChildren());
            {
                auto addHeaderPart = [&](const char* name, StyleRef style, std::string_view text,
                                         tachyon::VisualColorStyleIndex color)
                {
                    const ID partID = app.idManager.AllocateDynamicID(name);
                    Element part{ .id = partID, .styleRef = style, .flags = ElementFlags::NoInput, .state = outerState };
                    if (!text.empty())
                        part.textID = app.textSystem->RegisterText(partID, text, style, part.state);
                    part.colorStyleIndex = color;
                    auto res = app.elementStorage.Add(std::move(part), LayoutOverride{}.Auto());
                    VERIFY(res.status);
                    VERIFY(app.windowRegistry.Add(res.ref));
                };
                // Alpha 0 keeps the CSS default (the accent).
                const tachyon::VisualColorStyleIndex categoryColor = node.categoryColor.a > 0.0f
                    ? appColor(node.categoryColor) : tachyon::VisualColorStyleIndex{};
                addHeaderPart("node-category", styles.nodeCategoryStyleRef, {}, categoryColor);
                addHeaderPart("node-title", styles.nodeTitleStyleRef, node.title, {});
                if (!node.category.empty())
                    addHeaderPart("node-caption", styles.nodeCaptionStyleRef, node.category, {});
                // A state holding a machine of its own: its mark at the end, two stacked boxes.
                if (stateMachine && node.subMachine)
                {
                    const ID markID = app.idManager.AllocateDynamicID("node-nested-mark");
                    auto mark = app.elementStorage.Add(Element{ .id = markID, .styleRef = styles.nodeStateNestedMarkStyleRef,
                                                            .flags = ElementFlags::NoInput, .state = outerState }, LayoutOverride{}.Auto());
                    VERIFY(mark.status);
                    VERIFY(app.windowRegistry.Add(mark.ref));
                    VERIFY(app.elementStorage.AddCustomDraw(mark.ref,
                        [box = styles.nodeStateNestedStyleRef.visualBoxStyleIndex, o = app.styleManager.Px(3)](tachyon::CustomDrawContext& ctx) {
                            const IntRect r = ctx.ElementInnerRect();
                            const int32_t s = std::max(1, std::min(r.w, r.h) - o);
                            ctx.RenderBox(IntRect{ r.x + o, r.y, s, s }, box);
                            ctx.RenderBox(IntRect{ r.x, r.y + o, s, s }, box);
                        }));
                }
            }
            VERIFY(app.elementStorage.EndChildren());

            if (!node.collapsed)
            {
                // One LabelGroup ID per node, begun inside every row, so all labels in
                // the node share one width.
                const ID nodeLabelGroupID = app.idManager.AllocateDynamicID("node-labelgroup");

                const int propCount = stateMachine ? 0 : (int)node.properties.size();   // a state has no fields
                for (int p = 0; p < propCount; ++p)
                {
                    NodeProperty& prop = node.properties[p];

                    ID rowID = app.idManager.AllocateDynamicID("node-row");
                    // Whole row pitches so rows and socket centres stay on grid lines; rowSpan > 1
                    // fits tall bodies. The last row gives back the bottom chrome.
                    const int32_t span = (prop.rowSpan > 0 ? prop.rowSpan : 1);
                    const int32_t rowH = rowPitch * span
                                       - (p == propCount - 1 ? nodeBottomChromeV : 0);
                    app.BeginHorizontal(rowID, styles.nodeRowStyleRef, LayoutOverride{}.Height(Pixels{ rowH }));

                    // Input socket at the FIRST pitch centre, output at the LAST
                    // (same as the row centre for single-pitch rows).
                    const int32_t socketYOffset = (span - 1) * rowPitch / 2;
                    // Left inset on every single-pitch row so labels/fields align with or
                    // without an input dot (mirrors row-pad-r). Multi-pitch rows fill.
                    if (span == 1)
                    {
                        Element spacer{};
                        spacer.id       = app.idManager.AllocateDynamicID("sock-spacer-l");
                        spacer.styleRef = app.theme.emptyHorzStyleRef;
                        spacer.flags    = ElementFlags::NoInput;
                        auto sp = app.elementStorage.Add(std::move(spacer),
                            LayoutOverride{}.FixedSize(Pixels{ kSocketSize / 6 }, Pixels{ kSocketSize }).NoGrow().NoShrink());
                        VERIFY(sp.status);
                        VERIFY(app.windowRegistry.Add(sp.ref));
                    }
                    // Input dot: OUT OF FLOW - absolutely placed straddling the node's
                    // left border at this property's FIRST pitch, mirroring the output
                    // dot on the right. Y is taken from the FULL pitch so it lands on a
                    // grid line even on the chrome-shortened last row.
                    if (prop.input.has_value())
                    {
                        const int16_t inY = static_cast<int16_t>((rowPitch * span) / 2 - socketYOffset - kSocketSize / 2);
                        socketRefs[n][p * 2 + 0] = emitSocket(n, p, /*isOutput=*/false, /*readonly=*/false,
                            LayoutOverride{}.FixedSize(Pixels{ kSocketSize }, Pixels{ kSocketSize }).Absolute(-socketInsetL, inY));
                    }

                    // Body fills the row. The LabelGroup must begin at the depth renderBody
                    // emits into. Multi-pitch content (images) is centred.
                    if (span > 1) app.BeginHorizontal(styles.nodeBodyCenterStyleRef, LayoutOverride{}.FlexGrow(1));
                    else          app.BeginHorizontal(LayoutOverride{}.FlexGrow(1));
                    app.BeginLabelGroup(nodeLabelGroupID, /*defaultWidth=*/60,
                                    /*minWidth=*/30, /*maxWidth=*/120,
                                    /*resizable=*/false);
                    // A text-only body (NodeText) aligns to its sockets: an output alone puts it
                    // at the end, by its dot; otherwise it reads from the start.
                    context.rowTextAlign = (prop.output && !prop.input.has_value()) ? TextAlign::End : TextAlign::Start;
                    // Value-fields fill the body (minus the label) with room to spare, numbers
                    // in the node's own style.
                    app.SetFieldRowFill(styles.nodeGridSize * 4);
                    const ControlStyles* outerControls = app.theme.controls;
                    app.theme.controls = &styles.nodeControls;
                    if (prop.renderBody) prop.renderBody();
                    app.theme.controls       = outerControls;
                    context.rowTextAlign     = TextAlign::Start;
                    app.SetFieldRowFill(0);
                    app.EndLabelGroup();
                    app.EndHorizontal();

                    // Same right inset on every single-pitch row so stacked fields line up.
                    if (span == 1)
                    {
                        Element rpad{};
                        rpad.id       = app.idManager.AllocateDynamicID("row-pad-r");
                        rpad.styleRef = app.theme.emptyHorzStyleRef;
                        rpad.flags    = ElementFlags::NoInput;
                        auto rp = app.elementStorage.Add(std::move(rpad),
                            LayoutOverride{}.FixedSize(Pixels{ kSocketSize / 6 }, Pixels{ kSocketSize }).NoGrow().NoShrink());
                        VERIFY(rp.status);
                        VERIFY(app.windowRegistry.Add(rp.ref));
                    }
                    // Output dot: OUT OF FLOW - absolutely placed straddling the node's
                    // right border at this property's pitch (like the collapsed sockets).
                    if (prop.output)
                    {
                        const int16_t outY = static_cast<int16_t>((rowPitch * span) / 2 + socketYOffset - kSocketSize / 2);
                        socketRefs[n][p * 2 + 1] = emitSocket(n, p, /*isOutput=*/true, /*readonly=*/false,
                            LayoutOverride{}.FixedSize(Pixels{ kSocketSize }, Pixels{ kSocketSize })
                                           .Absolute(nodeWidth - socketInsetR, outY));
                    }

                    app.EndHorizontal();
                }
            }
            else
            {
                // Collapsed: all inputs overlap on the left edge, outputs on the right,
                // overlaying the header (absolute, ignored by flex). Readonly, but still
                // laid out so wires end at the right spot.
                const int propCount = stateMachine ? 0 : (int)node.properties.size();
                // Straddle the left/right border like expanded rows, centred on the
                // header slot (top chrome + header = one row pitch).
                const int leftX  = -socketInsetL;
                const int rightX = nodeWidth - socketInsetR;
                const int y      = rowPitch / 2 - kSocketSize / 2;
                for (int p = 0; p < propCount; ++p)
                {
                    NodeProperty& prop = node.properties[p];
                    if (prop.input.has_value())
                    {
                        socketRefs[n][p * 2 + 0] = emitSocket(n, p, /*isOutput=*/false, /*readonly=*/true,
                            LayoutOverride{}.FixedSize(Pixels{ kSocketSize }, Pixels{ kSocketSize }).Absolute(leftX, y));
                    }
                    if (prop.output)
                    {
                        socketRefs[n][p * 2 + 1] = emitSocket(n, p, /*isOutput=*/true, /*readonly=*/true,
                            LayoutOverride{}.FixedSize(Pixels{ kSocketSize }, Pixels{ kSocketSize }).Absolute(rightX, y));
                    }
                }
            }

            if (n == enteredNode)
            {
                app.tabChainManager.EndSpan();
                const ID onto = enteredFromAfter ? app.tabChainManager.SpanLast() : app.tabChainManager.SpanFirst();
                app.guiStateManager.Interaction().SetFocusID(onto != ID::Invalid() ? onto : elementID);
            }

            [[maybe_unused]] bool popped = app.idManager.PopParent();
            VERIFY(app.elementStorage.EndChildren()); // close outer .node
        }

        // Keyboard focus moving onto a field of a node that is out of view pans the view to
        // it, this frame; a click doesn't, as what's clicked is already in view.
        {
            const auto& interaction = app.guiStateManager.Interaction();
            const ID focusedID = interaction.GetFocusedID();
            // The node holding the focus is laid out whole next frame, a stand-in never.
            const std::vector<ID> around = focusedID != ID::Invalid() ? GUIApplication::CollectPropagatedAncestors(app.elementStorage, focusedID) : std::vector<ID>{};
            view.state.focusedNodeID = ID::Invalid();
            for (int n = 0; n < nodeCount; ++n)
                if (std::find(around.begin(), around.end(), IDManager::ScopedID(canvasID, view.graph.nodes[n].stableID)) != around.end())
                    view.state.focusedNodeID = view.graph.nodes[n].stableID;
            if (focusedID != view.state.revealedFocusID && interaction.IsFocusVisible())
            {
                view.state.revealedFocusID = focusedID;
                for (int n = 0; n < nodeCount; ++n)
                    if (std::find(around.begin(), around.end(), IDManager::ScopedID(canvasID, view.graph.nodes[n].stableID)) != around.end())
                    {
                        ScrollNodeIntoView(view, n, styles.nodeGridSize);
                        app.elementStorage.SetContentTransform(canvasRes.ref,
                            tachyon::float3x2::Translate(tachyon::float2{ (float)(view.state.lastInnerSize.x / 2),
                                                                          (float)(view.state.lastInnerSize.y / 2) })
                            * view.state.transform);
                        break;
                    }
            }
        }

        VERIFY(app.elementStorage.AddPostLayout(canvasRes.ref,
            [&app, view, canvasID, centeredFor = view.state.lastInnerSize](tachyon::PostLayoutContext& ctx)
            {
                view.state.lastInnerSize  = ctx.ElementInnerRect().size;
                view.state.lastCanvasRect = ctx.ElementInnerRect();
                view.state.lastGridOrigin = ctx.ElementRect().position - ctx.ElementInnerRect().position;
                // The nodes were centered for last frame's size. A cached panel around the
                // view only rebuilds when its own size changes, so ask for the redraw.
                if (view.state.lastInnerSize.x != centeredFor.x || view.state.lastInnerSize.y != centeredFor.y)
                    app.RebuildCachedScopesAbove(canvasID);
            }));

        // A state machine: the state the pointer is on or round (its band shows faintly), and
        // the state whose band is lit, under the pointer or being drawn from (the hand: a
        // transition is pulled out of it, where inside a state the move cursor shows).
        ID pointedState = ID::Invalid(), bandLit = ID::Invalid();
        if (stateMachine)
        {
            const ID hoveredID = app.guiStateManager.Interaction().GetHoveredID();
            const bool onCanvas = hoveredID == canvasID;
            bandLit = view.state.transitionDrag.IsHeld() || view.state.transitionPicking ? view.state.transitionFrom : view.state.stateEdgeHover.Shown(onCanvas);
            pointedState = bandLit;
            if (pointedState == ID::Invalid() && NodeIndex(view, hoveredID) >= 0)
                pointedState = hoveredID;
            if (bandLit != ID::Invalid())
                app.guiStateManager.Cursor().Request(MouseCursor::Pointer);
        }
        const int litState = NodeIndex(view, bandLit);
        const ElementRef litRef = litState >= 0 && litState < (int)nodeRefs.size() ? nodeRefs[size_t(litState)] : ElementRef::Invalid();

        // Axis lines + wires draw in the canvas's OWN (pre-children) pass, so they sit
        // behind the nodes and keep drawing when a node is culled off-screen. An
        // AddCustomDrawAfter anchors to the last element of the canvas subtree - a child
        // of the frontmost node - and is skipped with that node when it leaves view.
        // Endpoints are CANVAS_LAY, so they pan/zoom with the sockets and clip to the viewport.
        VERIFY(app.elementStorage.AddCustomDraw(canvasRes.ref,
            // The socket and node refs are the view's, as built this frame.
            [&styles, &app, view, &socketRefs, &nodeRefs, drawnFrames = std::move(drawnFrames),
             transitionLabels = std::move(transitionLabels), stateMarks = std::move(stateMarks), transitionGap, transitionLoop, pointedState, bandLit, stateBand,
             canvasHovered = app.guiStateManager.Interaction().GetHoveredID() == canvasID,
             handleHoveredWire, mouseScreen = app.windowManager->GetScreenMousePos()](tachyon::CustomDrawContext& ctx)
            {
                // Nodes are positioned relative to the canvas BORDER box, but this draw's
                // origin is the CONTENT box; offset the grid by the difference.
                const tachyon::int2 gridOrigin = ctx.ElementRect().position - ctx.ElementInnerRect().position;

                // styles.nodeGridSize is the single pitch for node snap, wire snap and this
                // grid. No subdivisions; density halves per zoom-out octave.
                // Clamp to the content box: take the (window-local, pan/zoom-correct) ClipRect,
                // deflate by the canvas chrome, and map into the current space.
                const tachyon::IntRect bbox = ctx.ElementRect();
                const tachyon::IntRect ibox = ctx.ElementInnerRect();
                const tachyon::IntRect clipWL = ctx.ClipRect();
                const tachyon::IntRect contentWL{
                    clipWL.x + (ibox.Min(0) - bbox.Min(0)),
                    clipWL.y + (ibox.Min(1) - bbox.Min(1)),
                    clipWL.w - (ibox.Min(0) - bbox.Min(0)) - (bbox.Max(0) - ibox.Max(0)),
                    clipWL.h - (ibox.Min(1) - bbox.Min(1)) - (bbox.Max(1) - ibox.Max(1)) };
                const tachyon::float3x2 wlToCur = ctx.CurrentTransform().Inverse();
                auto toCur = [&](tachyon::int2 wl) {
                    const tachyon::float2 p = wlToCur.TransformPoint({ (float)wl.x, (float)wl.y });
                    return tachyon::int2{ (int)p.x, (int)p.y };
                };
                const tachyon::int2 cc0 = toCur(contentWL.position);
                const tachyon::int2 cc1 = toCur({ contentWL.x + contentWL.w, contentWL.y + contentWL.h });
                const tachyon::IntRect content{
                    std::min(cc0.x, cc1.x), std::min(cc0.y, cc1.y),
                    std::max(cc0.x, cc1.x) - std::min(cc0.x, cc1.x),
                    std::max(cc0.y, cc1.y) - std::min(cc0.y, cc1.y) };

                RenderCanvasGrid(ctx, styles.nodeGridSize, app.theme.GetColor("--canvas-dot"),
                                 app.styleManager.Px(2.0f), gridOrigin, content);

                // The frames, back to front, under the wires: the box, then the title bar over
                // its top, where the title element lies.
                for (const DrawnFrame& frame : drawnFrames)
                {
                    const tachyon::IntRect title = ctx.GetElementRect(frame.title);
                    const tachyon::IntRect box{ title.x, title.y, frame.size.x, frame.size.y };
                    ctx.RenderBox(box, styles.nodeFrameStyleRef.visualBoxStyleIndex, frame.state, frame.fill);
                    ctx.RenderBox(title, styles.nodeFrameBandStyleRef.visualBoxStyleIndex, frame.state, frame.band);
                    // At rest, edged in its color; hovered or selected, its style's border shows that.
                    if ((frame.state & (ElementState::Hover | ElementState::Active | ElementState::Selected)) == ElementState::None)
                        ctx.RenderBox(box, frame.edge);
                }

                // A state machine: transitions between the states in place of wires.
                if (view.graph.kind == NodeViewKind::StateMachine)
                {
                    DrawStateMachine(ctx, styles, app.styleManager, view, gridOrigin, transitionLabels, stateMarks, transitionGap, transitionLoop,
                                     canvasHovered, ctx.ScreenToCurrent(view.state.transitionPointer), pointedState, bandLit,
                                     int32_t(std::lround(stateBand * NodeViewZoom(view))));
                    view.state.wireHandleCache.clear();
                    return;
                }

                // Socket rects are laid out even for culled nodes. Local space = CANVAS_LAY.
                auto socketCenter = [&](const ElementRef& ref) -> tachyon::int2
                {
                    // Socket centre in CANVAS_LAY. Rows are two grid cells tall, so
                    // this sits on a grid line - wires run the lattice to the dot.
                    return ctx.GetElementRect(ref).Center();
                };

                // Node body rect, in the same CANVAS_LAY space as socketCenter,
                // so the router can keep wires clear of the source/target bodies.
                // A reroute is a point to the router: its dot's centre.
                auto nodeRect = [&](int idx) -> tachyon::IntRect
                {
                    const tachyon::IntRect rect = ctx.GetElementRect(nodeRefs[idx]);
                    return view.graph.nodes[size_t(idx)].reroute ? tachyon::IntRect{ rect.Center().x, rect.Center().y, 1, 1 } : rect;
                };
                // Where a wire meets node `idx`'s socket `ref`: on a reroute, the dot's centre.
                auto socketPoint = [&](int idx, const ElementRef& ref) -> tachyon::int2
                {
                    return view.graph.nodes[size_t(idx)].reroute ? ctx.GetElementRect(nodeRefs[idx]).Center() : socketCenter(ref);
                };

                // Curved wires: their control points at least two rows out from the sockets.
                const bool curved = view.graph.wireShape == NodeWireShape::Curved;
                const int32_t curveReach = styles.nodeGridSize > 0 ? 4 * styles.nodeGridSize : app.styleManager.Px(48);
                auto drawWire = [&](const std::vector<tachyon::int2>& points, bool isCurve, const tachyon::LineStyle& style)
                {
                    if (isCurve && points.size() == 4)
                        ctx.RenderLine(points[0], points[1], points[2], points[3], style);
                    else
                        ctx.RenderPolyline(points, /*closed=*/false, style, 0.5f * float(styles.nodeGridSize));
                };

                // Draggable interior segments collected this frame (node.pos
                // space) for next frame's grab elements. Replaces the cache at
                // the end of this pass.
                std::vector<CachedWireHandle> handleCache;

                // Wires between the same two nodes get their lanes spread apart, counting a
                // dragged wire over an input as connected.
                // The dragged wire as the connection it would make: its output and its input.
                const PendingConnection& pending = view.state.pendingConnection;
                const PropertyEndpoint pendingOut = pending.fromInput ? pending.target : pending.source;
                const PropertyEndpoint pendingIn  = pending.fromInput ? pending.source : pending.target;
                const bool pendingConnects = pending.IsActive() && pending.target.valid();
                const auto laneOffsets = pendingConnects
                    ? ComputeWireLaneOffsets(view, pendingOut, pendingIn)
                    : ComputeWireLaneOffsets(view);

                // Routed first, then hit-tested, then drawn, so the hovered wire draws highlighted.
                std::vector<DrawnWire> drawn;
                std::vector<tachyon::VisualColorStyleIndex> drawnColors;

                // The nodes laid out this frame; the app may change view.graph.nodes before this
                // draw runs (later in its frame), so only these are drawn and looked up.
                const int nodeCount = (int)std::min({ view.graph.nodes.size(), socketRefs.size(), nodeRefs.size() });
                for (int n = 0; n < nodeCount; ++n)
                {
                    const auto& node = view.graph.nodes[n];
                    const int propCount = (int)node.properties.size();
                    for (int p = 0; p < propCount; ++p)
                    {
                        const auto& prop = node.properties[p];
                        if (!prop.input.has_value() || !prop.input->valid()) continue;

                        const PropertyEndpoint src = *prop.input;
                        if (src.nodeIdx < 0 || src.nodeIdx >= nodeCount) continue;
                        const auto& srcRefs = socketRefs[src.nodeIdx];
                        const int srcOutIdx = src.propIdx * 2 + 1;
                        if (srcOutIdx < 0 || srcOutIdx >= (int)srcRefs.size()) continue;

                        const auto& tgtRefs = socketRefs[n];
                        const int tgtInIdx = p * 2 + 0;
                        if (tgtInIdx < 0 || tgtInIdx >= (int)tgtRefs.size()) continue;

                        if (!srcRefs[srcOutIdx].IsValid() || !tgtRefs[tgtInIdx].IsValid()) continue;
                        // The app may change view.graph.nodes between the build and this draw.
                        if (size_t(src.propIdx) >= view.graph.nodes[size_t(src.nodeIdx)].properties.size()) continue;

                        // Per-wire lane overrides are stored in node.pos
                        // (border-box) space; shift into this draw's CONTENT-box
                        // space by gridOrigin before routing.
                        const uint32_t wireKey = WireKey(n, p);
                        WireRouteOverrides ov;
                        if (auto it = view.graph.wireOverrides.find(wireKey); it != view.graph.wireOverrides.end())
                        {
                            ov = it->second;
                            if (ov.laneX)  *ov.laneX  += gridOrigin.x;
                            if (ov.exitX)  *ov.exitX  += gridOrigin.x;
                            if (ov.entryX) *ov.entryX += gridOrigin.x;
                            if (ov.laneY)  *ov.laneY  += gridOrigin.y;
                        }
                        const bool replaced = pendingConnects && pendingIn == PropertyEndpoint{ n, p };
                        if (auto it = laneOffsets.find(wireKey); it != laneOffsets.end() && !replaced)
                            ov.lane = it->second;

                        const auto route = curved
                            ? BuildCurvedWireRoute(socketPoint(src.nodeIdx, srcRefs[srcOutIdx]), socketPoint(n, tgtRefs[tgtInIdx]), curveReach)
                            : BuildWireRoute(socketPoint(src.nodeIdx, srcRefs[srcOutIdx]),
                                             socketPoint(n, tgtRefs[tgtInIdx]),
                                             nodeRect(src.nodeIdx), nodeRect(n),
                                             styles.nodeGridSize, gridOrigin, ov);
                        // Wire takes its source socket's colour (style cached above).
                        const tachyon::color4f srcColor =
                            view.graph.nodes[src.nodeIdx].properties[src.propIdx].socketColor;
                        tachyon::VisualColorStyleIndex wireColorIdx = styles.lineYellowStyle;
                        if (auto cit = view.state.wireColorStyles.find(PackColor(srcColor)); cit != view.state.wireColorStyles.end())
                            wireColorIdx = cit->second;
                        drawn.push_back(DrawnWire{ .wireKey = wireKey, .points = route.points, .curved = route.curved });
                        drawnColors.push_back(wireColorIdx);

                        // Cache draggable segments in node.pos space (subtract
                        // gridOrigin) so next frame's grab elements align with
                        // node-relative Absolute placement.
                        for (const auto& seg : route.handles)
                            handleCache.push_back(CachedWireHandle{
                                .wireKey  = wireKey,
                                .role     = seg.role,
                                .vertical = seg.vertical,
                                .a        = seg.a - gridOrigin,
                                .b        = seg.b - gridOrigin });
                    }
                }

                // The wire under the mouse: over a lane handle that handle's, over the bare
                // canvas the nearest within a few pixels; none while something is dragged.
                const bool held = view.state.pendingConnection.IsActive() || AnyHeld(view.state.wireDrag.press, view.state.marquee);
                if (held)
                    view.state.hoveredWire.Clear();
                view.state.hoveredWire.Track(held, [&]() -> std::optional<uint32_t> {
                    if (handleHoveredWire)
                        return handleHoveredWire;
                    if (canvasHovered)
                        return WireAt(drawn, ctx.ScreenToCurrent(mouseScreen), float(app.styleManager.Px(5)) / NodeViewZoom(view));
                    return std::nullopt;
                });
                for (size_t w = 0; w < drawn.size(); ++w)
                {
                    const bool hovered = view.state.hoveredWire.part == drawn[w].wireKey;
                    const tachyon::LineStyle wireStyle{ .colorStyleIndex = drawnColors[w],
                                                           .lineWidth = app.styleManager.Px(hovered ? 4.f : 2.f) };
                    drawWire(drawn[w].points, drawn[w].curved, wireStyle);
                }

                // The wire being dragged: dashed, routed like the connection it would make. It
                // runs from the socket it was dragged from (an output, or an input) to the
                // cursor, or to the socket it's over.
                if (pending.IsActive())
                {
                    const PropertyEndpoint src = pending.source;
                    const PropertyEndpoint tgt = pending.target;
                    const int srcSide = pending.fromInput ? 0 : 1;   // socketRefs: propIdx * 2 + isOutput
                    if (src.nodeIdx >= 0 && src.nodeIdx < nodeCount)
                    {
                        const auto& srcRefs = socketRefs[src.nodeIdx];
                        const int srcSockIdx = src.propIdx * 2 + srcSide;
                        if (srcSockIdx >= 0 && srcSockIdx < (int)srcRefs.size() && srcRefs[srcSockIdx].IsValid())
                        {
                            const int32_t grid = styles.nodeGridSize;
                            // currentScreen is a screen-space input; ScreenToCurrent brings it
                            // into CANVAS_LAY, snapped to the grid like a socket (a curve
                            // follows the cursor).
                            tachyon::int2 cursorLay = ctx.ScreenToCurrent(pending.currentScreen);
                            if (grid > 0 && !curved)
                                cursorLay = { GridLineNearest(cursorLay.x, gridOrigin.x, grid),
                                              GridLineNearest(cursorLay.y, gridOrigin.y, grid) };

                            std::optional<tachyon::int2> tgtPt;
                            tachyon::IntRect tgtRect {};
                            if (tgt.valid() && tgt.nodeIdx < nodeCount)
                            {
                                const auto& tgtRefs = socketRefs[tgt.nodeIdx];
                                const int tgtSockIdx = tgt.propIdx * 2 + (1 - srcSide);
                                if (tgtSockIdx >= 0 && tgtSockIdx < (int)tgtRefs.size() && tgtRefs[tgtSockIdx].IsValid())
                                {
                                    tgtPt   = socketPoint(tgt.nodeIdx, tgtRefs[tgtSockIdx]);
                                    tgtRect = nodeRect(tgt.nodeIdx);
                                }
                            }
                            WireLane lane;
                            if (tgtPt)
                                if (auto it = laneOffsets.find(WireKey(pendingIn.nodeIdx, pendingIn.propIdx)); it != laneOffsets.end())
                                    lane = it->second;
                            const tachyon::int2 here = socketPoint(src.nodeIdx, srcRefs[srcSockIdx]);
                            const tachyon::int2 there = tgtPt.value_or(cursorLay);
                            const auto route = curved
                                ? BuildCurvedWireRoute(pending.fromInput ? there : here, pending.fromInput ? here : there, curveReach)
                                : pending.fromInput
                                ? BuildPendingWireRouteToInput(socketPoint(src.nodeIdx, srcRefs[srcSockIdx]), nodeRect(src.nodeIdx),
                                                               cursorLay, tgtPt, tgtRect, grid, gridOrigin, lane)
                                : BuildPendingWireRoute(socketPoint(src.nodeIdx, srcRefs[srcSockIdx]), nodeRect(src.nodeIdx),
                                                        cursorLay, tgtPt, tgtRect, grid, gridOrigin, lane);

                            // The output's colour, as a wire has; the input's until there is one.
                            const PropertyEndpoint colorFrom = pendingOut.valid() && pendingOut.nodeIdx < nodeCount ? pendingOut : src;
                            const tachyon::color4f srcColor =
                                view.graph.nodes[colorFrom.nodeIdx].properties[colorFrom.propIdx].socketColor;
                            tachyon::VisualColorStyleIndex wireColorIdx = styles.lineYellowStyle;
                            if (auto cit = view.state.wireColorStyles.find(PackColor(srcColor)); cit != view.state.wireColorStyles.end())
                                wireColorIdx = cit->second;
                            const tachyon::LineStyle wireStyle{ .colorStyleIndex = wireColorIdx, .lineWidth = app.styleManager.Px(2.f),
                                                                   .dashSize = app.styleManager.Px(4.f) };
                            drawWire(route.points, route.curved, wireStyle);
                        }
                    }
                }

                view.state.wireHandleCache = std::move(handleCache);
            }));

        // On the band round a state, over the states: a dot on the band's ring, nearest the
        // pointer, where a drag would draw a transition from, and a dashed stub on to the
        // pointer, which shows even where the cursor covers the dot. The ring is the band's middle, as DrawStateMachine draws it.
        if (stateMachine && litRef.IsValid() && !view.state.transitionDrag.IsHeld() && !view.state.transitionPicking)
            VERIFY(app.elementStorage.AddCustomDrawAfter(canvasRes.ref,
                [&styles, &app, litRef, half = int32_t(std::lround(stateBand * NodeViewZoom(view))) / 2,
                 mouseScreen = app.windowManager->GetScreenMousePos()](tachyon::CustomDrawContext& ctx)
                {
                    const IntRect box = ctx.GetElementRect(litRef);
                    const IntRect ring{ box.x - half, box.y - half, box.w + 2 * half, box.h + 2 * half };
                    const int2 mouse = ctx.ScreenToCurrent(mouseScreen);
                    // The nearest point of the ring: the pointer held to it, or, inside it, moved
                    // out to its nearest side.
                    int2 dot{ std::clamp(mouse.x, ring.x, ring.x + ring.w), std::clamp(mouse.y, ring.y, ring.y + ring.h) };
                    if (dot == mouse)
                    {
                        const int32_t left = mouse.x - ring.x, right = ring.x + ring.w - mouse.x;
                        const int32_t top = mouse.y - ring.y, bottom = ring.y + ring.h - mouse.y;
                        const int32_t least = std::min({ left, right, top, bottom });
                        if      (least == left)  dot.x = ring.x;
                        else if (least == right) dot.x = ring.x + ring.w;
                        else if (least == top)   dot.y = ring.y;
                        else                     dot.y = ring.y + ring.h;
                    }
                    ctx.RenderLine(dot, mouse, LineStyle{ .colorStyleIndex = styles.nodeTransitionSelectedColor,
                                                          .lineWidth = app.styleManager.Px(2.0f), .dashSize = app.styleManager.Px(3.0f) });
                    ctx.RenderDisc(dot, app.styleManager.Px(4.0f), styles.nodeTransitionSelectedColor);
                }));

        // Marquee rectangle - drawn after the nodes so it sits on top of them.
        VERIFY(app.elementStorage.AddCustomDrawAfter(canvasRes.ref,
            [&styles, &app, view](tachyon::CustomDrawContext& ctx)
            {
                if (view.state.marquee.Phase() != GesturePhase::Dragging) return;

                // Marquee corners are screen-space inputs; ScreenToCurrent brings them into
                // the current (CANVAS_LAY) space so the rectangle tracks the cursor 1:1 at any zoom.
                auto toLay = [&](int2 screen) { return ctx.ScreenToCurrent(screen); };
                const int2 startLay   = toLay(view.state.marquee.drag.pressScreen);
                const int2 currentLay = toLay(view.state.marqueeCurrentScreen);
                const int x0 = std::min(startLay.x, currentLay.x);
                const int y0 = std::min(startLay.y, currentLay.y);
                const int x1 = std::max(startLay.x, currentLay.x);
                const int y1 = std::max(startLay.y, currentLay.y);
                const IntRect marqueeRectLay{ x0, y0, x1 - x0, y1 - y0 };

                ctx.RenderQuad(marqueeRectLay, styles.marqueeFillColorStyle, 0.0f);
                const tachyon::LineStyle border{ .colorStyleIndex = styles.lineWhiteStyle, .lineWidth = app.styleManager.Px(1.f) };
                ctx.RenderLine({ x0, y0 }, { x1, y0 }, border);
                ctx.RenderLine({ x1, y0 }, { x1, y1 }, border);
                ctx.RenderLine({ x1, y1 }, { x0, y1 }, border);
                ctx.RenderLine({ x0, y1 }, { x0, y0 }, border);
            }));

        VERIFY(app.elementStorage.EndChildren());

        EmitNodeViewOverlays(app, context, view, canvasID);

        // The selection, however it changed since the view last looked (a click, the marquee,
        // a key, a removed node, the app): once, with the frame's other changes made.
        if (view.state.selectedNodeIDs != view.state.reportedSelection || view.state.selectedFrameIDs != view.state.reportedFrameSelection)
        {
            view.state.reportedSelection      = view.state.selectedNodeIDs;
            view.state.reportedFrameSelection = view.state.selectedFrameIDs;
            ++view.state.selectionGeneration;
            if (view.state.onSelectionChanged)
                view.state.onSelectionChanged();
        }
    }

    static void EmitNodeViewOverlays(GUIApplication& app, Context& context, NodeViewRef view, ID canvasID)
    {
        const Styles& styles = GetStyles(app, context);
        // Siblings after the canvas, anchored to its corners: out of the canvas's
        // pan/zoom, and out of the parent's flow.
        const int32_t inset = app.styleManager.Px(8);
        auto corner = [&](AnchorPlacement placement, int32_t dx, int32_t dy) {
            return LayoutOverride{}.Anchored(canvasID, placement, dx, dy);
        };

        if (!view.state.breadcrumb.empty())
            app.Breadcrumb(app.idManager.AllocateDynamicID("node-view-breadcrumb"), view.state.breadcrumb, view.state.onBreadcrumb,
                       styles.nodeViewOverlayStyleRef,
                       corner(AnchorPlacement::InsideLeft | AnchorPlacement::InsideTop, inset, inset));

        if (view.state.showZoomControls)
        {
            const ID barID = app.idManager.AllocateDynamicID("node-view-zoom");
            if (app.BeginHorizontal(barID, styles.nodeViewOverlayStyleRef,
                                corner(AnchorPlacement::InsideLeft | AnchorPlacement::InsideBottom, inset, -inset)))
            {
                [[maybe_unused]] const bool pushed = app.idManager.PushParent(barID);
                constexpr float kZoomStep = 1.25f;
                const StyleRef button = styles.nodeViewOverlayButtonStyleRef;
                app.Button(app.idManager.AllocateDynamicID(), "\u2212", [view] { ZoomNodeView(view, 1.0f / kZoomStep); }, button);
                // The zoom; clicking it goes back to 100%.
                const std::string percent = std::to_string(int(std::lround(NodeViewZoom(view) * 100.0f))) + "%";
                app.Button(app.idManager.AllocateDynamicID(), percent, [view] { ZoomNodeView(view, 1.0f / NodeViewZoom(view)); }, button);
                app.Button(app.idManager.AllocateDynamicID(), "+", [view] { ZoomNodeView(view, kZoomStep); }, button);
                app.RegisterElement(Element{ .id = app.idManager.AllocateDynamicID("divider"), .styleRef = styles.nodeViewOverlayDividerStyleRef,
                                         .flags = ElementFlags::NoInput }, LayoutOverride{});
                app.Button(app.idManager.AllocateDynamicID(), "Fit", [view] { FrameSelectedNodes(view); }, button);
                if (pushed)
                    (void)app.idManager.PopParent();
                app.EndHorizontal();
            }
        }

        if (view.state.showMinimap)
        {
            // Clicking or dragging in the minimap centres the view there; Escape puts it back.
            const ID minimapID = app.idManager.AllocateDynamicID("node-view-minimap");
            Element minimap
            {
                .id = minimapID,
                .eventHandler = [&app, view](ElementEvent&& event) -> bool
                {
                    if (event.type == EventType::KeyDown)
                    {
                        return view.state.minimapDrag.Cancel(event, app.guiStateManager, view.state.transform);
                    }
                    if (view.state.minimapDrag.Release(event) != PointerDrag::Ended::No)
                        return true;
                    if (view.state.minimapScale <= 0.0f)
                        return false;
                    // A press starts it (Escape comes here with the capture); a move goes on with it.
                    if (!view.state.minimapDrag.Press(event, app.elementStorage, app.guiStateManager, view.state.transform, { .atOnce = true, .focus = false })
                        && !view.state.minimapDrag.Move(event, 0))
                        return false;
                    const int2 local = event.LocalCursor(app.elementStorage) - event.rect->innerRect.position;
                    SetNodeViewCenter(view, float2{ view.state.minimapOrigin.x + float(local.x) / view.state.minimapScale,
                                                    view.state.minimapOrigin.y + float(local.y) / view.state.minimapScale },
                                      NodeViewZoom(view));
                    return true;
                },
                .styleRef = styles.nodeViewMinimapStyleRef,
            };
            auto res = app.elementStorage.Add(std::move(minimap),
                corner(AnchorPlacement::InsideRight | AnchorPlacement::InsideBottom, -inset, -inset)
                    .Size(140, 88));
            VERIFY(res.status);
            VERIFY(app.windowRegistry.Add(res.ref));
            VERIFY(app.elementStorage.AddCustomDraw(res.ref,
                [&app, view, nodeColor = app.styleManager.RegisterColorStyle(ColorStyle::Create(app.theme.GetColor("--line-strong"))),
                 frameColor = app.styleManager.RegisterColorStyle(ColorStyle::Create(app.theme.GetColor("--frame-band"))),
                 pad = float(app.styleManager.Px(6))](CustomDrawContext& ctx)
                {
                    // Bounds of the nodes and the visible area, in canvas coordinates.
                    const float2 halfView{ float(view.state.lastInnerSize.x) * 0.5f, float(view.state.lastInnerSize.y) * 0.5f };
                    const float3x2 toCanvas = view.state.transform.Inverse();
                    const float2 v0 = toCanvas.TransformPoint({ -halfView.x, -halfView.y });
                    const float2 v1 = toCanvas.TransformPoint({  halfView.x,  halfView.y });
                    float2 bmin{ std::min(v0.x, v1.x), std::min(v0.y, v1.y) };
                    float2 bmax{ std::max(v0.x, v1.x), std::max(v0.y, v1.y) };
                    for (const auto& node : view.graph.nodes)
                    {
                        bmin = { std::min(bmin.x, float(node.pos.x)), std::min(bmin.y, float(node.pos.y)) };
                        bmax = { std::max(bmax.x, float(node.pos.x + node.lastSize.x)), std::max(bmax.y, float(node.pos.y + node.lastSize.y)) };
                    }
                    for (const auto& frame : view.graph.frames)
                    {
                        bmin = { std::min(bmin.x, float(frame.pos.x)), std::min(bmin.y, float(frame.pos.y)) };
                        bmax = { std::max(bmax.x, float(frame.pos.x + frame.size.x)), std::max(bmax.y, float(frame.pos.y + frame.size.y)) };
                    }

                    const IntRect inner = ctx.ElementInnerRect();
                    const float bw = std::max(1.0f, bmax.x - bmin.x), bh = std::max(1.0f, bmax.y - bmin.y);
                    const float scale = std::min((float(inner.w) - 2.0f * pad) / bw, (float(inner.h) - 2.0f * pad) / bh);
                    if (scale <= 0.0f)
                        return;
                    // Centred in the minimap; the mapping is kept for clicks.
                    view.state.minimapScale  = scale;
                    view.state.minimapOrigin = { bmin.x - (float(inner.w) / scale - bw) * 0.5f,
                                           bmin.y - (float(inner.h) / scale - bh) * 0.5f };
                    auto toMap = [&](float x, float y) {
                        return int2{ int(std::lround((x - view.state.minimapOrigin.x) * scale)),
                                     int(std::lround((y - view.state.minimapOrigin.y) * scale)) };
                    };

                    // The frames under the nodes, faint, as drawn: a collapsed one as its box.
                    for (const IntRect& box : view.state.frameBoxes)
                    {
                        if (box.w <= 0) continue;
                        const int2 a = toMap(float(box.x), float(box.y));
                        const int2 b = toMap(float(box.x + box.w), float(box.y + box.h));
                        ctx.RenderQuad(IntRect{ a.x, a.y, std::max(1, b.x - a.x), std::max(1, b.y - a.y) }, frameColor, 2.0f);
                    }
                    for (const auto& node : view.graph.nodes)
                    {
                        if (node.hidden) continue;
                        const int2 a = toMap(float(node.pos.x), float(node.pos.y));
                        const int2 b = toMap(float(node.pos.x + node.lastSize.x), float(node.pos.y + node.lastSize.y));
                        const bool selected = view.state.selectedNodeIDs.count(node.stableID) != 0;
                        ctx.RenderQuad(IntRect{ a.x, a.y, std::max(1, b.x - a.x), std::max(1, b.y - a.y) },
                                       selected ? app.theme.treeDropIndicatorStyle : nodeColor, 2.0f);
                    }

                    // The visible area.
                    const int2 a = toMap(std::min(v0.x, v1.x), std::min(v0.y, v1.y));
                    const int2 b = toMap(std::max(v0.x, v1.x), std::max(v0.y, v1.y));
                    const int2 frame[] = { a, { b.x, a.y }, b, { a.x, b.y } };
                    ctx.RenderPolyline(frame, /*closed=*/true,
                                       LineStyle{ .colorStyleIndex = app.theme.treeDropIndicatorStyle, .lineWidth = app.styleManager.Px(1.0f) });
                }));
        }
    }

}
