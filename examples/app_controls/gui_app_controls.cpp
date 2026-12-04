#include <app_controls/gui_app_controls.h>

#include <gui_core/gui_json.h>
#include <gui_core/text/gui_text_system.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace tachyon::app_controls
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
            const std::string fullName = std::string("app_controls/") + name;
            return textSystem->RegisterIconFromSVG(fullName.c_str(), svg.data(), svg.size());
        }
    }

    void Styles::Load(GUIApplication& app)
    {
        GUITheme&     theme        = app.theme;
        StyleManager& styleManager = app.styleManager;
        ITextSystem*  textSystem   = app.textSystem;
        timelineStyleRef = theme.GetStyle("timeline");
        timelineTransportStyleRef = theme.GetStyle("timeline-transport");
        timelineButtonStyleRef = theme.GetStyle("timeline-button");
        timelinePlayStyleRef = theme.GetStyle("timeline-play");
        timelineLoopStyleRef = theme.GetStyle("timeline-loop");
        timelineTimeStyleRef = theme.GetStyle("timeline-time");
        timelineTimeCurrentStyleRef = theme.GetStyle("timeline-time-current");
        timelineTimeTotalStyleRef = theme.GetStyle("timeline-time-total");
        timelineFrameStyleRef = theme.GetStyle("timeline-frame");
        timelineScrubberStyleRef = theme.GetStyle("timeline-scrubber");
        timelineReadyStyleRef = theme.GetStyle("timeline-ready");
        timelineTickStyleRef = theme.GetStyle("timeline-tick");
        timelineTickMajorStyleRef = theme.GetStyle("timeline-tick-major");
        timelineMarkerStyleRef = theme.GetStyle("timeline-marker");
        timelinePlayheadStyleRef = theme.GetStyle("timeline-playhead");
        timelineEditorStyleRef = theme.GetStyle("timeline-editor");
        timelineToolbarStyleRef = theme.GetStyle("timeline-toolbar");
        timelineDividerStyleRef = theme.GetStyle("timeline-divider");
        timelineSnapStyleRef = theme.GetStyle("timeline-snap");
        viewportStyleRef = theme.GetStyle("viewport");
        viewportToolsStyleRef = theme.GetStyle("viewport-tools");
        viewportToolStyleRef = theme.GetStyle("viewport-tool");
        viewportAxisLabelStyleRef = theme.GetStyle("viewport-axis-label");
        timelineZoomStyleRef = theme.GetStyle("timeline-zoom");
        timelineZoomIconStyleRef = theme.GetStyle("timeline-zoom-icon");
        timelineHeaderStyleRef = theme.GetStyle("timeline-header");
        timelineListHeaderStyleRef = theme.GetStyle("timeline-list-header");
        timelineListTitleStyleRef = theme.GetStyle("timeline-list-title");
        timelineFilterStyleRef = theme.GetStyle("timeline-filter");
        timelineAddTrackStyleRef = theme.GetStyle("timeline-add-track");
        timelineBodyStyleRef = theme.GetStyle("timeline-body");
        timelineListStyleRef = theme.GetStyle("timeline-list");
        timelineRowStyleRef = theme.GetStyle("timeline-row");
        timelineChevronStyleRef = theme.GetStyle("timeline-chevron");
        timelineChipStyleRef = theme.GetStyle("timeline-chip");
        timelineGroupNameStyleRef = theme.GetStyle("timeline-group-name");
        timelineTrackNameStyleRef = theme.GetStyle("timeline-track-name");
        timelineMuteStyleRef = theme.GetStyle("timeline-mute");
        timelineSoloStyleRef = theme.GetStyle("timeline-solo");
        timelineRulerStyleRef = theme.GetStyle("timeline-ruler");
        timelineRulerLabelStyleRef = theme.GetStyle("timeline-ruler-label");
        timelinePlayheadLabelStyleRef = theme.GetStyle("timeline-playhead-label");
        timelineLanesStyleRef = theme.GetStyle("timeline-lanes");
        timelineLaneSelectedStyleRef = theme.GetStyle("timeline-lane-selected");
        timelineRowLineStyleRef = theme.GetStyle("timeline-row-line");
        timelineOutsideStyleRef = theme.GetStyle("timeline-outside");
        timelineLoopRangeStyleRef = theme.GetStyle("timeline-loop-range");
        timelineLoopEdgeStyleRef = theme.GetStyle("timeline-loop-edge");
        timelineClipStyleRef = theme.GetStyle("timeline-clip");
        timelineEventStyleRef = theme.GetStyle("timeline-event");
        timelineEventChipStyleRef = theme.GetStyle("timeline-event-chip");
        timelineEventLabelStyleRef = theme.GetStyle("timeline-event-label");
        timelineBoxSelectStyleRef = theme.GetStyle("timeline-box-select");
        timelineScrollStyleRef = theme.GetStyle("timeline-scroll");
        timelineScrollThumbStyleRef = theme.GetStyle("timeline-scroll-thumb");
        timelineStartIcon = RegisterIcon(textSystem, "timeline-start", R"(<path d="M19 20 9 12l10-8ZM5 19V5"/>)");
        timelineStepBackIcon = RegisterIcon(textSystem, "timeline-step-back", R"(<path d="M11 17l-5-5 5-5M18 17l-5-5 5-5"/>)");
        timelineStepIcon = RegisterIcon(textSystem, "timeline-step", R"(<path d="m13 17 5-5-5-5M6 17l5-5-5-5"/>)");
        timelineEndIcon = RegisterIcon(textSystem, "timeline-end", R"(<path d="M5 4l10 8-10 8ZM19 5v14"/>)");
        timelineLoopIcon = RegisterIcon(textSystem, "timeline-loop", R"(<path d="m17 2 4 4-4 4M3 11v-1a4 4 0 0 1 4-4h14M7 22l-4-4 4-4M21 13v1a4 4 0 0 1-4 4H3"/>)");
        timelinePrevKeyIcon = RegisterIcon(textSystem, "timeline-prev-key", R"(<path d="M11 17l-5-5 5-5M18 17l-5-5 5-5"/>)");
        timelineNextKeyIcon = RegisterIcon(textSystem, "timeline-next-key", R"(<path d="m13 17 5-5-5-5M6 17l5-5-5-5"/>)");
        timelineSnapIcon = RegisterIcon(textSystem, "timeline-snap", R"(<path d="m6 15-4-4 6.75-6.77a7.79 7.79 0 0 1 11 11L13 22l-4-4 6.39-6.36a2.14 2.14 0 0 0-3-3L6 15M5 8l4 4M12 15l4 4"/>)");
        timelineZoomInIcon = RegisterIcon(textSystem, "timeline-zoom-in", R"(<path d="M11 4a7 7 0 1 0 0 14 7 7 0 0 0 0-14ZM20 20l-3.5-3.5M8 11h6M11 8v6"/>)");
        timelineZoomOutIcon = RegisterIcon(textSystem, "timeline-zoom-out", R"(<path d="M11 4a7 7 0 1 0 0 14 7 7 0 0 0 0-14ZM20 20l-3.5-3.5M8 11h6"/>)");
        timelineLockIcon = RegisterIcon(textSystem, "timeline-lock", R"(<path d="M5 11h14v10H5ZM7 11V7a5 5 0 0 1 10 0v4"/>)");
        timelineUnlockIcon = RegisterIcon(textSystem, "timeline-unlock", R"(<path d="M5 11h14v10H5ZM7 11V7a5 5 0 0 1 9.9-1"/>)");
        timelineKeyIcon = RegisterIcon(textSystem, "timeline-key", R"(<path d="m12 4 8 8-8 8-8-8Z"/>)");
        timelineAudioIcon = RegisterIcon(textSystem, "timeline-audio", R"(<path d="M11 5 6 9H2v6h4l5 4ZM15.5 8.5a5 5 0 0 1 0 7M19 5a10 10 0 0 1 0 14"/>)");
        timelineEventsIcon = RegisterIcon(textSystem, "timeline-events", R"(<path d="M4 22V4M4 4h12l-2 4 2 4H4"/>)");
        viewportSelectIcon = RegisterIcon(textSystem, "viewport-select", R"(<path d="M4.04 4.69a.5.5 0 0 1 .65-.65l16 6.5a.5.5 0 0 1-.06.95l-6.13 1.58a2 2 0 0 0-1.43 1.43l-1.58 6.13a.5.5 0 0 1-.95.06Z"/>)");
        viewportMoveIcon = RegisterIcon(textSystem, "viewport-move", R"(<path d="M12 2v20M15 19l-3 3-3-3M19 9l3 3-3 3M2 12h20M5 9l-3 3 3 3M9 5l3-3 3 3"/>)");
        viewportRotateIcon = RegisterIcon(textSystem, "viewport-rotate", R"(<path d="M21 12a9 9 0 1 1-9-9c2.52 0 4.93 1 6.74 2.74L21 8M21 3v5h-5"/>)");
        viewportScaleIcon = RegisterIcon(textSystem, "viewport-scale", R"(<path d="M5 7v11a1 1 0 0 0 1 1h11M5.3 18.7 11 13"/><circle cx="19" cy="19" r="2"/><circle cx="5" cy="5" r="2"/>)");
        timelineKeyColor = theme.VariableColor(styleManager, "--timeline-key", color4f{ 0.79f, 0.81f, 0.85f, 1.0f });
        timelineKeyEdgeColor = theme.VariableColor(styleManager, "--bg-panel", color4f{ 0.07f, 0.08f, 0.09f, 1.0f });
        timelineKeySelectedColor = theme.VariableColor(styleManager, "--accent", color4f{ 0.42f, 0.61f, 1.0f, 1.0f });
        timelineKeySelectedEdgeColor = theme.VariableColor(styleManager, "--text-1", color4f{ 0.91f, 0.92f, 0.94f, 1.0f });
        timelineSummaryKeyColor = theme.VariableColor(styleManager, "--timeline-summary", color4f{ 0.42f, 0.45f, 0.5f, 1.0f });
        timelineWaveColor = theme.VariableColor(styleManager, "--timeline-wave", color4f{ 0.2f, 0.82f, 0.75f, 0.65f });
        {
            static constexpr const char* kAxisVars[5] = { "--warn", "--axis-x", "--axis-y", "--axis-z", "--text-1" };
            static constexpr color4f kFallbacks[5] = { { 0.9f, 0.7f, 0.33f, 1.0f }, { 0.94f, 0.42f, 0.42f, 1.0f },
                                                       { 0.31f, 0.77f, 0.54f, 1.0f }, { 0.42f, 0.61f, 1.0f, 1.0f },
                                                       { 0.91f, 0.92f, 0.94f, 1.0f } };
            for (int c = 0; c < 5; ++c)
            {
                axisColors[c] = theme.VariableColor(styleManager, kAxisVars[c], kFallbacks[c]);
                color4f faded = theme.GetColor(kAxisVars[c], kFallbacks[c]);
                faded.a *= 0.55f;
                axisFadedColors[c] = styleManager.RegisterColorStyle(ColorStyle::Create(faded));
            }
        }
        selectionColor = theme.VariableColor(styleManager, "--text-1", color4f{ 0.91f, 0.92f, 0.94f, 1.0f });
        timelineFpsStyleRef = theme.GetStyle("timeline-fps");
        theme.RegisterDropdownParts(timelineFpsStyleRef, "timeline-fps");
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

    std::string SaveViewState(const TimelineViewState& view)
    {
        JsonValue state = JsonValue::MakeObject();
        state.Set("start", double(view.viewStart));
        state.Set("length", double(view.viewLength));
        state.Set("zoom", view.zoom);
        return state.Write();
    }

    bool RestoreViewState(TimelineViewState& view, std::string_view state)
    {
        const std::optional<JsonValue> object = ParseJsonObject(state);
        if (!object)
            return false;
        const std::optional<float> start = JsonFloat(*object, "start"), length = JsonFloat(*object, "length"), zoom = JsonFloat(*object, "zoom");
        if (!start || !length || !zoom)
            return false;
        // A damaged state: no negative span (0 shows the whole duration), nothing that isn't a number.
        if (!std::isfinite(*start) || !std::isfinite(*length) || *length < 0.0f)
            return false;
        view.viewStart  = *start;
        view.viewLength = *length;
        view.zoom       = std::clamp(int(std::lround(*zoom)), 0, 100);
        return true;
    }

    std::string SaveViewState(const ViewportCamera& camera)
    {
        JsonValue state = JsonValue::MakeObject();
        state.Set("target", JsonFloatArray({ camera.target.x, camera.target.y, camera.target.z }));
        state.Set("distance", double(camera.distance));
        state.Set("yaw", double(camera.yaw));
        state.Set("pitch", double(camera.pitch));
        state.Set("fovY", double(camera.fovY));
        state.Set("orthographic", camera.orthographic);
        return state.Write();
    }

    bool RestoreViewState(ViewportCamera& camera, std::string_view state)
    {
        const std::optional<JsonValue> object = ParseJsonObject(state);
        if (!object)
            return false;
        float target[3];
        const std::optional<float> distance = JsonFloat(*object, "distance"), yaw = JsonFloat(*object, "yaw"),
                                   pitch = JsonFloat(*object, "pitch"), fovY = JsonFloat(*object, "fovY");
        const JsonValue* orthographic = object->Find("orthographic");
        if (!JsonFloats(*object, "target", target) || !distance || !yaw || !pitch || !fovY || !(*distance > 0.0f)
            || !(*fovY > 0.0f && *fovY < 3.14f) || !orthographic || !orthographic->IsBool())
            return false;
        camera.target       = float3{ target[0], target[1], target[2] };
        camera.distance     = *distance;
        camera.yaw          = *yaw;
        camera.pitch        = *pitch;
        camera.fovY         = *fovY;
        camera.orthographic = orthographic->AsBool();
        return true;
    }
}
