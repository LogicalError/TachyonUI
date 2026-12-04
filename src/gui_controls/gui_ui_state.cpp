// Saved UI state (#21): the windows, dock trees, tables, toolbars and app values an app
// names, as JSON the host stores.

#include <gui_controls/gui_application.h>
#include <gui_controls/controls_toolbar_dock.h>
#include <gui_core/gui_json.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace tachyon
{
    namespace
    {
        constexpr int kStateVersion = 1;
        constexpr const char* kSideNames[kToolbarSideCount] = { "Top", "Right", "Bottom", "Left" };

        const char* ModeName(WindowMode mode)
        {
            switch (mode)
            {
                case WindowMode::Maximized:           return "Maximized";
                case WindowMode::Fullscreen:          return "Fullscreen";
                case WindowMode::ExclusiveFullscreen: return "ExclusiveFullscreen";
                default:                              return "Normal";   // a minimized window comes back normal
            }
        }

        WindowMode ModeFromName(std::string_view name)
        {
            if (name == "Maximized")           return WindowMode::Maximized;
            if (name == "Fullscreen")          return WindowMode::Fullscreen;
            if (name == "ExclusiveFullscreen") return WindowMode::ExclusiveFullscreen;
            return WindowMode::Normal;
        }

        // A monitor's whole area, or its work area where the backend gives no other.
        IntRect MonitorBounds(const MonitorInfo& monitor)
        {
            return monitor.rect.w > 0 && monitor.rect.h > 0 ? monitor.rect : monitor.workArea;
        }


        template<class Entry, class Target>
        void Upsert(std::vector<Entry>& entries, std::string key, Target target)
        {
            for (Entry& entry : entries)
                if (entry.key == key) { entry.target = target; return; }
            entries.push_back(Entry{ std::move(key), target });
        }

        std::string StringOf(const JsonValue& object, const char* name)
        {
            const JsonValue* v = object.Find(name);
            return v && v->IsString() ? v->AsString() : std::string();
        }

        // Each side's items by debugName: { "Top": ["File", "View"], "Right": [], ... }.
        JsonValue ToolbarSidesJson(std::span<const std::vector<ToolbarItem>, kToolbarSideCount> sides)
        {
            JsonValue bySide = JsonValue::MakeObject();
            for (int s = 0; s < kToolbarSideCount; ++s)
            {
                JsonValue names = JsonValue::MakeArray();
                for (const ToolbarItem& item : sides[size_t(s)])
                    names.Push(item.debugName);
                bySide.Set(kSideNames[s], std::move(names));
            }
            return bySide;
        }

        // Each item `saved` names on its side and place; the rest stay on their own sides, after.
        void PlaceToolbarItems(std::span<std::vector<ToolbarItem>, kToolbarSideCount> sides, const JsonValue& saved)
        {
            std::vector<ToolbarItem> pool;
            std::vector<int>         poolSide;
            for (int s = 0; s < kToolbarSideCount; ++s)
                for (ToolbarItem& item : sides[size_t(s)]) { pool.push_back(std::move(item)); poolSide.push_back(s); }
            std::vector<bool> placed(pool.size(), false);
            std::vector<ToolbarItem> rebuilt[kToolbarSideCount];
            for (int s = 0; s < kToolbarSideCount; ++s)
                if (const JsonValue* names = saved.Find(kSideNames[s]))
                    for (const JsonValue& name : names->Items())
                        for (size_t i = 0; i < pool.size(); ++i)
                            if (!placed[i] && pool[i].debugName == name.AsString())
                            {
                                placed[i] = true;
                                rebuilt[s].push_back(std::move(pool[i]));
                                break;
                            }
            for (size_t i = 0; i < pool.size(); ++i)
                if (!placed[i]) rebuilt[poolSide[i]].push_back(std::move(pool[i]));
            for (int s = 0; s < kToolbarSideCount; ++s)
                sides[size_t(s)] = std::move(rebuilt[s]);
        }

    }

    std::string SaveToolbarLayout(std::span<const std::vector<ToolbarItem>, kToolbarSideCount> sides)
    {
        return ToolbarSidesJson(sides).Write();
    }

    bool ApplyToolbarLayout(std::span<std::vector<ToolbarItem>, kToolbarSideCount> sides, std::string_view text)
    {
        const Result<JsonValue> saved = JsonValue::Parse(text);
        if (!saved || !saved->IsObject())
            return false;
        PlaceToolbarItems(sides, *saved);
        return true;
    }

    void GUIApplication::PersistWindow(std::string key, ID windowID)                    { Upsert(m_persistWindows, std::move(key), windowID); }
    void GUIApplication::PersistToolbars(std::string key, std::span<std::vector<ToolbarItem>, kToolbarSideCount> sides)
                                                                                         { Upsert(m_persistToolbars, std::move(key), sides); }
    void GUIApplication::PersistValue(std::string key, bool& value)                      { Upsert(m_persistValues, std::move(key), PersistedValue::Target(&value)); }
    void GUIApplication::PersistValue(std::string key, int& value)                       { Upsert(m_persistValues, std::move(key), PersistedValue::Target(&value)); }
    void GUIApplication::PersistValue(std::string key, float& value)                     { Upsert(m_persistValues, std::move(key), PersistedValue::Target(&value)); }
    void GUIApplication::PersistValue(std::string key, std::string& value)               { Upsert(m_persistValues, std::move(key), PersistedValue::Target(&value)); }
    void GUIApplication::PersistShortcuts(std::string key, CommandManager& commands)     { Upsert(m_persistShortcuts, std::move(key), &commands); }
    void GUIApplication::PersistJson(std::string section, std::string key, std::function<JsonValue()> save,
                                     std::function<void(const JsonValue&)> restore)
    {
        for (PersistedJson& entry : m_persistJson)
            if (entry.section == section && entry.key == key)
            {
                entry.save    = std::move(save);
                entry.restore = std::move(restore);
                return;
            }
        m_persistJson.push_back({ std::move(section), std::move(key), std::move(save), std::move(restore) });
    }
    void GUIApplication::PersistThemeVariables(std::string key)
    {
        if (std::find(m_persistThemeVariables.begin(), m_persistThemeVariables.end(), key) == m_persistThemeVariables.end())
            m_persistThemeVariables.push_back(std::move(key));
    }

    std::optional<JsonValue> GUIApplication::SaveWindowPlace(ID windowID) const
    {
        if (!windowManager || windowManager->GetWindowHandle(windowID) == nullptr)
            return std::nullopt;
        const IntRect rect = windowManager->GetWindowRect(windowID);
        JsonValue w = JsonValue::MakeObject();
        w.Set("x", rect.x); w.Set("y", rect.y); w.Set("w", rect.w); w.Set("h", rect.h);
        w.Set("mode", ModeName(windowManager->GetWindowMode(windowID)));
        // The monitor it's on (its center's), so it can come back there, or to the same
        // place on another monitor when that one is gone.
        const int2 center{ rect.x + rect.w / 2, rect.y + rect.h / 2 };
        for (const MonitorInfo& monitor : windowManager->Monitors())
        {
            const IntRect bounds = MonitorBounds(monitor);
            if (bounds.Contains(center))
            {
                JsonValue m = JsonValue::MakeObject();
                m.Set("x", bounds.x); m.Set("y", bounds.y); m.Set("w", bounds.w); m.Set("h", bounds.h);
                w.Set("monitor", std::move(m));
                break;
            }
        }
        return w;
    }

    std::optional<GUIApplication::WindowPlace> GUIApplication::ReadWindowPlace(const JsonValue* saved)
    {
        if (!saved || !saved->IsObject())
            return std::nullopt;
        const JsonValue* w = saved;
        WindowPlace place;
        place.rect = IntRect{ int32_t(w->Find("x") ? w->Find("x")->AsNumber() : 0), int32_t(w->Find("y") ? w->Find("y")->AsNumber() : 0),
                                 int32_t(w->Find("w") ? w->Find("w")->AsNumber() : 0), int32_t(w->Find("h") ? w->Find("h")->AsNumber() : 0) };
        if (place.rect.w <= 0 || place.rect.h <= 0)
            return std::nullopt;
        place.mode = ModeFromName(w->Find("mode") ? w->Find("mode")->AsString() : std::string_view{});
        if (const JsonValue* m = w->Find("monitor"); m && m->IsObject())
        {
            auto number = [m](const char* name) { const JsonValue* v = m->Find(name); return v ? int32_t(v->AsNumber()) : 0; };
            place.monitor = IntRect{ number("x"), number("y"), number("w"), number("h") };
        }
        return place;
    }

    void GUIApplication::RestoreWindowPlace(ID windowID, const WindowPlace& place)
    {
        if (place.rect.w <= 0 || place.rect.h <= 0)
            return;
        RestoredWindow restored;
        restored.rect       = place.rect;
        restored.mode       = place.mode;
        restored.monitor    = place.monitor;
        restored.hasMonitor = place.monitor.w > 0 && place.monitor.h > 0;
        m_restoredWindows[windowID] = restored;
    }

    std::string GUIApplication::SaveUIState() const
    {
        JsonValue doc = JsonValue::MakeObject();
        doc.Set("version", kStateVersion);

        JsonValue windows = JsonValue::MakeObject();
        for (const auto& [key, windowID] : m_persistWindows)
            if (std::optional<JsonValue> w = SaveWindowPlace(windowID))
                windows.Set(key, std::move(*w));
        doc.Set("windows", std::move(windows));

        JsonValue toolbars = JsonValue::MakeObject();
        for (const auto& [key, sides] : m_persistToolbars)
            toolbars.Set(key, ToolbarSidesJson(sides));
        doc.Set("toolbars", std::move(toolbars));

        // Only the shortcuts the user changed, so the rest follow the app's own.
        JsonValue shortcuts = JsonValue::MakeObject();
        for (const auto& [key, commands] : m_persistShortcuts)
        {
            JsonValue list = JsonValue::MakeArray();
            for (const CommandManager::Command& command : commands->GetCommands())
            {
                if (!command.IsRebound())
                    continue;
                JsonValue c = JsonValue::MakeObject();
                c.Set("mode", std::string(commands->GetModeName(command.mode)));
                c.Set("command", command.description);
                // Which of the commands of this name in its mode, when it isn't the first.
                int nth = 0;
                for (const CommandID id : commands->GetCommandsForMode(command.mode))
                {
                    const CommandManager::Command* other = commands->GetCommand(id);
                    if (other == &command)
                        break;
                    if (other->description == command.description)
                        ++nth;
                }
                if (nth > 0)
                    c.Set("nth", nth);
                c.Set("key", int(command.key));
                c.Set("modifiers", int(command.modifiers));
                list.Push(std::move(c));
            }
            shortcuts.Set(key, std::move(list));
        }
        doc.Set("shortcuts", std::move(shortcuts));

        // Each theme's variables, by its path: { "themes/dark.css": { "--bg-panel": "#202020" } }.
        JsonValue themeVariables = JsonValue::MakeObject();
        for (const std::string& key : m_persistThemeVariables)
        {
            JsonValue byTheme = JsonValue::MakeObject();
            for (const auto& [path, variables] : m_themeVariables)
            {
                if (variables.empty())
                    continue;
                JsonValue set = JsonValue::MakeObject();
                for (const auto& [name, value] : variables)
                    set.Set(name, value);
                byTheme.Set(path, std::move(set));
            }
            themeVariables.Set(key, std::move(byTheme));
        }
        doc.Set("themeVariables", std::move(themeVariables));

        // The libraries' own, each section an object of keys.
        for (size_t i = 0; i < m_persistJson.size(); ++i)
        {
            const std::string& name = m_persistJson[i].section;
            if (std::any_of(m_persistJson.begin(), m_persistJson.begin() + i, [&](const PersistedJson& e) { return e.section == name; }))
                continue;
            JsonValue section = JsonValue::MakeObject();
            for (const PersistedJson& entry : m_persistJson)
                if (entry.section == name && entry.save)
                    if (JsonValue value = entry.save(); !value.IsNull())   // null: nothing to keep
                        section.Set(entry.key, std::move(value));
            doc.Set(name, std::move(section));
        }

        JsonValue values = JsonValue::MakeObject();
        for (const auto& [key, target] : m_persistValues)
            std::visit([&](auto* v) { values.Set(key, JsonValue(*v)); }, target);
        doc.Set("values", std::move(values));

        return doc.Write();
    }

    Result<void> GUIApplication::RestoreUIState(std::string_view json)
    {
        Result<JsonValue> parsed = JsonValue::Parse(json);
        if (!parsed)
            return parsed.GetError();
        const JsonValue& doc = *parsed;
        if (!doc.IsObject())
            return Error{ ErrorCode::ParseFailed, "UI state: not a JSON object" };
        if (const JsonValue* version = doc.Find("version"); version && version->AsNumber() > kStateVersion)
            return Error{ ErrorCode::Unsupported, "UI state: saved by a newer version" };

        auto section = [&](const char* name, std::string_view key) -> const JsonValue* {
            const JsonValue* s = doc.Find(name);
            return s ? s->Find(key) : nullptr;
        };

        // Windows: applied when each is next declared (OpenWindow).
        for (const auto& [key, windowID] : m_persistWindows)
            if (std::optional<WindowPlace> place = ReadWindowPlace(section("windows", key)))
                RestoreWindowPlace(windowID, *place);

        // Toolbars: each named item on its saved side and place; the rest stay where they are.
        for (const auto& [key, sides] : m_persistToolbars)
        {
            const JsonValue* saved = section("toolbars", key);
            if (saved && saved->IsObject())
                PlaceToolbarItems(sides, *saved);
        }

        // Shortcuts: each command by its mode's name and its description (and which of that
        // name, when a mode has more); ones not found are skipped.
        for (const auto& [key, commands] : m_persistShortcuts)
        {
            const JsonValue* saved = section("shortcuts", key);
            if (!saved)
                continue;
            for (const JsonValue& c : saved->Items())
            {
                auto number = [&c](const char* name, double max) -> std::optional<uint32_t> {
                    const JsonValue* v = c.Find(name);
                    if (!v || !v->IsNumber() || !(v->AsNumber() >= 0 && v->AsNumber() <= max))
                        return std::nullopt;
                    return uint32_t(v->AsNumber());
                };
                const std::optional<uint32_t> keyCode   = number("key", 0xFFFF);
                const std::optional<uint32_t> modifiers = number("modifiers", 0xFF);
                if (!keyCode || !modifiers)
                    continue;
                const std::optional<uint32_t> nth = c.Find("nth") ? number("nth", 0xFFFF) : std::optional<uint32_t>(0);
                if (!nth)
                    continue;
                const std::string mode = StringOf(c, "mode");
                const std::string name = StringOf(c, "command");
                for (uint32_t m = 0; m < commands->GetModeCount(); ++m)
                {
                    if (commands->GetModeName(CommandMode(m)) != mode)
                        continue;
                    uint32_t seen = 0;
                    for (const CommandID id : commands->GetCommandsForMode(CommandMode(m)))
                        if (commands->GetCommand(id)->description == name && seen++ == *nth)
                        {
                            commands->SetShortcut(id, KeyCode(*keyCode), KeyModifier(*modifiers));
                            break;
                        }
                    break;
                }
            }
        }

        // Theme variables, in place of the ones set before; the theme loads again with them, when
        // they differ from the ones it has (a start that changed nothing loads it once).
        for (const std::string& key : m_persistThemeVariables)
        {
            const JsonValue* saved = section("themeVariables", key);
            if (!saved || !saved->IsObject())
                continue;
            decltype(m_themeVariables) restored;
            for (const auto& [path, set] : saved->Members())
            {
                if (!set.IsObject())
                    continue;
                ThemeVariableOverrides& variables = restored[ThemePathKey(path)];
                for (const auto& [name, value] : set.Members())
                    if (value.IsString())
                        variables[name] = value.AsString();
            }
            // A theme without changes is the same whether it has an empty set or none.
            auto withoutEmpty = [](decltype(m_themeVariables) sets) {
                std::erase_if(sets, [](const auto& entry) { return entry.second.empty(); });
                return sets;
            };
            if (withoutEmpty(restored) != withoutEmpty(m_themeVariables))
            {
                m_themeVariables = std::move(restored);
                m_themeReloadPending = true;
            }
        }

        // The libraries' own: each gets what's saved under its section and key.
        for (const PersistedJson& entry : m_persistJson)
            if (const JsonValue* saved = section(entry.section.c_str(), entry.key); saved && entry.restore)
                entry.restore(*saved);

        // App values, by their own type; a value of another type is skipped.
        for (const auto& [key, target] : m_persistValues)
        {
            const JsonValue* v = section("values", key);
            if (!v)
                continue;
            std::visit([&](auto* t) {
                using T = std::remove_pointer_t<decltype(t)>;
                if constexpr (std::is_same_v<T, bool>)             { if (v->IsBool())   *t = v->AsBool(); }
                else if constexpr (std::is_same_v<T, std::string>) { if (v->IsString()) *t = v->AsString(); }
                else                                               { if (v->IsNumber()) *t = T(v->AsNumber()); }
            }, target);
        }
        return {};
    }

    void GUIApplication::PlaceOnSavedMonitor(RestoredWindow& restored) const
    {
        // Its monitor is still there: where it was. Gone (unplugged, or the displays
        // rearranged): the same place on a monitor of the same size, else on the primary one,
        // inside that monitor's work area.
        const auto& monitors = windowManager->Monitors();
        if (!restored.hasMonitor || monitors.empty())
            return;
        const MonitorInfo* target = nullptr;
        for (const MonitorInfo& monitor : monitors)
            if (MonitorBounds(monitor) == restored.monitor)
                return;
        for (const MonitorInfo& monitor : monitors)
            if (MonitorBounds(monitor).size == restored.monitor.size)
            {
                target = &monitor;
                break;
            }
        if (!target)
            target = &windowManager->GetPrimaryMonitor();

        IntRect& rect = restored.rect;
        rect.position = MonitorBounds(*target).position + (rect.position - restored.monitor.position);
        const IntRect& area = target->workArea;
        rect.w = std::min(rect.w, area.w);
        rect.h = std::min(rect.h, area.h);
        rect.x = std::clamp(rect.x, area.x, area.x + area.w - rect.w);
        rect.y = std::clamp(rect.y, area.y, area.y + area.h - rect.h);
    }

    void GUIApplication::ApplyRestoredWindow(ID windowID, LayoutOverride& constraints, ElementFlags& flags)
    {
        const auto it = m_restoredWindows.find(windowID);
        if (it == m_restoredWindows.end())
            return;
        RestoredWindow& restored = it->second;
        const bool exists = windowManager->GetWindowHandle(windowID) != nullptr;
        if (!restored.rectDone)
        {
            // Off every monitor (a display unplugged, a position saved wrong): keep the size, let
            // the app place it. Its top, where it's grabbed and closed, must be on a monitor:
            // inside a work area, with some of its width. Checked here, in a frame, when the
            // monitors are known.
            restored.hasPosition = false;
            if (windowManager->Monitors().empty())   // the first frame's are read at its end
                windowManager->RefreshMonitors();
            PlaceOnSavedMonitor(restored);
            for (const MonitorInfo& monitor : windowManager->Monitors())
            {
                const IntRect& a = monitor.workArea;
                const int32_t  top = restored.rect.y;
                const int32_t  visibleWidth = std::min(restored.rect.x + restored.rect.w, a.x + a.w)
                                            - std::max(restored.rect.x, a.x);
                if (top >= a.y && top < a.y + a.h - styleManager.Px(32)
                    && visibleWidth >= std::min(restored.rect.w, int32_t(styleManager.Px(100))))
                    restored.hasPosition = true;
            }
            if (exists)
            {
                IntRect rect = restored.rect;
                if (!restored.hasPosition)
                    rect.position = windowManager->GetWindowRect(windowID).position;
                (void)windowManager->SetWindowRect(windowID, rect);
            }
            else
            {
                // The OS window is made from this declaration's constraints.
                constraints.width.SetValue(Pixels{ restored.rect.w });
                constraints.height.SetValue(Pixels{ restored.rect.h });
                if (restored.hasPosition)
                {
                    constraints.Position(restored.rect.x, restored.rect.y);
                    flags = flags & ~ElementFlags::WindowIsCentered;
                }
            }
            restored.rectDone = true;
        }
        if (restored.mode == WindowMode::Normal)
            m_restoredWindows.erase(it);
        else if (exists)
        {
            windowManager->SetWindowMode(windowID, restored.mode);
            m_restoredWindows.erase(it);
        }
    }
}
