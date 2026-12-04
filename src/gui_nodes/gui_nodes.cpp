#include <gui_nodes/gui_nodes.h>

#include <gui_core/gui_json.h>
#include <gui_core/text/gui_text_system.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace tachyon::nodes
{
    void Styles::Load(GUIApplication& app)
    {
        GUITheme&     theme        = app.theme;
        StyleManager& styleManager = app.styleManager;
        ITextSystem*  textSystem   = app.textSystem;
        nodeFrameMenuStyleRef = theme.GetStyle("node-frame-menu");
        nodeViewOverlayDividerStyleRef = theme.GetStyle("node-view-overlay-divider");
        nodeStateTimeStyleRef = theme.GetStyle("node-state-time");
        nodeStateNestedMarkStyleRef = theme.GetStyle("node-state-nested-mark");
        nodeViewStyleRef = theme.GetStyle("node-view");
        nodeStyleRef = theme.GetStyle("node");
        nodeRerouteStyleRef = theme.GetStyle("node-reroute");
        nodeFrameStyleRef = theme.GetStyle("node-frame");
        nodeFrameBandStyleRef = theme.GetStyle("node-frame-band");
        nodeFrameTitleStyleRef = theme.GetStyle("node-frame-title");
        nodeFrameRenameStyleRef = theme.GetStyle("node-frame-rename");
        nodeTransitionLabelStyleRef = theme.GetStyle("node-transition-label");
        nodeTransitionRenameStyleRef = theme.GetStyle("node-transition-rename");
        nodeStateActiveStyleRef = theme.GetStyle("node-state-active");
        nodeStateEdgeStyleRef = theme.GetStyle("node-state-edge");
        nodeStateNestedStyleRef = theme.GetStyle("node-state-nested");
        nodeFramePortsStyleRef = theme.GetStyle("node-frame-ports");
        nodeFramePortStyleRef = theme.GetStyle("node-frame-port");
        nodeFramePortOutStyleRef = theme.GetStyle("node-frame-port-out");
        nodeHeaderStyleRef = theme.GetStyle("node-header");
        nodeHeaderStateStyleRef = theme.GetStyle("node-header-state");
        nodeStateStyleRef = theme.GetStyle("node-state");
        nodeCategoryStyleRef = theme.GetStyle("node-category");
        nodeTitleStyleRef = theme.GetStyle("node-title");
        nodeCaptionStyleRef = theme.GetStyle("node-caption");
        nodeViewOverlayStyleRef = theme.GetStyle("node-view-overlay");
        nodeViewOverlayButtonStyleRef = theme.GetStyle("node-view-overlay-button");
        nodeViewMinimapStyleRef = theme.GetStyle("node-view-minimap");
        nodeRowStyleRef = theme.GetStyle("node-row");
        nodeBodyCenterStyleRef = theme.GetStyle("node-body-center");
        nodeSocketStyleRef = theme.GetStyle("node-socket");
        lineYellowStyle = theme.VariableColor(styleManager, "--warn", color4f{ 1.0f, 0.8f, 0.2f, 1.0f });
        lineWhiteStyle = theme.VariableColor(styleManager, "--text-1", color4f{ 1.0f, 1.0f, 1.0f, 1.0f });
        nodeTransitionColor = theme.VariableColor(styleManager, "--text-3", color4f{ 0.56f, 0.59f, 0.65f, 1.0f });
        nodeTransitionHoverColor = theme.VariableColor(styleManager, "--text-1", color4f{ 0.91f, 0.92f, 0.94f, 1.0f });
        nodeTransitionSelectedColor = theme.VariableColor(styleManager, "--accent", color4f{ 0.42f, 0.61f, 1.0f, 1.0f });
        nodeInitialStateColor = theme.VariableColor(styleManager, "--text-1", color4f{ 0.91f, 0.92f, 0.94f, 1.0f });
        nodeTextLeftStyleRef   = theme.GetStyle("node-text");
        nodeTextCenterStyleRef = theme.GetStyle("node-text-center");
        nodeTextRightStyleRef  = theme.GetStyle("node-text-end");
        nodeControls        = theme.regularControls;
        nodeControls.number = theme.GetStyle("node-number-field");
        marqueeFillColorStyle = styleManager.RegisterColorStyle(ColorStyle::Create(color4f{ 0.3f, 0.6f, 1.0f, 0.15f }));
        if (const LayoutStyle* p = styleManager.GetLayoutStyle(nodeSocketStyleRef.layoutStyleIndex); p && p->layoutData.width > 0)
            socketSize = p->layoutData.width;

        nodeTints = {};
        auto tint = [&](const char* name, float& out) {
            if (const CustomProperty* prop = theme.GetVariable(name); prop && prop->hasNumber && prop->dimCount == 1)
                out = std::clamp(prop->number, 0.0f, 1.0f);
        };
        tint("--node-header-tint", nodeTints.header);
        tint("--node-header-line-tint", nodeTints.headerLine);
        tint("--state-tint", nodeTints.state);
        tint("--state-border-tint", nodeTints.stateBorder);
        tint("--frame-fill-tint", nodeTints.frameFill);
        tint("--frame-band-tint", nodeTints.frameBand);
        tint("--frame-border-tint", nodeTints.frameBorder);

        // The grid: half a property row, so rows' edges and centers (the sockets) are on grid
        // lines. The row lays the field out at its margin box, so the margin is included.
        if (textSystem)
        {
            const StyleRef textbox = theme.regularControls.textbox;
            const TextID probeID = textSystem->RegisterText(ID::Invalid(), "Mg", textbox, ElementState::None);
            const LayoutStyle* tb = styleManager.GetLayoutStyle(textbox.layoutStyleIndex);
            int32_t box = textSystem->GetTextMeasurement(probeID).minHeight;
            if (tb)
                box += tb->padding.Vertical() + tb->borderWidths.Vertical();
            float fieldHeight = float(std::max<int32_t>(1, box));
            if (tb)
                fieldHeight += float(tb->margin.Vertical());
            nodeGridSize = int32_t(std::ceil(fieldHeight / 2.0f));   // one row is two grid cells
        }
    }

    const Styles& GetStyles(GUIApplication& app, Context& context)
    {
        if (context.stylesGeneration != app.StylesGeneration())
        {
            context.styles.Load(app);
            context.stylesGeneration = app.StylesGeneration();
        }
        return context.styles;
    }

    std::string SaveViewState(const NodeViewState& view)
    {
        const float3x2& t = view.transform;
        JsonValue state = JsonValue::MakeObject();
        state.Set("transform", JsonFloatArray({ t.r0.x, t.r0.y, t.r0.z, t.r1.x, t.r1.y, t.r1.z }));
        return state.Write();
    }

    bool RestoreViewState(NodeViewState& view, std::string_view state)
    {
        const std::optional<JsonValue> object = ParseJsonObject(state);
        float m[6];
        if (!object || !JsonFloats(*object, "transform", m))
            return false;
        // A damaged state: a transform that can't be inverted (or isn't a number) would put
        // the canvas nowhere.
        const float det = m[0] * m[4] - m[1] * m[3];
        if (!std::all_of(std::begin(m), std::end(m), [](float v) { return std::isfinite(v); }) || std::fabs(det) < 1e-12f)
            return false;
        view.transform.r0 = float3{ m[0], m[1], m[2] };
        view.transform.r1 = float3{ m[3], m[4], m[5] };
        return true;
    }
}
