#pragma once

// Nodes: the node view, a graph editor of nodes and wires, and of state machines. A library of
// its own on gui_controls, in namespace tachyon::nodes: each control is a free function that
// takes the application and a nodes::Context, which the app owns.
//
//     nodes::Context nodesContext;   // a member of the app class
//     nodes::NodeView graph;
//
//     nodes::RenderNodeView(*this, nodesContext, graph);

#include <gui_controls/gui_application.h>
#include <gui_nodes/gui_node_view_types.h>
#include <gui_nodes/gui_node_view_helpers.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace tachyon::nodes
{
    /// @addtogroup controls
    /// @{

    /// The node view's styles, colors and sizes, looked up in the theme after each load.
    struct Styles
    {
        StyleRef nodeFrameMenuStyleRef {};   ///< a node frame's "..." button, at its title bar's end
        StyleRef nodeViewOverlayDividerStyleRef {};   ///< the line before Fit in a node view's zoom bar
        StyleRef nodeStateTimeStyleRef {};   ///< the pill under a state machine's active state: its time in it
        StyleRef nodeStateNestedMarkStyleRef {};   ///< the mark at the end of a state holding a machine (its size)
        StyleRef nodeViewStyleRef {};   ///< NodeView: the canvas
        StyleRef nodeStyleRef {};   ///< single node container (vertical column with border + bg)
        StyleRef nodeRerouteStyleRef {};   ///< a reroute node's square (the dot is drawn on it)
        StyleRef nodeFrameStyleRef {};   ///< a frame's box (drawn behind the wires)
        StyleRef nodeFrameBandStyleRef {};   ///< its title bar's band, over the top of the box
        StyleRef nodeFrameTitleStyleRef {};   ///< the title on it
        StyleRef nodeFrameRenameStyleRef {};   ///< the field over the title bar while renaming
        StyleRef nodeTransitionLabelStyleRef {};   ///< a state machine transition's label: its text and its chip
        StyleRef nodeTransitionRenameStyleRef {};   ///< the field over a transition's label while relabelling
        StyleRef nodeStateActiveStyleRef {};   ///< the ring round the state a machine is in
        StyleRef nodeStateEdgeStyleRef {};   ///< the ring round a state whose edge is hovered (a transition starts there)
        StyleRef nodeStateNestedStyleRef {};   ///< the mark on a state that holds a machine of its own
        StyleRef nodeFramePortsStyleRef {};   ///< a collapsed frame's row, a wire in and one out
        StyleRef nodeFramePortStyleRef {};   ///< the name of the input on it
        StyleRef nodeFramePortOutStyleRef {};   ///< the name of the output on it
        StyleRef nodeHeaderStyleRef {};   ///< node title bar (distinct background, sits at top of node)
        StyleRef nodeHeaderStateStyleRef {};   ///< a state machine's state: the title bar alone, no line under it
        StyleRef nodeStateStyleRef {};   ///< a state machine's state: a node box with nothing under its title bar
        StyleRef nodeCategoryStyleRef {};   ///< the category square in a node header
        StyleRef nodeTitleStyleRef {};   ///< a node header's title
        StyleRef nodeCaptionStyleRef {};   ///< a node header's category name, right-aligned
        StyleRef nodeViewOverlayStyleRef {};   ///< panel floating over the node view (breadcrumb, zoom bar)
        StyleRef nodeViewOverlayButtonStyleRef {};   ///< flat button in such a panel
        StyleRef nodeViewMinimapStyleRef {};   ///< the node view's minimap
        StyleRef nodeRowStyleRef {};   ///< node property row (socket | body | socket)
        StyleRef nodeBodyCenterStyleRef {};   ///< centered body for full-body content (image previews)
        StyleRef nodeSocketStyleRef {};
        VisualColorStyleIndex lineYellowStyle {};   ///< --warn
        VisualColorStyleIndex lineWhiteStyle {};   ///< --text-1
        /// A state machine's transitions: an arrow, a hovered one, a selected one; and the mark
        /// of its initial state.
        VisualColorStyleIndex nodeTransitionColor {};
        VisualColorStyleIndex nodeTransitionHoverColor {};
        VisualColorStyleIndex nodeTransitionSelectedColor {};
        VisualColorStyleIndex nodeInitialStateColor {};
        VisualColorStyleIndex marqueeFillColorStyle {};   ///< selection-marquee fill (fixed translucent blue)
        StyleRef nodeTextLeftStyleRef {};     ///< a text-only property's body, at the start (.node-text)
        StyleRef nodeTextCenterStyleRef {};   ///< centered (.node-text-center)
        StyleRef nodeTextRightStyleRef {};    ///< at the end (.node-text-end)
        /// The controls in a node's rows: the regular ones, numbers in .node-number-field.
        ControlStyles nodeControls {};
        /// How strongly a node view's colors show, each over what's under it (0 to 1): a node's
        /// header and the line under it over --node-bg, a state's fill and border over
        /// --node-bg, and a frame's box, title bar and border over the canvas.
        /// --node-header-tint, --node-header-line-tint, --state-tint, --state-border-tint,
        /// --frame-fill-tint, --frame-band-tint, --frame-border-tint.
        struct NodeTints
        {
            float header = 0.24f, headerLine = 0.38f;
            float state = 0.26f, stateBorder = 0.50f;
            float frameFill = 0.07f, frameBand = 0.20f, frameBorder = 0.45f;
        };
        NodeTints                      nodeTints {};
        /// The .node-socket box's size in pixels; the dot drawn and the insets on the border
        /// come from it.
        int     socketSize   = 12;
        /// The grid's pitch in pixels: half a property row, so rows' edges and centers (the
        /// sockets) are on grid lines. Nodes, wires and frames snap to it.
        int32_t nodeGridSize = 0;

        /// Looks them all up in `app`'s theme, after it loads.
        void Load(GUIApplication& app);
    };

    /// What the node views keep, the app's to own and pass to each of them.
    struct Context
    {
        Styles   styles;
        uint32_t stylesGeneration = 0;   ///< the app's StylesGeneration the styles were looked up at
        /// How NodeText aligns: set around each property's renderBody, by its sockets.
        TextAlign rowTextAlign = TextAlign::Start;
    };

    /// The node views' styles in `app`'s theme, looked up again after each theme load.
    const Styles& GetStyles(GUIApplication& app, Context& context);

    // ---- Node view: self-contained graph editor ----
    // All state lives in the graph and its view state, so several views can coexist,
    // of one graph too (a NodeViewState each).
    /// Builds `view` (canvas, nodes, wires and overlays) in the current container: a NodeView,
    /// or `{ graph, state }` for one of several views of a graph.
    void RenderNodeView(GUIApplication& app, Context& context, NodeViewRef view);

    /// Text property body aligned by the row's sockets: left => left, right => right,
    /// both => centre. Call inside NodeProperty::renderBody.
    void NodeText(GUIApplication& app, Context& context, std::string_view text);

    /// A node view's state as text, for a panel to keep with its layout, and back (Panel::saveState and
    /// Panel::restoreState).
    /// A node view's pan and zoom (NodeViewState::transform).
    std::string SaveViewState(const NodeViewState& view);
    bool        RestoreViewState(NodeViewState& view, std::string_view state);

    /// @}
}
