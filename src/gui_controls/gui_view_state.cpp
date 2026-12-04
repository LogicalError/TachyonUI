#include <gui_controls/gui_view_state.h>
#include <gui_core/gui_json.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>

namespace tachyon
{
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

    std::string SaveViewState(const GUIApplication::SettingsPanelState& settings)
    {
        for (const GUIApplication::SettingsPanelState::Page& page : settings.pages)
            if (page.id == settings.selectedID)
            {
                JsonValue state = JsonValue::MakeObject();
                state.Set("page", page.name);
                return state.Write();
            }
        return {};
    }

    bool RestoreViewState(GUIApplication::SettingsPanelState& settings, std::string_view state)
    {
        const std::optional<JsonValue> object = ParseJsonObject(state);
        const JsonValue* name = object ? object->Find("page") : nullptr;
        if (!name || !name->IsString())
            return false;
        for (const GUIApplication::SettingsPanelState::Page& page : settings.pages)
            if (page.name == name->AsString())
            {
                settings.selectedID = page.id;
                return true;
            }
        return false;
    }
}
