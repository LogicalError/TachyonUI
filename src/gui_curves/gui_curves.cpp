#include <gui_curves/gui_curves.h>

#include <gui_core/gui_json.h>
#include <gui_core/text/gui_text_system.h>

#include <optional>
#include <string>

namespace tachyon::curves
{
    namespace
    {
        // A Lucide shape (ISC), 24-unit strokes with round caps, in one neutral grey so it draws
        // as a mask in the color of where it's shown; as the theme registers its own.
        IconID RegisterIcon(ITextSystem* textSystem, const char* name, const char* shapes)
        {
            if (!textSystem)
                return IconID::Invalid;
            const std::string svg = std::string(R"(<svg viewBox="0 0 24 24" xmlns="http://www.w3.org/2000/svg" fill="none" stroke="#909090" )"
                                                R"(stroke-width="2" stroke-linecap="round" stroke-linejoin="round">)") + shapes + "</svg>";
            const std::string fullName = std::string("tachyon/") + name;
            return textSystem->RegisterIconFromSVG(fullName.c_str(), svg.data(), svg.size());
        }
    }

    void Styles::Load(GUIApplication& app)
    {
        GUITheme&     theme        = app.theme;
        StyleManager& styleManager = app.styleManager;
        ITextSystem*  textSystem   = app.textSystem;
        curveFrameAllStyleRef = theme.GetStyle("curve-frame-all");
        curveFieldStyleRef = theme.GetStyle("curve-field");
        curveWindowStyleRef = theme.GetStyle("curve-window");
        curveToolbarStyleRef = theme.GetStyle("curve-toolbar");
        curveChannelStyleRef = theme.GetStyle("curve-channel");
        curvePlotStyleRef = theme.GetStyle("curve-plot");
        curveLabelStyleRef = theme.GetStyle("curve-label");
        curveReadoutStyleRef = theme.GetStyle("curve-readout");
        curveBoxSelectStyleRef = theme.GetStyle("curve-box-select");
        curvePresetStyleRef = theme.GetStyle("curve-preset");
        curvePlotFramesStyleRef = theme.GetStyle("curve-plot-frames");
        curveTreeStyleRef = theme.GetStyle("curve-tree");
        curveTreeHeaderStyleRef = theme.GetStyle("curve-tree-header");
        curveTreeGroupStyleRef = theme.GetStyle("curve-tree-group");
        curveTreeRowStyleRef = theme.GetStyle("curve-tree-row");
        curveTreeRowHiddenStyleRef = theme.GetStyle("curve-tree-row-hidden");
        curveTreeSwatchStyleRef = theme.GetStyle("curve-tree-swatch");
        curveTreeNameStyleRef = theme.GetStyle("curve-tree-name");
        curveTreeValueStyleRef = theme.GetStyle("curve-tree-value");
        curveRulerStyleRef = theme.GetStyle("curve-ruler");
        curveRulerLabelStyleRef = theme.GetStyle("curve-ruler-label");
        curvePlayheadStyleRef = theme.GetStyle("curve-playhead");
        plotToolbarStyleRef = theme.GetStyle("plot-toolbar");
        plotChannelStyleRef = theme.GetStyle("plot-channel");
        plotStyleRef = theme.GetStyle("plot");
        plotLabelStyleRef = theme.GetStyle("plot-label");
        plotReadoutStyleRef = theme.GetStyle("plot-readout");
        curveFrameAllIcon = RegisterIcon(textSystem, "curve-frame-all", R"(<path d="M4 9V5a1 1 0 0 1 1-1h4M15 4h4a1 1 0 0 1 1 1v4M20 15v4a1 1 0 0 1-1 1h-4M9 20H5a1 1 0 0 1-1-1v-4"/>)");
        curveConstantIcon = RegisterIcon(textSystem, "curve-constant", R"(<path d="M3 18h6V6h6v12h6"/>)");
        curveLinearIcon = RegisterIcon(textSystem, "curve-linear", R"(<path d="M3 18 9 6l6 12 6-12"/>)");
        curveBezierIcon = RegisterIcon(textSystem, "curve-bezier", R"(<path d="M3 18c3 0 3-12 6-12s3 12 6 12 3-12 6-12"/>)");
        curveGridColor = theme.VariableColor(styleManager, "--curve-grid", color4f{ 0.08f, 0.09f, 0.11f, 1.0f });
        curveGridMajorColor = theme.VariableColor(styleManager, "--curve-grid-major", color4f{ 0.12f, 0.14f, 0.16f, 1.0f });
        curveZeroColor = theme.VariableColor(styleManager, "--curve-zero", color4f{ 0.2f, 0.23f, 0.27f, 1.0f });
        curveKeyEdgeColor = theme.VariableColor(styleManager, "--curve-plot", color4f{ 0.05f, 0.06f, 0.07f, 1.0f });
        curveSelectedKeyColor = theme.VariableColor(styleManager, "--text-1", color4f{ 0.91f, 0.92f, 0.94f, 1.0f });
        curveHandleColor = theme.VariableColor(styleManager, "--accent", color4f{ 0.42f, 0.61f, 1.0f, 1.0f });
        {
            // Value, red, green, blue, alpha: the design's axis colors, and the warning color for one value.
            static constexpr const char* kChannelVars[5] = { "--warn", "--axis-x", "--axis-y", "--axis-z", "--text-1" };
            static constexpr color4f kFallbacks[5] = { { 0.9f, 0.7f, 0.33f, 1.0f }, { 0.94f, 0.42f, 0.42f, 1.0f },
                                                       { 0.31f, 0.77f, 0.54f, 1.0f }, { 0.42f, 0.61f, 1.0f, 1.0f },
                                                       { 0.91f, 0.92f, 0.94f, 1.0f } };
            for (int c = 0; c < 5; ++c)
            {
                curveChannelColors[c] = theme.VariableColor(styleManager, kChannelVars[c], kFallbacks[c]);
                color4f faded = theme.GetColor(kChannelVars[c], kFallbacks[c]);
                faded.a *= 0.55f;
                curveChannelFadedColors[c] = styleManager.RegisterColorStyle(ColorStyle::Create(faded));
            }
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

    std::string SaveViewState(const CurveViewState& view)
    {
        if (!view.shownSet)
            return {};
        const CurveRange& r = view.shown;
        JsonValue state = JsonValue::MakeObject();
        state.Set("shown", JsonFloatArray({ r.timeMin, r.timeMax, r.valueMin, r.valueMax }));
        return state.Write();
    }

    bool RestoreViewState(CurveViewState& view, std::string_view state)
    {
        const std::optional<JsonValue> object = ParseJsonObject(state);
        float r[4];
        if (!object || !JsonFloats(*object, "shown", r) || !(r[0] < r[1]) || !(r[2] < r[3]))
            return false;
        view.shown    = CurveRange{ r[0], r[1], r[2], r[3] };
        view.shownSet = true;
        return true;
    }
}
