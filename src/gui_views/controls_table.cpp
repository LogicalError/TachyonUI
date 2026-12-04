#include <gui_views/gui_views.h>
// Public table API: BeginTable/EndTable + BeginRow/EndRow. Thin recording
// shell - the real work happens when EndTable hands the recorded cells to
// VirtualTable (controls_table_virtual.cpp).
//
// Cell record-builders live in controls_table_cells.cpp; event-handler
// builders in controls_table_handlers.cpp; shared helpers in
// controls_table_internal.h.

#include <gui_views/controls_table_internal.h>

#include <algorithm>
#include <span>

namespace tachyon::views
{
    using namespace tachyon::views::TableInternal;

    // BeginTable opens a recording. Cell(app, context)/TreeCell(app, context) push records onto
    // context.tableEmit->columnCells; EndTable hands the populated optional to
    // VirtualTable, which drains them per row.
    bool BeginTable(GUIApplication&, Context& context, ID id, VirtualTableColumn* columns, size_t columnCount,
                    TableState& state, StyleRef style,
                    LayoutOverride&& constraints)
    {
        context.outerTableEmits.push_back(std::move(context.tableEmit));
        context.tableEmit.emplace();
        context.tableEmit->containerID = id;
        context.tableEmit->columns     = columns;
        context.tableEmit->columnCount = columnCount;
        context.tableEmit->userState   = &state;
        context.tableEmit->style       = style;
        context.tableEmit->constraints = std::move(constraints);
        context.tableEmit->isRecording = true;
        context.tableEmit->columnCells.assign(columnCount, {});

        // Lazy-init persisted widths.
        if (state.columnWidths.size() != columnCount)
        {
            state.columnWidths.assign(columnCount, 0);
            for (size_t c = 0; c < columnCount; c++)
                state.columnWidths[c] = columns[c].column.initialWidth.value;
        }

        // Clamp persisted selectedColumn.
        if (columnCount == 0)
            state.selectedColumn = 0;
        else if (state.selectedColumn < 0 || state.selectedColumn >= int(columnCount))
            state.selectedColumn = std::clamp(state.selectedColumn, 0, int(columnCount) - 1);

        // Reset per-column scratch on the user-owned VirtualTableColumn array.
        // Cell(app, context)/TreeCell(app, context) grow internal.maxContentWidth during replay.
        for (size_t c = 0; c < columnCount; c++)
        {
            columns[c].internal.maxContentWidth = 0;
            columns[c].internal.headerRef       = tachyon::ElementRef::Invalid();
            columns[c].internal.dragOffsetX     = 0;
        }

        // Reset per-frame maps for TreeCell; clear() keeps the buckets allocated.
        if (state.internal.treeRowInfo) state.internal.treeRowInfo->clear();

        return true;
    }


    void EndTable(GUIApplication& app, Context& context)
    {
        if (!context.tableEmit.has_value() || !context.tableEmit->isRecording)
        {
            app.ReportMisuse("GUIApplication: EndTable without BeginTable (ignored)");
            return;
        }
        TableState&         state       = *context.tableEmit->userState;
        VirtualTableColumn* columns     = context.tableEmit->columns;
        const size_t        columnCount = context.tableEmit->columnCount;
        const tachyon::ID       containerID = context.tableEmit->containerID;
        const StyleRef      style       = context.tableEmit->style;
        tachyon::LayoutOverride constraints = std::move(context.tableEmit->constraints);
        const int           rowCount    = context.tableEmit->rowCount;
        const auto          recorded    = std::move(context.tableEmit->columnCells);

        // Replay the recorded cells through the same per-column path a
        // direct VirtualTable caller drives with its own generateCell.
        // The lambdas point into `recorded`, which outlives the call.
        for (size_t c = 0; c < columnCount; c++)
        {
            columns[c].generateCell = [cells = &recorded[c]](int row)
            {
                if (row < 0 || size_t(row) >= cells->size()) return;
                if (const auto& replay = (*cells)[size_t(row)]) replay();
            };
        }

        VirtualTable(app, context, containerID, state, std::span(columns, columnCount),
                     rowCount, /*rowHeight*/0, style, std::move(constraints));

        for (size_t c = 0; c < columnCount; c++)
            columns[c].generateCell = nullptr;
    }


    bool BeginRow(GUIApplication& app, Context& context)
    {
        if (!context.tableEmit.has_value())
        {
            app.ReportMisuse("GUIApplication: BeginRow outside a table (ignored)");
            return true;
        }
        context.tableEmit->currentCol = 0;
        context.tableEmit->rowCount++;
        return true;
    }


    void EndRow(GUIApplication& app, Context& context)
    {
        if (!context.tableEmit.has_value())
        {
            app.ReportMisuse("GUIApplication: EndRow outside a table (ignored)");
            return;
        }
        context.tableEmit->currentCol = 0;
    }
}
