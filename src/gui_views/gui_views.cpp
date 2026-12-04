#include <gui_views/gui_views.h>
#include <gui_views/controls_table_internal.h>

#include <gui_core/gui_json.h>
#include <gui_core/text/gui_text_system.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace tachyon::views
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
        tableStyleRef = theme.GetStyle("table");
        tableFillStyleRef = theme.GetStyle("table-fill");
        tableHeaderSectionStyleRef = theme.GetStyle("table-header-section");
        tableBodiesRowStyleRef = theme.GetStyle("table-bodies-row");
        tableScrollableBodyStyleRef = theme.GetStyle("table-scrollable-body");
        tableFitContentBodyStyleRef = theme.GetStyle("table-fit-content-body");
        tableRowStyleRef = theme.GetStyle("table-row");
        tableRowAltStyleRef = theme.GetStyle("table-row-alt");
        tableRowBarStyleRef = theme.GetStyle("table-row-bar");
        listRowStyleRef = theme.GetStyle("list-row");
        treeTableCellRowModeStyleRef = theme.GetStyle("tree-table-cell-row-mode");
        treeTableArrowGlyphStyleRef = theme.GetStyle("tree-table-arrow-glyph");
        treeTableTextEditStyleRef = theme.GetStyle("tree-table-text-edit");
        tableHeaderStyleRef = theme.GetStyle("table-header");
        tableHeaderLockedStyleRef = theme.GetStyle("table-header-locked");
        tableHeaderEndStyleRef = theme.GetStyle("table-header-end");
        tableHeaderLockedEndStyleRef = theme.GetStyle("table-header-locked-end");
        tableSizerStyleRef = theme.GetStyle("table-sizer");
        tableSeparatorStyleRef = theme.GetStyle("table-separator");
        tableCellStyleRef = theme.GetStyle("table-cell");
        tableCellNumberStyleRef = theme.GetStyle("table-cell-number");
        tableCellCompactStyleRef = theme.GetStyle("table-cell-compact");
        treeTableCellStyleRef = theme.GetStyle("tree-table-cell");
        treeTableIndentStyleRef = theme.GetStyle("tree-table-indent");
        treeTableArrowStyleRef = theme.GetStyle("tree-table-arrow");
        treeTableIconStyleRef = theme.GetStyle("tree-table-icon");
        treeTableTextStyleRef = theme.GetStyle("tree-table-text");
        listViewStyleRef = theme.GetStyle("list-view");
        listItemStyleRef = theme.GetStyle("list-item");
        listItemRowStyleRef = theme.GetStyle("list-item-row");
        listItemBodyStyleRef = theme.GetStyle("list-item-body");
        treeViewStyleRef = theme.GetStyle("tree-view");
        gridViewStyleRef = theme.GetStyle("grid-view");
        gridViewItemStyleRef = theme.GetStyle("grid-view-item");
        gridViewScrollStyleRef = theme.GetStyle("grid-view-scroll");
        gridViewRowStyleRef = theme.GetStyle("grid-view-row");
        gridViewRenameItemStyleRef = theme.GetStyle("grid-view-rename-item");
        gridViewRenameListItemStyleRef = theme.GetStyle("grid-view-rename-list-item");
        gridViewRenameIconStyleRef = theme.GetStyle("grid-view-rename-icon");
        gridViewRenameEditStyleRef = theme.GetStyle("grid-view-rename-edit");
        settingsPageSelectionRef = theme.GetStyle("settings-page-selection");
        settingsPageStyleRef = theme.GetStyle("settings-page");
        settingsSizerStyleRef = theme.GetStyle("settings-sizer");
        sortArrowUpIcon = RegisterIcon(textSystem, "sort-arrow-up",   R"(<path d="m18 15-6-6-6 6"/>)");
        sortArrowDownIcon = RegisterIcon(textSystem, "sort-arrow-down", R"(<path d="m6 9 6 6 6-6"/>)");
        treeGuideLineStyle = theme.VariableColor(styleManager, "--tree-guide", color4f{ 0.5f, 0.5f, 0.5f, 1.0f });
        if (!textSystem)
            return;

        // Rows: "Mg" (ascender + descender) in both cell styles, the larger, so a table that
        // mixes them has one row height. Real metrics: VirtualTable's spacer math uses it as
        // is, and an estimate makes the largest scroll keep changing.
        auto measure = [&](StyleRef style) -> int32_t {
            const TextID probeID = textSystem->RegisterText(ID::Invalid(), "Mg", style, ElementState::None);
            int32_t h = textSystem->GetTextMeasurement(probeID).minHeight;
            if (const LayoutStyle* ls = styleManager.GetLayoutStyle(style.layoutStyleIndex))
                h += ls->padding.Vertical() + ls->borderWidths.Vertical();
            return std::max<int32_t>(1, h);
        };
        tableRowHeight = std::max(measure(tableCellStyleRef), measure(treeTableCellStyleRef));

        // Tree-table cells: the stylesheet has them; a missing value falls back to the text's
        // line height, so it still follows the font.
        const TextID  probeID    = textSystem->RegisterText(ID::Invalid(), "Mg", treeTableTextStyleRef, ElementState::None);
        const int32_t lineHeight = std::max<int32_t>(1, textSystem->GetTextMeasurement(probeID).minHeight);
        auto cssWidth = [&](StyleRef s) -> int32_t {
            const LayoutStyle* ls = styleManager.GetLayoutStyle(s.layoutStyleIndex);
            return (ls && ls->layoutData.width != LayoutData::kAutoSize) ? ls->layoutData.width : lineHeight;
        };
        auto cssIconSize = [&](StyleRef s, int32_t fallback) -> int32_t {
            const LayoutStyle* ls = styleManager.GetLayoutStyle(s.layoutStyleIndex);
            return (ls && ls->iconSize > 0) ? static_cast<int32_t>(ls->iconSize) : fallback;
        };
        treeTableIndent         = cssWidth(treeTableIndentStyleRef);
        treeTableExpanderWidth  = cssWidth(treeTableArrowStyleRef);
        treeTableIconSize       = cssIconSize(treeTableIconStyleRef, lineHeight);
        treeTableArrowGlyphSize = cssIconSize(treeTableArrowGlyphStyleRef, treeTableIconSize);
    }

    Context& Prepare(GUIApplication& app, Context& context)
    {
        // The first view of a frame: the maps the last frame's handlers read start again.
        if (context.frameEnded)
        {
            context.frameEnded = false;
            context.listItemIndexByID.clear();
            context.gridItemRenameByID.clear();
        }
        if (context.stylesGeneration != app.StylesGeneration())
        {
            context.styles.Load(app);
            context.stylesGeneration = app.StylesGeneration();
        }
        return context;
    }

    const Styles& GetStyles(GUIApplication& app, Context& context) { return Prepare(app, context).styles; }

    void EndGUI(GUIApplication& app, Context& context)
    {
        (void)app;
        if (context.tableEmit.has_value() || !context.outerTableEmits.empty())
        {
            GUIApplication::ReportMisuse("views: unbalanced BeginTable/EndTable at end of frame (closed)");
            context.tableEmit.reset();
            context.outerTableEmits.clear();
        }
        if (context.treeState.containerID != ID::Invalid())
        {
            GUIApplication::ReportMisuse("views: unbalanced BeginListView/EndListView at end of frame (closed)");
            context.treeState = {};
        }
        if (context.gridViewState.containerID != ID::Invalid())
        {
            GUIApplication::ReportMisuse("views: unbalanced BeginGridView/EndGridView at end of frame (closed)");
            context.gridViewState = {};
        }
        context.frameEnded = true;
    }

    void PersistTable(GUIApplication& app, std::string key, TableState& state, std::span<VirtualTableColumn> columns)
    {
        TableState* table = &state;
        // Each column by its header, with its width.
        auto save = [table, columns]
        {
            JsonValue saved = JsonValue::MakeArray();
            for (size_t i = 0; i < columns.size(); ++i)
            {
                const TableColumn& column = columns[i].column;
                const int32_t width = i < table->columnWidths.size() ? table->columnWidths[i] : column.initialWidth.value;
                JsonValue c = JsonValue::MakeObject();
                c.Set("column", std::string(column.header));
                c.Set("width", width);
                saved.Push(std::move(c));
            }
            return saved;
        };
        // The columns in their saved order (new ones after), with their saved widths.
        auto restore = [table, columns](const JsonValue& saved)
        {
            if (!saved.IsArray())
                return;
            const size_t count = columns.size();
            std::vector<size_t> order;
            std::vector<int32_t> widths;
            std::vector<bool> taken(count, false);
            for (const JsonValue& c : saved.Items())
            {
                const std::string& header = c.Find("column") ? c.Find("column")->AsString() : std::string();
                for (size_t i = 0; i < count; ++i)
                    if (!taken[i] && columns[i].column.header == header)
                    {
                        taken[i] = true;
                        order.push_back(i);
                        const TableColumn& col = columns[i].column;
                        const double w = c.Find("width") ? c.Find("width")->AsNumber(col.initialWidth.value) : col.initialWidth.value;
                        widths.push_back(std::clamp(int32_t(std::lround(w)), col.minWidth.value, col.maxWidth.value));
                        break;
                    }
            }
            for (size_t i = 0; i < count; ++i)
                if (!taken[i]) { order.push_back(i); widths.push_back(columns[i].column.initialWidth.value); }

            std::vector<VirtualTableColumn> reordered;
            reordered.reserve(count);
            for (const size_t i : order) reordered.push_back(std::move(columns[i]));
            std::move(reordered.begin(), reordered.end(), columns.begin());
            if (table->sortColumn >= 0 && size_t(table->sortColumn) < count)
                table->sortColumn = int(std::find(order.begin(), order.end(), size_t(table->sortColumn)) - order.begin());
            table->columnWidths = std::move(widths);
        };
        app.PersistJson("tables", std::move(key), std::move(save), std::move(restore));
    }

    std::string SaveViewState(const SettingsPanelState& settings)
    {
        for (const SettingsPanelState::Page& page : settings.pages)
            if (page.id == settings.selectedID)
            {
                JsonValue state = JsonValue::MakeObject();
                state.Set("page", page.name);
                return state.Write();
            }
        return {};
    }

    bool RestoreViewState(SettingsPanelState& settings, std::string_view state)
    {
        const std::optional<JsonValue> object = ParseJsonObject(state);
        const JsonValue* name = object ? object->Find("page") : nullptr;
        if (!name || !name->IsString())
            return false;
        for (const SettingsPanelState::Page& page : settings.pages)
            if (page.name == name->AsString())
            {
                settings.selectedID = page.id;
                return true;
            }
        return false;
    }
}
