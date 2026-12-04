#pragma once

// Not installed: the views' helpers shared between their files.

#include <gui_views/gui_views.h>

#include <vector>

namespace tachyon::views::TableInternal
{
    // Hit-strip width of an active (draggable) sizer overlay (CSS pixels).
    constexpr int32_t kActiveSizerWidth   = 4;
    // Cross-axis size for full-height sizers/separators (clipped by parent).
    constexpr int32_t kStretchHeight      = 32768;


    // Double-click / slow-re-click tracker; each TableState holds its own.
    using DoubleClickTracker = DoubleClickTracker;


    // Column GridTrack: 1fr when stretchy, else Fixed. The table's last column
    // turns Fixed during a column drag so cells don't paint under the V scrollbar.
    // columnWidths are CSS pixels (laid out at the UI scale); lastColDragFixedWidth is pixels.
    inline GridTrack ComputeColumnTrack(const StyleManager& sm,
                                        int c,
                                        int globalColumnCount,
                                        const tachyon::views::VirtualTableColumn* /*columns*/,
                                        const std::vector<int32_t>& columnWidths,
                                        bool dragActive,
                                        int32_t lastColDragFixedWidth,
                                        bool isStretch)
    {
        const bool isLastGlobal = (c + 1 == globalColumnCount);
        const float width = static_cast<float>(sm.Px(columnWidths[c]));
        if (isStretch)
        {
            if (isLastGlobal && dragActive)
                return GridTrack::Fixed(static_cast<float>(lastColDragFixedWidth));
            return GridTrack::Fractional(1.0f, width);
        }
        return GridTrack::Fixed(width);
    }

    // Overload with implicit stretch on the table's last column. Frozen mode passes
    // `isStretch` explicitly (only the middle section's last column stretches).
    inline GridTrack ComputeColumnTrack(const StyleManager& sm, int c, int globalColumnCount,
                                        const tachyon::views::VirtualTableColumn* columns,
                                        const std::vector<int32_t>& columnWidths,
                                        bool dragActive, int32_t lastColDragFixedWidth)
    {
        const bool isLastGlobal = (c + 1 == globalColumnCount);
        const bool isStretch    = isLastGlobal
                               || columns[c].column.sizing == tachyon::views::ColumnSizing::Stretch;
        return ComputeColumnTrack(sm, c, globalColumnCount, columns, columnWidths,
                                  dragActive, lastColDragFixedWidth, isStretch);
    }

    // Persistent hover/focus state for the cell ID + cell-mode Selected.
    // Callers add NoInput themselves when needed (Cell does in row mode;
    // TreeCell stays hittable so its arrow/text can be clicked).
    struct CellStateBits
    {
        tachyon::ElementState state;
        bool              selected;
    };

    inline CellStateBits ComputeCellSelectionBits(GUIStateManager& sm,
                                                  const tachyon::views::TableState* userState,
                                                  tachyon::ID cellID, tachyon::ID currentRowID,
                                                  int c, bool cellMode)
    {
        tachyon::ElementState st = sm.GetCurrentState(cellID);
        const bool selected = cellMode
            && userState->selectedRowID  == currentRowID
            && userState->selectedColumn == c;
        if (selected) st |= tachyon::ElementState::Selected;
        return { st, selected };
    }
}

namespace tachyon::views
{
    // Tree-cell flex-row children - emitted at drain time by EndTable's
    // body-section drain. Defined in controls_table_cells.cpp.
    void EmitTreeCellIndent(GUIApplication& app, Context& context, int depth);
    void EmitTreeCellArrowOrLeafSpacer(GUIApplication& app, Context& context, TreeOpenRef isOpen);
    void EmitTreeCellIcon(GUIApplication& app, Context& context, IconID icon, TreeOpenRef isOpen,
                          DoubleClickTracker* tracker);

    /// `context`, with its styles looked up again when the app's styles loaded since, and
    /// the last frame's maps cleared at the first view of a frame: what each view does first.
    Context& Prepare(GUIApplication& app, Context& context);

    /// The table being built's current column.
    inline int CurrentCellCol(GUIApplication&, Context& context)
    {
        const int c = context.tableEmit->currentCol;
        assert(c < int(context.tableEmit->columnCount));
        return c;
    }

    /// Column-boundary sizers for [colStart, colEnd), anchored to each header cell's right edge.
    /// skipDragged leaves out the dragged column's sizer; EmitDraggedColumnOnTop emits it last.
    void EmitColumnSizers(GUIApplication& app, Context& context, TableEmit& emit, int colStart, int colEnd,
                          bool skipDragged = false);
    /// 1px column dividers for headerless tables, which have no sizers.
    void EmitColumnSeparators(GUIApplication& app, Context& context, TableEmit& emit, int colStart, int colEnd);
    /// Full-height strips for columns with columnBackground: above the row backdrops, below the cells.
    void EmitColumnBackgrounds(GUIApplication& app, Context& context, TableEmit& emit, int colStart, int colEnd);

    /// followTail, run from the body section's post-layout hook (final viewport/content height).
    void UpdateTableFollowTail(GUIApplication& app, TableState& state, int32_t viewportH, int32_t contentH);
    void ScrollTableSectionsToBottom(GUIApplication& app, TableState& state);
    /// 1px separator between adjacent frozen sections.
    void EmitTableSectionSeparator(GUIApplication& app, Context& context);

    /// Adds column c's reorder-drag X offset while a drag is live.
    inline tachyon::LayoutOverride ApplyColumnDragOffsetX(tachyon::LayoutOverride lo,
                                               const TableEmit& emit, int c)
    {
        if (emit.dragActive)
            lo = std::move(lo).PositionX(tachyon::PositionConstraintAxis::Relative(emit.columns[c].internal.dragOffsetX));
        return lo;
    }
    /// Mirrors Y across the left/mid/right bodies and X to the mid header; absent sections have invalid IDs.
    void MirrorTableScroll(GUIApplication& app, TableState* state);
    /// `gridCol` is section-local. `sectionMin/Max` are the inclusive global columns
    /// the reorder drag may move this header within.
    void EmitTableHeaderCell(GUIApplication& app, Context& context, TableEmit& emit, tachyon::ID tableID, int c, int16_t gridCol,
                             bool isStretchTrack, int sectionMin, int sectionMax,
                             int effectiveSortCol, IconID sortIcon);
    /// Header cells go into row 0 of the section's body grid, StickyY-pinned to the top.
    void EmitTableHeaderSection(GUIApplication& app, Context& context, TableEmit& emit, tachyon::ID tableID,
                                int colStart, int colEnd, bool lastColIsStretch,
                                int effectiveSortCol, IconID sortIcon);
    /// Stretch for Stretch columns and the middle section's last column; fitContent
    /// forces Fixed (fit-content sections have no leftover space to absorb).
    GridTrack ComputeSectionColumnTrack(GUIApplication& app, const TableEmit& emit, int c, int colEnd,
                                        bool isMiddle, bool fitContent = false);
    /// Follow with the row loop and CloseTableBodySection. `sampleViewport` records the
    /// viewport size for next frame (primary section only).
    void OpenTableBodySection(GUIApplication& app, Context& context, TableEmit& emit, tachyon::ID sectionID, tachyon::StyleRef sectionStyle,
                              tachyon::LayoutOverride&& layout, bool sampleViewport);
    /// Emits sizers and the section's H scrollbar (the rightmost section also gets the
    /// shared V scrollbar). suppressHorzScrollbar is for fit-content sections.
    void CloseTableBodySection(GUIApplication& app, TableEmit& emit,
                               tachyon::ID sectionBodyID, bool emitVerticalScrollbar,
                               bool suppressHorzScrollbar = false);
    /// Row loop for an open body section: spacers for off-screen rows, backdrop + cells for visible ones.
    void EmitVirtualBodyRows(GUIApplication& app, Context& context, TableEmit& emit,
                             int colStart, int colEnd,
                             int totalRowCount, int32_t actualRowHeight,
                             int firstVisible, int lastVisible,
                             tachyon::ID rowsRangeID,
                             bool isLastSection);

    /// Emits the dragged column (cells, header, sizer) last so it paints on top.
    /// Only when emit.dragActive and draggedCol is in [colStart, colEnd).
    void EmitDraggedColumnOnTop(GUIApplication& app, Context& context, TableEmit& emit, tachyon::ID tableID,
                                int colStart, int colEnd,
                                int firstVisible, int lastVisible,
                                tachyon::ID rowsRangeID,
                                bool lastColIsStretch,
                                int effectiveSortCol, IconID sortIcon);
    /// Cell emitters for Cell(GUIApplication& app, Context& context) / TreeCell(app, context), into the open body section.
    void EmitDirectCellText(GUIApplication& app, const VirtualTableColumn& column, TableEmit& emit,
                            tachyon::ID cellID, tachyon::ElementState cellState, tachyon::ElementFlags cellFlags,
                            tachyon::StyleRef cellStyleRef, tachyon::EventHandler cellHandler,
                            tachyon::TextID textID,
                            int colIdx, int colStart, int16_t gridRow);
    void EmitDirectCellCustom(GUIApplication& app, const VirtualTableColumn& column, TableEmit& emit,
                              tachyon::ID cellID, tachyon::ElementState cellState, tachyon::ElementFlags cellFlags,
                              tachyon::StyleRef cellStyleRef, tachyon::EventHandler cellHandler,
                              bool cellSelected,
                              std::function<void()> emit_fn,
                              int colIdx, int colStart, int16_t gridRow);
    /// Returns the cell's element.
    tachyon::ElementRef EmitDirectCellTree(GUIApplication& app, Context& context, const VirtualTableColumn& column, TableEmit& emit,
                            tachyon::ID cellID, tachyon::ElementState cellState, tachyon::ElementFlags cellFlags,
                            tachyon::StyleRef cellStyleRef, tachyon::EventHandler cellHandler,
                            bool cellSelected,
                            tachyon::TextID textID,
                            int treeDepth, TreeOpenRef treeIsOpen, IconID treeIcon,
                            uint32_t treeAncestorMask, bool treeIsLastSibling,
                            std::string* treeRenameBuffer, bool treeRenameActive,
                            tachyon::ID treeBodyID, bool reserveExpander,
                            int colIdx, int colStart, int16_t gridRow);
    /// One element spanning [colStart, colEnd) at gridRow.
    void EmitDirectRowBackdrop(GUIApplication& app, Context& context, tachyon::ID rowID, int16_t gridRow,
                               int colStart, int colEnd,
                               tachyon::ElementState backdropState,
                               tachyon::ElementFlags backdropFlags,
                               tachyon::StyleRef rowStyle,
                               tachyon::EventHandler backdropHandler,
                               TableState* tableState,
                               bool isLastSection);
    /// Invisible row of `height` pixels at gridRow.
    void EmitDirectRowSpacer(GUIApplication& app, Context& context, int16_t gridRow,
                             int colStart, int colEnd, int32_t height);
    /// Row-mode backdrop MouseDown handler, shared by all rows (the row comes from the event id):
    /// selection, double-click toggle, rename start.
    tachyon::EventHandler BuildRowBackdropHandler(GUIApplication& app, Context& context, TableState* state,
                                              tachyon::ID containerID);
    /// Focus on click, scroll routing to the middle body, keyboard navigation.
    tachyon::EventHandler BuildTableContainerHandler(GUIApplication& app, Context& context, TableState* state,
                                                 tachyon::ID containerID);

    /// Tree/list item construction helpers (OnGUI only, not from handlers).
    bool IsTreeItemSelected(const Context& context, tachyon::ID id, int itemIndex);
    tachyon::TextID TreeItemRegisterText(GUIApplication& app, tachyon::ID id, std::string_view text, IconID icon, StyleRef style, tachyon::ElementState state);
    void TreeItemRowCustomDraw(GUIApplication& app, Context& context, const tachyon::ElementRef& rowRef, bool hasArrow, tachyon::ID rowID);
    tachyon::EventHandler MakeTreeRowDragDropHandler(GUIApplication& app, Context& context, tachyon::ID rowID, bool rowHasChildren, ItemDragDropConfig* dd, bool* isOpen = nullptr);
    bool TreeItemRenameCheck(GUIApplication& app, Context& context, tachyon::ID bodyID, std::string* renameBuffer, StyleRef textStyle);
}
