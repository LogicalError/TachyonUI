#include "application.h"
#include <gui_nodes/gui_nodes.h>
#include <gui_docking/gui_docking.h>

#include <gui_nodes/gui_node_view_helpers.h>   // AddNodeEdit, RemoveNodesEdit, GridLineNearest

#include <algorithm>
#include <span>
#include <string>
#include <vector>

//
// Demo panel for the node view (RenderNodeView, controls_node_view.cpp). The
// graph data is built in application.cpp.
//

namespace tachyon
{

    // A nodes::NodeView panel's own view of the showcase's graph: its pan and zoom, selection and menus.
    struct NodeGraphPanel
    {
        nodes::NodeViewState view;
    };

    ID Application::CreateNodeGraphPanel(std::unordered_map<ID, docking::Panel>& panels, std::string title)
    {
        auto panel = std::make_shared<NodeGraphPanel>();
        SetUpNodeGraphView(panel->view);
        std::erase_if(m_nodeGraphPanels, [](const auto& p) { return p.expired(); });   // closed ones
        m_nodeGraphPanels.push_back(panel);
        const ID id = docking::CreatePanel(*this, dockingContext, panels, std::move(title), showcase.panelNodeViewIcon, [this, panel] { RenderNodeViewPanel(*panel); });
        // Its pan and zoom, kept with the layout.
        panels[id].saveState    = [panel] { return SaveViewState(panel->view); };
        panels[id].restoreState = [panel](std::string_view state) { (void)RestoreViewState(panel->view, state); };
        // Built again when the graph changes in another view of it.
        panels[id].cacheSignature = [this]() -> std::optional<uint64_t> { return showcase.nodeGraph.revision; };
        return id;
    }

    nodes::NodeViewState* Application::FocusedGraphView()
    {
        for (const std::weak_ptr<NodeGraphPanel>& weak : m_nodeGraphPanels)
            if (const std::shared_ptr<NodeGraphPanel> panel = weak.lock();
                panel && guiStateManager.Interaction().IsFocusWithin(panel->view.canvasID))
                return &panel->view;
        return nullptr;
    }

    void Application::RenderNodeViewPanel(NodeGraphPanel& panel)
    {
        // The "Inputs" frame round Source and Texture, once their sizes are known. Not an edit:
        // it's where the graph starts, not something to undo.
        const nodes::NodeViewRef view{ showcase.nodeGraph, panel.view };
        nodes::NodeGraph& graph = showcase.nodeGraph;
        if (!showcase.nodeFramesSeeded && graph.nodes.size() >= 4 && graph.nodes[0].lastSize.x > 0 && graph.nodes[3].lastSize.x > 0)
        {
            const int inputs[] = { 0, 3 };
            nodes::NodeFrame frame = nodes::FrameAroundNodes(view, inputs);
            frame.stableID = idManager.CreateStaticID();
            frame.title    = "Inputs";
            frame.color    = { 0.20f, 0.75f, 0.72f, 1.0f };
            nodes::ApplyNodeViewEdit(view, nodes::AddFrameEdit(view, std::move(frame)));
            showcase.nodeFramesSeeded = true;
        }
        nodes::RenderNodeView(*this, nodesContext, view);
    }

    void Application::AddGraphNode(nodes::NodeViewState& view, GraphNodeKind kind, float2 at)
    {
        // The graph's socket colors double as its types (canConnect lets only the same color
        // connect): teal for colors and images, amber for numbers, purple for switches.
        const color4f kTeal  { 0.20f, 0.75f, 0.72f, 1.0f };
        const color4f kAmber { 0.95f, 0.62f, 0.20f, 1.0f };
        const color4f kPurple{ 0.62f, 0.45f, 0.92f, 1.0f };

        nodes::NodeModel node;
        node.stableID = idManager.CreateStaticID();
        node.pos      = { int32_t(at.x), int32_t(at.y) };
        const ID id   = node.stableID;
        showcase.graphNodeValues[id] = {};
        // Its values, looked up each time: the map may have grown since.
        auto values = [this, id]() -> ShowcaseState::GraphNodeValues& { return showcase.graphNodeValues[id]; };
        auto row = [](std::string name, std::string type, color4f color, bool input, bool output, std::function<void()> body) {
            return nodes::NodeProperty{ .input = input ? std::optional<nodes::PropertyEndpoint>(nodes::PropertyEndpoint{}) : std::nullopt, .output = output,
                                 .renderBody = std::move(body), .socketColor = color, .name = std::move(name), .type = std::move(type) };
        };
        switch (kind)
        {
            case GraphNodeKind::Value:
                node.title = "Value";
                node.category = "Input";
                node.properties.push_back(row("Value", "float", kAmber, false, true, [this, values] {
                    Label("Value");
                    Field(values().value);
                }));
                break;
            case GraphNodeKind::Math:
            {
                node.title = "Math";
                node.category = "Operator";
                static constexpr std::string_view kOps[] = { "Add", "Multiply", "Min", "Max" };
                node.properties.push_back(row("Operation", "", kAmber, false, false, [this, values] {
                    Dropdown(idManager.AllocateDynamicID("math-op"), values().op, kOps);
                }));
                node.properties.push_back(row("A", "float", kAmber, true, false, [this] { nodes::NodeText(*this, nodesContext, "A"); }));
                node.properties.push_back(row("B", "float", kAmber, true, false, [this] { nodes::NodeText(*this, nodesContext, "B"); }));
                node.properties.push_back(row("Result", "float", kAmber, false, true, [this] { nodes::NodeText(*this, nodesContext, "Result"); }));
                break;
            }
            case GraphNodeKind::Noise:
                node.title = "Noise";
                node.category = "Texture";
                node.properties.push_back(row("Scale", "float", kAmber, true, false, [this, values] {
                    Label("Scale");
                    Field(values().scale);
                }));
                node.properties.push_back(row("Seed", "int", kAmber, false, false, [this, values] {
                    Label("Seed");
                    Field(values().seed);
                }));
                node.properties.push_back(row("Color", "color", kTeal, false, true, [this] { nodes::NodeText(*this, nodesContext, "Color"); }));
                break;
            case GraphNodeKind::Switch:
                node.title = "Switch";
                node.category = "Operator";
                node.properties.push_back(row("Condition", "bool", kPurple, true, false, [this] { nodes::NodeText(*this, nodesContext, "Condition"); }));
                node.properties.push_back(row("True", "color", kTeal, true, false, [this] { nodes::NodeText(*this, nodesContext, "True"); }));
                node.properties.push_back(row("False", "color", kTeal, true, false, [this] { nodes::NodeText(*this, nodesContext, "False"); }));
                node.properties.push_back(row("Result", "color", kTeal, false, true, [this] { nodes::NodeText(*this, nodesContext, "Result"); }));
                break;
        }
        // The category's color, from the palette as the seeded nodes' are; an operator's is
        // left unset, which shows the accent.
        if (node.category == "Input")   node.categoryColor = theme.GetColor("--node-input");
        if (node.category == "Texture") node.categoryColor = theme.GetColor("--node-generator");
        const nodes::NodeViewRef shown{ showcase.nodeGraph, view };
        nodes::CommitNodeViewEdit(shown, nodes::AddNodeEdit(shown, std::move(node)));
    }

    void Application::GroupSelection(nodes::NodeViewState& view)
    {
        if (view.selectedNodeIDs.empty() && view.selectedFrameIDs.empty())
            return;
        const ID group = idManager.CreateStaticID();
        const nodes::NodeViewRef shown{ showcase.nodeGraph, view };
        const nodes::NodeViewEdit edit = nodes::GroupSelectionEdit(shown, nodes::NodeFrame{ .stableID = group, .title = "Group" });
        if (edit.frames.empty())
            return;
        nodes::CommitNodeViewEdit(shown, edit);
        // The new frame selected, so Ctrl+G again puts it in another.
        view.selectedNodeIDs.clear();
        view.selectedFrameIDs = { group };
    }

    nodes::NodeModel Application::RerouteNode(float2 at, color4f color)
    {
        // Its dot on the grid point nearest `at`: the square's top-left one grid cell up and left.
        const int grid = std::max(1, nodes::GetStyles(*this, nodesContext).nodeGridSize);
        nodes::NodeModel reroute;
        reroute.stableID = idManager.CreateStaticID();
        reroute.title    = "Reroute";
        reroute.reroute  = true;
        reroute.pos      = { nodes::GridLineNearest(int32_t(at.x) - grid, 0, grid), nodes::GridLineNearest(int32_t(at.y) - grid, 0, grid) };
        reroute.properties.push_back(nodes::NodeProperty{ .input = nodes::PropertyEndpoint{}, .output = true, .socketColor = color });
        return reroute;
    }

    void Application::DeleteSelectedNodes(nodes::NodeViewState& state)
    {
        const nodes::NodeViewRef view{ showcase.nodeGraph, state };
        std::vector<int> selected;
        for (int n = 0; n < int(view.graph.nodes.size()); ++n)
            if (view.state.selectedNodeIDs.contains(view.graph.nodes[size_t(n)].stableID))
                selected.push_back(n);
        std::vector<int> frames;
        for (int f = 0; f < int(view.graph.frames.size()); ++f)
            if (view.state.selectedFrameIDs.contains(view.graph.frames[size_t(f)].stableID))
                frames.push_back(f);
        // One edit, so one undo puts both back.
        nodes::NodeViewEdit edit = nodes::RemoveNodesEdit(view, selected);
        edit.frames = nodes::RemoveFramesEdit(view, frames).frames;
        nodes::CommitNodeViewEdit(view, edit);
    }

}
