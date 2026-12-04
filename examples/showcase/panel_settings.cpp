#include "application.h"

// The showcase's Settings pages and their registration with `showcase.settings`. The panel
// chrome lives in gui_views/controls_settings.cpp.

#include <gui_core/diagnostics/gui_logging.h>
#include <gui_core/diagnostics/gui_profiler.h>
#include <gui_core/gui_version.h>
#include <gui_views/gui_views.h>
#include <gui_docking/gui_docking.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <string_view>

namespace tachyon
{
    namespace
    {
        // Case-insensitive lexicographic less, for the Shortcuts-table column
        // sort comparators (ASCII labels / shortcut strings).
        bool CaseInsensitiveLess(std::string_view a, std::string_view b)
        {
            const size_t n = std::min(a.size(), b.size());
            for (size_t i = 0; i < n; i++)
            {
                char ca = a[i]; if (ca >= 'A' && ca <= 'Z') ca = char(ca + 32);
                char cb = b[i]; if (cb >= 'A' && cb <= 'Z') cb = char(cb + 32);
                if (ca != cb) return ca < cb;
            }
            return a.size() < b.size();
        }
    }

    // ---------------------------------------------------------------------------
    // Page registration
    // ---------------------------------------------------------------------------
    // Each panel's own pages (icons are registered by then). The first registered page becomes
    // the initial selection.
    void Application::InitSettingsPages(SettingsView& view)
    {
        SettingsView* const self = &view;
        view.settings.header = "Preferences";
        view.settings.AddPage(idManager.CreateStaticID(), "Shortcuts",  showcase.settingsShortcutsIcon,  [this, self]() { RenderSettingsShortcuts(self->shortcuts); });
        view.settings.AddPage(idManager.CreateStaticID(), "Appearance", showcase.settingsAppearanceIcon, [this, self]() { RenderSettingsAppearance(*self); });
        view.settings.AddPage(idManager.CreateStaticID(), "General",    showcase.settingsGeneralIcon,    [this]() { RenderSettingsGeneral(); });
        view.settings.AddPage(idManager.CreateStaticID(), "Advanced",   showcase.settingsAdvancedIcon,   [this]() { RenderSettingsAdvanced(); });
        view.settings.AddPage(idManager.CreateStaticID(), "About",      showcase.settingsAboutIcon,      [this]() { RenderSettingsAbout(); });
        view.settings.treeWidth = 160; // narrower than the default page list
    }

    ID Application::CreateSettingsPanel(std::unordered_map<ID, docking::Panel>& panels, std::string title)
    {
        auto view = std::make_shared<SettingsView>();
        view->ids = &idManager;
        InitSettingsPages(*view);
        const ID id = docking::CreatePanel(*this, dockingContext, panels, std::move(title), showcase.panelSettingsIcon, [this, view] { views::RenderSettingsPanel(*this, viewsContext, view->settings); });
        // The page it shows, kept with the layout.
        panels[id].saveState    = [view] { return SaveViewState(view->settings); };
        panels[id].restoreState = [view](std::string_view state) { (void)RestoreViewState(view->settings, state); };
        return id;
    }

    // ---------------------------------------------------------------------------
    // Page renderers
    // ---------------------------------------------------------------------------

    void Application::RenderSettingsAppearance(SettingsView& view)
    {
        BeginVertical(idManager.AllocateDynamicID("settingsBody"), settingsBodyStyleRef, LayoutOverride::Auto().FlexGrow(1));
        // Labels have break-after: avoid, so each stays on one row with its field.
        Text(idManager.AllocateDynamicID("settingsTitle"), "Appearance", settingsTitleStyleRef);

        // The rest scrolls under the title: the theme's variables run long.
        BeginArea(idManager.AllocateDynamicID("settingsAppearanceBody"), settingsScrollStyleRef);
        BeginLabelGroup(140);

        // The theme: Dark, Light or one of the user's own, with New, its name and Delete.
        RenderThemePicker(view.themeEditor);

        // The accent: the palette's own blue or another of the design's, in either theme.
        Label("Accent");
        std::string_view accentNames[std::size(kAccentPresets)];
        for (size_t i = 0; i < std::size(kAccentPresets); ++i)
            accentNames[i] = kAccentPresets[i].name;
        if (Dropdown(idManager.AllocateDynamicID("settingsAccentMenu"), showcase.settingsAccentIndex, accentNames))
            ApplyAccentSetting();

        // Font size: smaller, the size (back to 100% when clicked) and larger, as the node
        // view's zoom; 100% to 300% in steps of 10.
        Label("Font size");
        BeginHorizontal(idManager.AllocateDynamicID("settingsFontSize"), theme.searchRowStyleRef);
        Button("\xE2\x88\x92", [this] { SetFontScale(showcase.settingsFontScalePct - 10.0f); });
        SetTooltip("Smaller");
        Button(std::to_string(int(std::lround(showcase.settingsFontScalePct))) + "%", [this] { SetFontScale(100.0f); });
        SetTooltip("Back to 100%");
        Button("+", [this] { SetFontScale(showcase.settingsFontScalePct + 10.0f); });
        SetTooltip("Larger");
        EndHorizontal();

        // Reduced: changes of state, menus and tooltips show at once instead of fading or sliding.
        Label("Animations");
        SetTooltip("How changes of state, menus and tooltips animate. Reduced shows them at once.");
        static constexpr std::string_view motionNames[] = { "Use system preferences", "Reduced", "Full" };
        if (Dropdown(idManager.AllocateDynamicID("settingsMotionMenu"), showcase.settingsMotionIndex, motionNames))
            ApplyMotionSetting();

        EndLabelGroup();

        // The theme's colors and sizes; a change to Dark or Light goes into a copy of it.
        RenderThemeEditor(view.themeEditor);
        EndArea();
        EndVertical();
    }

    void Application::RenderSettingsGeneral()
    {
        BeginVertical(idManager.AllocateDynamicID("settingsBody"), settingsBodyStyleRef, LayoutOverride::Auto().FlexGrow(1));
        Text(idManager.AllocateDynamicID("settingsTitle"), "General", settingsTitleStyleRef);
        BeginLabelGroup(140);

        // Empty isn't accepted: the field shows it until a name is typed.
        Label("User name");
        const bool noName = showcase.settingsUserName.empty();
        if (noName) BeginInvalid();
        Field(showcase.settingsUserName, TextEditBehavior::None);
        if (noName) EndInvalid();

        // Over the node view, the curve and timeline editors and plots. The middle button (or
        // Alt + left) drags the view and a pinch zooms either way.
        Label("Mouse wheel");
        SetTooltip("Over the node view, curves, timelines and plots. Ctrl+wheel zooms when the wheel scrolls.");
        static constexpr std::string_view wheelNames[] = { "Zooms", "Scrolls" };
        if (Dropdown(idManager.AllocateDynamicID("settingsWheelMenu"), showcase.settingsWheelIndex, wheelNames))
            ApplyWheelSetting();

        // A RedrawMode, in its order: how often the windows are drawn.
        Label("Redraw");
        SetTooltip("Only when needed sleeps while nothing changes. Every frame keeps drawing, as a game does.");
        static constexpr std::string_view redrawNames[] = { "Every frame", "When something changed", "Only when needed" };
        if (Dropdown(idManager.AllocateDynamicID("settingsRedrawMenu"), showcase.settingsRedrawIndex, redrawNames))
            ApplyRedrawSetting();

        Label("Autosave");
        Switch(showcase.settingsAutosave, showcase.settingsAutosave ? "On" : "Off");

        Label("Max undo levels");
        Field(showcase.settingsMaxUndo, TextEditBehavior::None);

        EndLabelGroup();
        EndVertical();
    }

    void Application::RenderSettingsAdvanced()
    {
        BeginVertical(idManager.AllocateDynamicID("settingsBody"), settingsBodyStyleRef, LayoutOverride::Auto().FlexGrow(1));
        Text(idManager.AllocateDynamicID("settingsTitle"), "Advanced", settingsTitleStyleRef);
        BeginLabelGroup(140);

        // What the Profiler panel shows: the frames' scopes, timed.
        Label("Frame timings");
        SetTooltip("Time each frame's scopes, for the Profiler. Costs a little time per frame.");
        const bool profiling = Diagnostics::IsProfilingEnabled();
        Switch(profiling, profiling ? "Recording" : "Off", [](bool on) { Diagnostics::SetProfilingEnabled(on); });

        // The log's own console output; the Log panel keeps every line either way.
        Label("Log to console");
        SetTooltip("Also write each log line to stdout and the debugger's output.");
        Switch(showcase.settingsLogToConsole, showcase.settingsLogToConsole ? "On" : "Off",
               [this](bool on) { showcase.settingsLogToConsole = on; Diagnostics::SetLogConsoleOutput(on); });

        Label("GPU");
        Text(idManager.AllocateDynamicID("settingsGpu"), graphicsContext ? graphicsContext->GetDeviceName() : std::string_view{});

        EndLabelGroup();
        EndVertical();
    }

    void Application::RenderSettingsAbout()
    {
        BeginVertical(idManager.AllocateDynamicID("settingsBody"), settingsBodyStyleRef, LayoutOverride::Auto().FlexGrow(1));
        Text(idManager.AllocateDynamicID("settingsTitle"), "About", settingsTitleStyleRef);
        BeginLabelGroup(140);
        Label("Application");
        Text(idManager.AllocateDynamicID("settingsAboutName"), "TachyonUI showcase");
        Label("Version");
        Text(idManager.AllocateDynamicID("settingsAboutVersion"), TACHYON_VERSION_STRING);
        Label("Renderer");
        Text(idManager.AllocateDynamicID("settingsAboutRenderer"), std::format("{}, SDL3", GraphicsAPIName(graphicsContext->GetAPI())));
        EndLabelGroup();
        EndVertical();
    }

    void Application::RenderSettingsShortcuts(SettingsView::Shortcuts& page)
    {
        // Layout: the head (title, Reset to defaults, search), then category tree | sizer |
        // shortcuts table, as wide as the page.
        BeginVertical(idManager.AllocateDynamicID("shortcutHead"), settingsHeadStyleRef, LayoutOverride::Auto().NoShrink());
        BeginHorizontal(idManager.AllocateDynamicID("shortcutTitleRow"), settingsTitleRowStyleRef);
        Text(idManager.AllocateDynamicID("settingsTitle"), "Shortcuts", settingsTitleStyleRef, LayoutOverride::Auto().FlexGrow(1));
        Button(idManager.AllocateDynamicID("shortcutReset"), "Reset to defaults",
               [this, &page] {
                   commandManager.ResetShortcuts();
                   page.filterMask = 0;   // the shortcuts changed: filter and sort again
               }, LayoutOverride{}.NoGrow().NoShrink());
        SetTooltip("Give every command its own shortcut back");
        EndHorizontal();

        const auto& entries      = commandManager.GetCommands();
        const uint32_t modeCount = commandManager.GetModeCount();

        // The dynamic-ID counter makes repeated calls with one hint unique and
        // stable frame to frame.
        const tachyon::ID allCatID = idManager.AllocateDynamicID("shortcutCat_All");
        tachyon::ID catIDs[32];
        const uint32_t cappedCount = modeCount <= 32 ? modeCount : 32;
        for (uint32_t m = 0; m < cappedCount; m++)
            catIDs[m] = idManager.AllocateDynamicID("shortcutCat");

        auto& selection = page.catSelection;

        // Own row so a child's `break-after: avoid` can't mark the outer column
        // keep-with-next, which disables its flex-grow and collapses the split.
        BeginHorizontal(idManager.AllocateDynamicID("shortcutSearchRow"),
                        theme.searchRowStyleRef,
                        tachyon::LayoutOverride::Auto().NoShrink());
        if (SearchField(page.search, { showcase.findIcon, "Search commands or shortcuts" },
                        TextEditBehavior::ContinuousUpdate,
                        tachyon::LayoutOverride{}.FlexGrow(1)))
        {
            page.searchLower.clear();
            page.searchLower.reserve(page.search.size());
            for (char c : page.search)
                page.searchLower += (c >= 'A' && c <= 'Z') ? char(c + 32) : c;
        }
        EndHorizontal();
        EndVertical();   // shortcutHead

        const std::string& query = page.searchLower;
        auto matchesSearch = [&](std::string_view desc) -> bool
        {
            if (query.empty()) return true;
            if (query.size() > desc.size()) return false;
            for (size_t i = 0; i + query.size() <= desc.size(); i++)
            {
                bool ok = true;
                for (size_t j = 0; j < query.size(); j++)
                {
                    char a = desc[i + j]; if (a >= 'A' && a <= 'Z') a = char(a + 32);
                    if (a != query[j]) { ok = false; break; }
                }
                if (ok) return true;
            }
            return false;
        };

        // The split has flex-basis 0, bounding it to the page height so the table scrolls
        // (the outer split in controls_settings.cpp is bounded too).
        BeginHorizontal(idManager.AllocateDynamicID("shortcutSplit"),
                        settingsSplitStyleRef,
                        tachyon::LayoutOverride::Auto().FlexGrow(1));

        // Row IDs are the static category IDs, so the sync below can map
        // sub-range row IDs to and from `selection`.
        auto& catRows       = page.catRows;
        auto& catVisibleIdx = page.catVisibleIdx;
        auto& catTableState = page.catTableState;
        auto& catInternal   = page.catInternalMulti;
        catTableState.multiSelect = &catInternal;

        catRows.clear();
        catRows.reserve(1 + cappedCount);
        {
            views::TreeViewRow r{};
            r.id   = allCatID;
            r.name = "All";
            r.icon = tachyon::IconID::Invalid;
            catRows.push_back(std::move(r));
        }
        for (uint32_t m = 0; m < cappedCount; m++)
        {
            views::TreeViewRow r{};
            r.id   = catIDs[m];
            r.name = commandManager.GetModeName(tachyon::CommandMode(m));
            r.icon = tachyon::IconID::Invalid;
            catRows.push_back(std::move(r));
        }
        views::RebuildTreeViewIndex(catRows);

        // Reverse sync (catInternal -> selection) must run before the forward
        // sync: clicks only mutate catInternal, and the forward sync would
        // clobber them.
        selection.selectedIDs.clear();
        for (const tachyon::ID& subRangeID : catInternal.selectedIDs)
        {
            if (subRangeID.GetMode() != tachyon::IDMode::SubRange) continue;
            const int visIdx = static_cast<int>(subRangeID.value.subRangeParts.index);
            if (visIdx < 0 || visIdx >= int(catVisibleIdx.size())) continue;
            const int flatIdx = catVisibleIdx[visIdx];
            if (flatIdx < 0 || flatIdx >= int(catRows.size())) continue;
            selection.selectedIDs.insert(catRows[flatIdx].id);
        }
        // An empty selection would list nothing; fall back to "All".
        if (selection.selectedIDs.empty())
            selection.selectedIDs.insert(allCatID);

        // Forward sync (selection -> catInternal). Row IDs exist once the table
        // has run once.
        if (catTableState.RowIDInRange(0) != tachyon::ID::Invalid())
        {
            catInternal.selectedIDs.clear();
            for (size_t i = 0; i < catRows.size(); ++i)
            {
                if (selection.selectedIDs.count(catRows[i].id))
                {
                    catInternal.selectedIDs.insert(catTableState.RowIDInRange(static_cast<int>(i)));
                }
            }
        }

        const bool allSelected = selection.selectedIDs.count(allCatID) > 0;

        views::VirtualTreeView(*this, viewsContext, idManager.AllocateDynamicID("shortcutCatTree"),
                        catRows, catVisibleIdx, catTableState,
                        shortcutCategoryStyleRef,
                        tachyon::LayoutOverride::Auto().FixedWidth(CssPx(page.categoryWidth)).NoGrow(),
                        "Category");

        {
            tachyon::ID sizerID = idManager.AllocateDynamicID("shortcutSizer");
            tachyon::Element sizer{};
            sizer.id       = sizerID;
            sizer.styleRef = views::GetStyles(*this, viewsContext).settingsSizerStyleRef;
            sizer.state    = guiStateManager.GetCurrentState(sizerID);
            sizer.eventHandler = tachyon::MakeHorizontalSizerHandler(
                guiStateManager, elementStorage, page.categoryWidth, 100, 400, nullptr, nullptr, false, styleManager.GetUIScale());
            auto sRes = elementStorage.Add(std::move(sizer), tachyon::LayoutOverride::FixedWidth(4));
            VERIFY(sRes.status);
            VERIFY(windowRegistry.Add(sRes.ref));
        }

        // flex-fill-row (flex-basis:0) bounds the table to the pane height so its
        // body scrolls instead of overflowing.
        BeginHorizontal(idManager.AllocateDynamicID("shortcutGridCol"),
                        theme.flexFillRowStyleRef,
                        tachyon::LayoutOverride::Auto().FlexGrow(1));

        // The Context column only shows when more than one mode is selected.
        uint32_t selectedModes = allSelected ? modeCount : 0;
        if (!allSelected)
            for (uint32_t m = 0; m < cappedCount; m++)
                if (selection.selectedIDs.count(catIDs[m])) selectedModes++;
        const bool showCategoryCol = selectedModes > 1;

        // The filtered rows are rebuilt only when the fingerprint (selected-mode
        // mask + query) changes; the table caches its sort order too.
        uint64_t filterMask = 0;
        if (allSelected) filterMask = ~uint64_t(0);
        else for (uint32_t m = 0; m < cappedCount; m++)
            if (selection.selectedIDs.count(catIDs[m])) filterMask |= (uint64_t(1) << m);

        // visRows and the columns live on showcase state: they're read during input
        // dispatch, after this function returns.
        auto& visRows = page.visRows;
        if (filterMask != page.filterMask
            || query != page.filterQuery)
        {
            page.filterMask  = filterMask;
            page.filterQuery = query;
            visRows.clear();
            for (uint32_t mode = 0; mode < cappedCount; mode++)
            {
                if (!allSelected && selection.selectedIDs.count(catIDs[mode]) == 0)
                    continue;
                for (const CommandID id : commandManager.GetCommandsForMode(tachyon::CommandMode(mode)))
                {
                    const uint32_t i = uint32_t(CommandManager::IndexOf(id));
                    const auto& e = entries[i];
                    std::string_view desc = e.description.empty()
                        ? std::string_view("(no description)")
                        : std::string_view(e.description);
                    // The query matches the command or its shortcut ("ctrl c").
                    if (!matchesSearch(desc) && !(e.HasShortcut() && matchesSearch(e.displayString))) continue;
                    visRows.push_back({ mode, i });
                }
            }
            // Filtered set changed -> the table's cached sort permutation is stale.
            page.tableState.InvalidateRowOrder();
        }

        static const std::string rebindPrompt = "Press a key... (Esc to cancel)";

        // Column template, built once. Comparators take visRows indices; the
        // lambdas capture only `this` and read visRows fresh each frame.
        auto& cols = page.columns;
        if (cols.empty())
        {
            cols.resize(4);

            // Command - optional per-command icon shown inline before the name. It takes the
            // width the other columns leave.
            cols[0].column = { .header = "Command", .initialWidth = 180, .minWidth = 80, .maxWidth = 600,
                               .sizing = views::ColumnSizing::Stretch };
            cols[0].sortAscending = [this, &page](int a, int b) {
                const auto& vr   = page.visRows;
                const auto& cmds = commandManager.GetCommands();
                auto desc = [&](int r) -> std::string_view {
                    const auto& e = cmds[vr[r].entryIdx];
                    return e.description.empty() ? std::string_view("(no description)")
                                                 : std::string_view(e.description);
                };
                return CaseInsensitiveLess(desc(a), desc(b));
            };
            cols[0].generateCell = [this, &page](int rowIdx) {
                auto& vr = page.visRows;
                if (rowIdx < 0 || rowIdx >= int(vr.size())) return;
                const auto& e = commandManager.GetCommands()[vr[rowIdx].entryIdx];
                // Copy the label into the cell lambda - Cell may defer it for
                // record/replay. Commands without an icon use the indented
                // style so their labels line up with the icon'd ones.
                std::string label = e.description.empty() ? "(no description)" : e.description;
                const tachyon::IconID icon = e.icon;
                const tachyon::StyleRef labelStyle = (icon != tachyon::IconID::Invalid)
                    ? theme.iconLabelStyleRef : theme.iconLabelNoIconStyleRef;
                views::Cell(*this, viewsContext, [this, icon, labelStyle, label = std::move(label)]() {
                    const tachyon::ID id = idManager.AllocateDynamicID();
                    tachyon::Element el{};
                    el.id       = id;
                    el.flags    = tachyon::ElementFlags::NoInput;
                    el.state    = guiStateManager.GetCurrentState(id);
                    el.styleRef = labelStyle;
                    el.textID   = textSystem->RegisterText(id, icon, label, el.styleRef, el.state);
                    auto res = elementStorage.Add(std::move(el), tachyon::LayoutOverride::Auto());
                    VERIFY(res.status);
                    VERIFY(windowRegistry.Add(res.ref));
                });
            };

            // Context - the edit mode the command belongs to.
            cols[1].column = { .header = "Context", .initialWidth = 110, .minWidth = 60, .maxWidth = 400 };
            cols[1].sortAscending = [this, &page](int a, int b) {
                const auto& vr = page.visRows;
                return CaseInsensitiveLess(
                    commandManager.GetModeName(tachyon::CommandMode(vr[a].mode)),
                    commandManager.GetModeName(tachyon::CommandMode(vr[b].mode)));
            };
            cols[1].generateCell = [this, &page](int rowIdx) {
                auto& vr = page.visRows;
                if (rowIdx < 0 || rowIdx >= int(vr.size())) return;
                views::Cell(*this, viewsContext, commandManager.GetModeName(tachyon::CommandMode(vr[rowIdx].mode)));
            };

            // Shortcut - the bound keys as keycaps; a click rebinds them.
            cols[2].column = { .header = "Shortcut", .initialWidth = 160, .minWidth = 80, .maxWidth = 400 };
            cols[2].sortAscending = [this, &page](int a, int b) {
                const auto& vr   = page.visRows;
                const auto& cmds = commandManager.GetCommands();
                return CaseInsensitiveLess(cmds[vr[a].entryIdx].displayString,
                                           cmds[vr[b].entryIdx].displayString);
            };
            cols[2].generateCell = [this, &page](int rowIdx) {
                auto& vr = page.visRows;
                if (rowIdx < 0 || rowIdx >= int(vr.size())) return;
                const uint32_t i = vr[rowIdx].entryIdx;
                // A click starts a rebind, or cancels the one in progress; while one is, the
                // cell asks for the keys.
                views::Cell(*this, viewsContext, [this, i]() {
                    auto toggleRebind = [this, i]() {
                        if (commandManager.RebindTarget() == CommandManager::IDAt(i))
                            commandManager.CancelRebind();
                        else
                            commandManager.BeginRebind(CommandManager::IDAt(i));
                    };
                    const tachyon::ID buttonID = idManager.AllocateDynamicID("shortcutBtn");
                    if (commandManager.RebindTarget() == CommandManager::IDAt(i))
                        Button(buttonID, rebindPrompt, toggleRebind, theme.flatButtonStyleRef);
                    else
                        ShortcutButton(buttonID, commandManager.GetCommands()[i], toggleRebind);
                });
            };

            // Type - how the shortcut fires: an instant action (one callback on
            // press) or a held begin/end action (RegisterHeldCommand).
            cols[3].column = { .header = "Type", .initialWidth = 80, .minWidth = 56, .maxWidth = 200 };
            cols[3].sortAscending = [this, &page](int a, int b) {
                const auto& vr   = page.visRows;
                const auto& cmds = commandManager.GetCommands();
                return CaseInsensitiveLess(cmds[vr[a].entryIdx].IsHeld() ? "Hold" : "Instant",
                                           cmds[vr[b].entryIdx].IsHeld() ? "Hold" : "Instant");
            };
            cols[3].generateCell = [this, &page](int rowIdx) {
                auto& vr = page.visRows;
                if (rowIdx < 0 || rowIdx >= int(vr.size())) return;
                views::Cell(*this, viewsContext, commandManager.GetCommands()[vr[rowIdx].entryIdx].IsHeld() ? "Hold" : "Instant");
            };
        }

        // Active columns, in a persisted vector so the sizer double-click's
        // internal.maxContentWidth pointer outlives the frame.
        auto& active = page.activeColumns;
        active.clear();
        active.push_back(cols[0]);                       // Command
        active.push_back(cols[2]);                       // Shortcut
        if (showCategoryCol) active.push_back(cols[1]);  // Context (multi-category only)
        active.push_back(cols[3]);                       // Type

        // Toggling the Context column changes the column count and shifts what
        // each index means, so on the transition we drop persisted widths and
        // reset the sort to keep both aligned with the new column layout.
        const size_t colCount = active.size();
        if (page.tableState.columnWidths.size() != colCount)
        {
            page.tableState.columnWidths.clear();
            page.tableState.sortColumn = -1;
            page.tableState.InvalidateRowOrder();
        }

        page.tableState.cellStyle = shortcutCellStyleRef;
        views::VirtualTable(*this, viewsContext, idManager.AllocateDynamicID("shortcutTable"),
                     page.tableState,
                     std::span<views::VirtualTableColumn>(active.data(), colCount),
                     int(visRows.size()),
                     /*rowHeight*/0,
                     shortcutTableStyleRef,   // bound to the pane; columns scroll instead of growing the table
                     tachyon::LayoutOverride{}.FlexGrow(1));

        EndHorizontal();  // shortcutGridCol
        EndHorizontal();  // shortcutSplit
    }

}