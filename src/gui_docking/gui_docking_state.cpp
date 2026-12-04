#include <gui_docking/gui_docking.h>
#include <gui_docking/gui_docking_internal.h>

#include <gui_core/gui_json.h>

#include <algorithm>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace tachyon::docking
{
    namespace
    {
        // A panel's key: its type when it has one, else its title.
        std::string PanelKey(const Panel& panel) { return panel.panelType.empty() ? panel.title : panel.panelType; }

        // The layout's panel for a saved tab of `key`: the first of that key not handed out
        // yet, so a tree with two of a kind gets two panels; else the one `makePanel` makes
        // (it adds it to the layout), recorded in `made`. Nullopt when there's neither.
        std::optional<ID> PanelForKey(DockingLayout& layout, std::string_view key, std::vector<ID>& handed,
                                      const std::function<std::optional<ID>(std::string_view)>& makePanel, std::vector<ID>& made)
        {
            for (const auto& [id, panel] : layout.panels)
                if (PanelKey(panel) == key && std::find(handed.begin(), handed.end(), id) == handed.end())
                {
                    handed.push_back(id);
                    return id;
                }
            if (!makePanel)
                return std::nullopt;
            const std::optional<ID> created = makePanel(key);
            if (!created || layout.panels.find(*created) == layout.panels.end())
                return std::nullopt;   // it made none
            made.push_back(*created);
            handed.push_back(*created);
            return created;
        }

        DockNode* FirstLeaf(DockNode* node)
        {
            while (node != nullptr && !node->isLeaf)
                node = node->first ? node->first.get() : node->second.get();
            return node;
        }

        // A layout's dock tree as JSON, panels by key; null when it has none.
        std::optional<JsonValue> DockTreeJson(const DockingLayout& layout)
        {
            if (!layout.root)
                return std::nullopt;
            const std::string tree = SerializeDockTree(*layout.root, [&layout](ID id) {
                const auto it = layout.panels.find(id);
                return it != layout.panels.end() ? PanelKey(it->second) : std::string();
            });
            Result<JsonValue> parsed = JsonValue::Parse(tree);
            return parsed ? std::optional<JsonValue>(std::move(*parsed)) : std::nullopt;
        }

        // A saved dock tree applied to a layout: panels by key, a panel `makePanel` makes for
        // each it lacks, the ones it hasn't to its first leaf. False when it can't be read; the
        // layout stays. The old tree's node and tab-bar IDs go back to `idManager`.
        bool ApplyDockTree(DockingLayout& layout, std::string_view tree, IDManager& idManager,
                           const std::function<std::optional<ID>(std::string_view)>& makePanel = {})
        {
            std::vector<ID> handed, made;
            std::unique_ptr<DockNode> root = ParseDockTree(tree, [&](std::string_view panelKey) {
                return PanelForKey(layout, panelKey, handed, makePanel, made);
            });
            if (!root)
            {
                // Never shown: only their IDs, when CreatePanel made them, to give back.
                for (const ID id : made)
                    if (const auto it = layout.panels.find(id); it != layout.panels.end())
                    {
                        if (it->second.internal.ownsID)
                            idManager.ReleaseStaticID(id);
                        layout.panels.erase(it);
                    }
                return false;
            }
            std::vector<ID> all;
            for (const auto& [id, panel] : layout.panels) all.push_back(id);
            if (DockNode* leaf = FirstLeaf(root.get()))
                for (const ID id : UnplacedPanels(*root, all))
                    leaf->panelIds.push_back(id);
            ReleaseDockTreeIDs(layout.root.get(), &idManager);
            layout.root = std::move(root);
            return true;
        }

        std::string StringOf(const JsonValue& object, const char* name)
        {
            const JsonValue* v = object.Find(name);
            return v && v->IsString() ? v->AsString() : std::string();
        }

        // A layout's panels' own view states, by panel key: { "NodeView": "..." }. Several
        // panels of one key go in an array, in the order they're in the tree, "" for one that
        // keeps nothing: { "Timeline": ["...", "..."] }. Null when none keeps one.
        std::optional<JsonValue> PanelStatesJson(const DockingLayout& layout)
        {
            if (!layout.root)
                return std::nullopt;
            std::vector<std::pair<std::string, std::vector<std::string>>> byKey;
            bool any = false;
            for (const ID id : PanelsInTree(*layout.root))
            {
                const auto it = layout.panels.find(id);
                if (it == layout.panels.end())
                    continue;
                const Panel& panel = it->second;
                std::string state = panel.saveState ? panel.saveState() : std::string();
                any |= !state.empty();
                const std::string key = PanelKey(panel);
                auto entry = std::find_if(byKey.begin(), byKey.end(), [&key](const auto& e) { return e.first == key; });
                if (entry == byKey.end())
                    entry = byKey.insert(byKey.end(), { key, {} });
                entry->second.push_back(std::move(state));
            }
            if (!any)
                return std::nullopt;
            JsonValue states = JsonValue::MakeObject();
            for (auto& [key, list] : byKey)
            {
                if (std::all_of(list.begin(), list.end(), [](const std::string& s) { return s.empty(); }))
                    continue;
                if (list.size() == 1)
                {
                    states.Set(key, std::move(list[0]));
                    continue;
                }
                JsonValue array = JsonValue::MakeArray();
                for (std::string& state : list)
                    array.Push(std::move(state));
                states.Set(key, std::move(array));
            }
            return states;
        }

        // Saved view states handed to the layout's panels of the same keys: the n-th saved
        // for a key to the n-th panel of that key in the tree.
        void ApplyPanelStates(DockingLayout& layout, std::span<const std::pair<std::string, std::string>> states)
        {
            if (!layout.root)
                return;
            std::vector<std::pair<std::string, size_t>> taken;   // per key, how many are handed out
            for (const ID id : PanelsInTree(*layout.root))
            {
                const auto it = layout.panels.find(id);
                if (it == layout.panels.end())
                    continue;
                Panel& panel = it->second;
                const std::string key = PanelKey(panel);
                auto count = std::find_if(taken.begin(), taken.end(), [&key](const auto& e) { return e.first == key; });
                if (count == taken.end())
                    count = taken.insert(taken.end(), { key, 0 });
                const size_t n = count->second++;
                size_t seen = 0;
                for (const auto& [savedKey, state] : states)
                    if (savedKey == key && seen++ == n)
                    {
                        if (panel.restoreState && !state.empty())
                            panel.restoreState(state);
                        break;
                    }
            }
        }

        // The saved states as pairs, a key's array as one pair each, in order.
        std::vector<std::pair<std::string, std::string>> PanelStatesOf(const JsonValue* states)
        {
            std::vector<std::pair<std::string, std::string>> out;
            if (states && states->IsObject())
                for (const auto& [key, state] : states->Members())
                {
                    if (state.IsString())
                        out.emplace_back(key, state.AsString());
                    else if (state.IsArray())
                        for (const JsonValue& one : state.Items())
                            out.emplace_back(key, one.IsString() ? one.AsString() : std::string());
                }
            return out;
        }
    }

    void PersistDocking(GUIApplication& app, Context& context, std::string key, DockingLayout& layout)
    {
        // The dock tree first: the panels' own states go to the panels it put in place.
        // Nothing usable: the app's own layout stays. A layout forgotten since keeps nothing.
        const bool known = context.persistedLayouts.contains(key);
        context.persistedLayouts[key] = &layout;
        if (known)
            return;
        auto layoutOf = [&context, key]() -> DockingLayout* {
            const auto it = context.persistedLayouts.find(key);
            return it != context.persistedLayouts.end() ? it->second : nullptr;
        };
        app.PersistJson("docking", key,
            [layoutOf] { DockingLayout* l = layoutOf(); return l ? DockTreeJson(*l).value_or(JsonValue()) : JsonValue(); },
            [&app, layoutOf](const JsonValue& tree) { if (DockingLayout* l = layoutOf()) (void)ApplyDockTree(*l, tree.Write(), app.idManager); });
        app.PersistJson("panelStates", key,
            [layoutOf] { DockingLayout* l = layoutOf(); return l ? PanelStatesJson(*l).value_or(JsonValue()) : JsonValue(); },
            [layoutOf](const JsonValue& states) { if (DockingLayout* l = layoutOf()) ApplyPanelStates(*l, PanelStatesOf(&states)); });
    }

    void PersistDocuments(GUIApplication& app, Context& context, std::string key, std::function<std::vector<DocumentWindowRef>()> windows)
    {
        // Each main window's documents: which, in what order, the active one and their dock
        // trees, with the window's place.
        auto save = [&app, listWindows = std::move(windows)]
        {
            JsonValue list = JsonValue::MakeArray();
            for (const DocumentWindowRef& window : listWindows ? listWindows() : std::vector<DocumentWindowRef>{})
            {
                if (!window.documents)
                    continue;
                JsonValue w = JsonValue::MakeObject();
                if (std::optional<JsonValue> place = app.SaveWindowPlace(window.windowID))
                    w.Set("window", std::move(*place));
                w.Set("active", window.documents->active);
                JsonValue items = JsonValue::MakeArray();
                for (const auto& document : window.documents->documents)
                {
                    JsonValue d = JsonValue::MakeObject();
                    d.Set("name", document->name);
                    d.Set("extension", document->extension);
                    d.Set("kind", document->kind);
                    if (std::optional<JsonValue> tree = DockTreeJson(document->layout))
                        d.Set("layout", std::move(*tree));
                    if (std::optional<JsonValue> states = PanelStatesJson(document->layout))
                        d.Set("panelStates", std::move(*states));
                    items.Push(std::move(d));
                }
                w.Set("documents", std::move(items));
                list.Push(std::move(w));
            }
            return list;
        };
        // Kept for the app, which makes them again (TakeSavedDocuments).
        auto restore = [&context, key](const JsonValue& saved)
        {
            if (!saved.IsArray())
                return;
            std::vector<SavedDocumentWindow> windows;
            for (const JsonValue& w : saved.Items())
            {
                if (!w.IsObject())
                    continue;
                SavedDocumentWindow window;
                if (const JsonValue* items = w.Find("documents"); items && items->IsArray())
                    for (const JsonValue& d : items->Items())
                    {
                        if (!d.IsObject() || StringOf(d, "name").empty())
                            continue;
                        const JsonValue* tree = d.Find("layout");
                        window.documents.push_back(SavedDocument{ StringOf(d, "name"), StringOf(d, "extension"), StringOf(d, "kind"),
                                                                  tree ? tree->Write() : std::string(), PanelStatesOf(d.Find("panelStates")) });
                    }
                if (window.documents.empty())
                    continue;
                const JsonValue* active = w.Find("active");
                window.active = std::clamp(active && active->IsNumber() ? int(active->AsNumber()) : 0, 0, int(window.documents.size()) - 1);
                if (std::optional<GUIApplication::WindowPlace> place = GUIApplication::ReadWindowPlace(w.Find("window")))
                {
                    window.rect    = place->rect;
                    window.mode    = place->mode;
                    window.monitor = place->monitor;
                }
                windows.push_back(std::move(window));
            }
            context.savedDocuments[key] = std::move(windows);
        };
        app.PersistJson("documents", std::move(key), std::move(save), std::move(restore));
    }

    void PersistLayoutPresets(GUIApplication& app, std::string key, LayoutPresets& presets)
    {
        // The saved ones and the file types'; the app's built-in ones stay.
        LayoutPresets* target = &presets;
        app.PersistJson("layoutPresets", std::move(key),
            [target] { Result<JsonValue> parsed = JsonValue::Parse(target->ToJson()); return parsed ? std::move(*parsed) : JsonValue(); },
            [target](const JsonValue& saved) { (void)target->FromJson(saved.Write()); });
    }

    std::string SaveDockLayout(const DockingLayout& layout)
    {
        const std::optional<JsonValue> tree = DockTreeJson(layout);
        return tree ? tree->Write() : std::string();
    }

    bool ApplyDockLayout(GUIApplication& app, Context& context, DockingLayout& layout, std::string_view tree,
                         const std::function<std::optional<ID>(std::string_view key)>& makePanel)
    {
        // Each key to a panel: the layout's own, else a new one.
        std::vector<ID> handed, made;
        std::unique_ptr<DockNode> root = ParseDockTree(tree, [&](std::string_view panelKey) {
            return PanelForKey(layout, panelKey, handed, makePanel, made);
        });
        if (!root)
        {
            for (const ID id : made)
                ClosePanel(app, context, layout, id);
            return false;
        }

        DisableAllPanels(app, context, layout);
        std::vector<ID> all;
        for (const auto& [id, panel] : layout.panels) all.push_back(id);
        for (const ID id : UnplacedPanels(*root, all))
            ClosePanel(app, context, layout, id);
        ReleaseDockTreeIDs(layout.root.get(), &app.idManager);
        layout.root = std::move(root);
        return true;
    }

    std::vector<SavedDocumentWindow> TakeSavedDocuments(Context& context, std::string_view key)
    {
        const auto it = context.savedDocuments.find(std::string(key));
        if (it == context.savedDocuments.end())
            return {};
        std::vector<SavedDocumentWindow> windows = std::move(it->second);
        context.savedDocuments.erase(it);
        return windows;
    }

    bool RestoreDocumentLayout(GUIApplication& app, Context&, Document& document, const SavedDocument& saved,
                               const std::function<std::optional<ID>(std::string_view key)>& makePanel)
    {
        if (saved.layout.empty() || !ApplyDockTree(document.layout, saved.layout, app.idManager, makePanel))
            return false;
        ApplyPanelStates(document.layout, saved.panelStates);
        return true;
    }

    void RestoreWindowPlace(GUIApplication& app, ID windowID, const SavedDocumentWindow& saved)
    {
        app.RestoreWindowPlace(windowID, GUIApplication::WindowPlace{ .rect = saved.rect, .mode = saved.mode, .monitor = saved.monitor });
    }
}
