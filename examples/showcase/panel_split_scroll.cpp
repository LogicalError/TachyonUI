#include "application.h"
#include <gui_views/gui_views.h>
#include <gui_docking/gui_docking.h>

#include <algorithm>
#include <cstdio>
#include <vector>

//
// Demo panel for multi-section tables.
//
// Consecutive columns sharing a `sectionId` form a section. Each section gets
// its own H scrollbar when squeezed; Y scroll is shared across sections.
//
//   [ # ][ Type ] | [ Name ][ Hex ][ Multiple ] | [ Tag ][ Status ]
//   <- section 0 ->  <-- section 1 -->            <- section 2 ->
//
// What to check:
//   - Sections 0 and 2 are FitContent (frozen): pinned to their column widths,
//     no H scrollbar.
//   - Section 1 scrolls horizontally when squeezed.
//   - Column drag-reorder stays within its section.
//   - "Tag" is Stretch, so its trailing boundary is a separator, not a sizer.
//

namespace tachyon
{
    // A FrozenTable panel's own: its sort, widths, selection and column order.
    struct FrozenTablePanel
    {
        views::TableState                      state;
        std::vector<views::VirtualTableColumn> columns;
    };

    ID Application::CreateFrozenTablePanel(std::unordered_map<ID, docking::Panel>& panels, std::string title)
    {
        auto panel = std::make_shared<FrozenTablePanel>();
        panel->columns =
        {
            // ---- Section 0 (2 columns, fit-content - no H scrollbar) ----
            {
                .column = { .header = "#",     .initialWidth =  60, .minWidth = 40, .maxWidth = 160, .locked = true },
                .generateCell = [this](int r) { char b[16]; std::snprintf(b, sizeof(b), "%d", r); views::Cell(*this, viewsContext, b); },
                .sectionId = 0,
                .sectionSizing = views::SectionSizing::FitContent
            },
            {
                .column = { .header = "Type",  .initialWidth =  80, .minWidth = 40, .maxWidth = 200, .locked = true },
                .generateCell = [this](int r){ static const char* kT[]={"int","f32","str","bool"}; views::Cell(*this, viewsContext, kT[r & 3]); },
                .sectionId = 0
            },
            // ---- Section 1 (3 columns) ----------------------------------
            {
                .column = { .header = "Name",     .initialWidth = 160, .minWidth = 60, .maxWidth = 400 },
                .generateCell = [this](int r) { char b[32]; std::snprintf(b, sizeof(b), "Row %05d", r); views::Cell(*this, viewsContext, b); },
                .sectionId = 1
            },
            {
                .column = { .header = "Hex", .initialWidth = 120, .minWidth = 60, .maxWidth = 200 },
                .generateCell = [this](int r) { char b[16]; std::snprintf(b, sizeof(b), "0x%06X", r); views::Cell(*this, viewsContext, b); },
                .sectionId = 1
            },
            {
                .column = { .header = "Multiple", .initialWidth = 140, .minWidth = 60, .maxWidth = 400 },
                .generateCell = [this](int r){ char b[40]; std::snprintf(b, sizeof(b), "%d x 7 = %d", r, r * 7); views::Cell(*this, viewsContext, b); },
                .sectionId = 1
            },
            // ---- Section 2 (2 columns) ----------------------------------
            // Tag is Stretch - its trailing boundary becomes a 1px
            // separator (Stretch columns stop sizers).
            {
                .column = { .header = "Tag",    .initialWidth = 60, .minWidth = 40, .maxWidth = 200, .locked = true, .sizing = views::ColumnSizing::Stretch },
                .generateCell = [this](int r) { static const char* kG[] = { "A","B","C" }; views::Cell(*this, viewsContext, kG[r % 3]); },
                .sectionId = 2,
                .sectionSizing = views::SectionSizing::FitContent
            },
            {
                .column = { .header = "Status", .initialWidth =  80, .minWidth = 60, .maxWidth = 200, .locked = true },
                .generateCell = [this](int r){ views::Cell(*this, viewsContext, (r % 7 == 0) ? "ALERT" : "ok"); },
                .sectionId = 2
            }
        };

        // Drag-to-reorder rotates the panel's columns; the table moves the
        // persisted widths itself.
        panel->state.onReorderColumns = [columns = &panel->columns](int from, int to)
        {
            if (from == to) return;
            if (from < to) std::rotate(columns->begin() + from, columns->begin() + from + 1, columns->begin() + to + 1);
            else           std::rotate(columns->begin() + to, columns->begin() + from, columns->begin() + from + 1);
        };
        return docking::CreatePanel(*this, dockingContext, panels, std::move(title), showcase.panelMiscIcon, [this, panel] { RenderSplitScrollPanel(*panel); });
    }

    void Application::RenderSplitScrollPanel(FrozenTablePanel& panel)
    {
        constexpr int kTotalRows = 50000;
        views::TableState& tableStyle = panel.state;
        std::span<views::VirtualTableColumn> columnSpan(panel.columns.data(), panel.columns.size());

        SelectionModeSwitch(tableStyle.selectionMode);
        
        // flex-fill-row + table-fill (flex-basis:0) bound the table to the
        // panel, so its middle section scrolls inside it and the section's
        // H scrollbar stays in view.
        BeginHorizontal(idManager.AllocateDynamicID("splitScrollFill"),
                        theme.flexFillRowStyleRef,
                        LayoutOverride::Auto().FlexGrow(1));
        views::VirtualTable(*this, viewsContext, idManager.AllocateDynamicID("multiSectionTable"),
                     tableStyle,
                     columnSpan, kTotalRows, 0, views::GetStyles(*this, viewsContext).tableFillStyleRef);
        EndHorizontal();
    }
}
