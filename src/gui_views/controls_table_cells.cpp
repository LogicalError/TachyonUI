#include <gui_views/gui_views.h>
// Body cells:
//   - Cell(app, context, text), Cell(app, context, lambda), TreeCell - called from a column's generateCell;
//     allocate IDs, resolve selection, and emit into the open body section.
//   - EmitDirectCell{Text,Custom,Tree} - emit one cell element (plus children).
//
// Header cells, row backdrops, sizers and the surrounding section/scrollbar
// geometry live in controls_table_virtual.cpp.

#include <gui_views/controls_table_internal.h>

#include <algorithm>
#include <cassert>
#include <string>

namespace tachyon::views
{
    using namespace tachyon::views::TableInternal;

    namespace
    {
        // Double-click toggle for `isOpen`. Cell mode only - in
        // row mode the equivalent lives in BuildRowBackdropHandler (the
        // tree cell shares rowID with the backdrop, which catches dispatch first).
        tachyon::EventHandler MakeTreeCellDoubleClickToggle(DoubleClickTracker* tracker, TreeOpenRef isOpen, tachyon::EventHandler inner)
        {
            return [tracker, isOpen, inner = std::move(inner)](tachyon::ElementEvent&& event) -> bool
            {
                if (event.type == tachyon::EventType::MouseDown && event.state.LeftPressed())
                {
                    const auto r = tracker->Update(event.id);
                    if (r.sameAsPrevious && r.elapsedMs < DoubleClickMilliseconds() && isOpen)
                    {
                        isOpen.Toggle();
                        tracker->Reset();
                        return true;
                    }
                }
                if (inner) return inner(std::move(event));
                return false;
            };
        }

        // Recording mode: store one replay closure at (currentCol, current
        // row), padding skipped cells, then advance to the next column.
        // EndTable replays the closures through VirtualTable's row loop.
        void RecordReplayCell(tachyon::views::TableEmit& emit, std::function<void()> replay)
        {
            if (emit.rowCount <= 0)
            {
                Diagnostics::ReportMisuse(Diagnostics::MakeLogCategory("app"), "GUIApplication: a table cell before BeginRow (ignored)");
                return;
            }
            if (emit.currentCol >= int(emit.columnCount))
            {
                Diagnostics::ReportMisuse(Diagnostics::MakeLogCategory("app"), "GUIApplication: more cells in a row than the table has columns (ignored)");
                return;
            }
            auto& col = emit.columnCells[size_t(emit.currentCol)];
            col.resize(size_t(emit.rowCount));
            col.back() = std::move(replay);
            emit.currentCol++;
        }
    }

    // ---- Tree-cell child emitters: each emits one flex-row child of the tree cell ----

    // Indent spacer (depth>0). Pushes arrow/icon/text rightward.
    void EmitTreeCellIndent(GUIApplication& app, Context& context, int depth)
    {
        const Styles& styles = GetStyles(app, context);
        if (depth <= 0) return;
        tachyon::Element spacer{};
        spacer.id       = app.idManager.AllocateDynamicID();
        spacer.styleRef = styles.treeTableIndentStyleRef;
        spacer.flags    = tachyon::ElementFlags::NoInput;
        auto res = app.elementStorage.Add(std::move(spacer),
            tachyon::LayoutOverride::FixedWidth(Pixels{ depth * styles.treeTableIndent }));
        VERIFY(res.status);
        VERIFY(app.windowRegistry.Add(res.ref));
    }

    // Arrow (branch, isOpen set) or invisible spacer (leaf).
    // Both use the arrow style's width so text-column X is the same on branch + leaf rows.
    // The arrow uses a flex wrapper + inner glyph for a larger hit target.
    void EmitTreeCellArrowOrLeafSpacer(GUIApplication& app, Context& context, TreeOpenRef isOpen)
    {
        const Styles& styles = GetStyles(app, context);
        if (isOpen)
        {
            tachyon::ID arrowID = app.idManager.AllocateDynamicID();
            tachyon::Element arrow{};
            arrow.id       = arrowID;
            arrow.styleRef = styles.treeTableArrowStyleRef;
            arrow.state    = app.guiStateManager.GetCurrentState(arrowID);
            arrow.eventHandler = [isOpen](ElementEvent&& event) -> bool {
                if (event.type == tachyon::EventType::MouseDown && event.state.LeftPressed())
                    { isOpen.Toggle(); return true; }
                return false;
            };
            auto res = app.elementStorage.Add(std::move(arrow), tachyon::LayoutOverride{});
            VERIFY(res.status);
            VERIFY(app.windowRegistry.Add(res.ref));

            VERIFY(app.elementStorage.BeginChildren());
            {
                tachyon::ID glyphID = app.idManager.AllocateDynamicID();
                tachyon::Element glyph{};
                glyph.id       = glyphID;
                glyph.styleRef = styles.treeTableArrowGlyphStyleRef;
                glyph.flags    = tachyon::ElementFlags::NoInput;
                glyph.state    = app.guiStateManager.GetCurrentState(glyphID);
                // Explicit size - the arrow SVG is 8x8 intrinsic.
                const float glyphSize = static_cast<float>(styles.treeTableArrowGlyphSize);
                tachyon::ContentRun arrowRun[] = {
                    { .type = tachyon::ContentRun::Icon,
                      .iconID = (isOpen.IsOpen() ? app.theme.treeArrowDown : app.theme.treeArrowRight),
                      .iconWidth = glyphSize, .iconHeight = glyphSize }
                };
                glyph.textID = app.textSystem->RegisterRichText(glyphID, arrowRun,
                                                                styles.treeTableArrowGlyphStyleRef, glyph.state);
                auto gRes = app.elementStorage.Add(std::move(glyph), tachyon::LayoutOverride::Auto());
                VERIFY(gRes.status);
                VERIFY(app.windowRegistry.Add(gRes.ref));
            }
            VERIFY(app.elementStorage.EndChildren());
        }
        else
        {
            tachyon::Element spacer{};
            spacer.id       = app.idManager.AllocateDynamicID();
            spacer.styleRef = styles.treeTableArrowStyleRef;
            spacer.flags    = tachyon::ElementFlags::NoInput;
            auto res = app.elementStorage.Add(std::move(spacer), tachyon::LayoutOverride{});
            VERIFY(res.status);
            VERIFY(app.windowRegistry.Add(res.ref));
        }
    }

    // Optional icon between arrow and text. On branches (isOpen set) the
    // icon is hittable: a double-click toggles the branch. Single
    // clicks return false so the row backdrop's selection / drag-prime still
    // sees them.
    void EmitTreeCellIcon(GUIApplication& app, Context& context, IconID icon, TreeOpenRef isOpen,
                          DoubleClickTracker* tracker)
    {
        const Styles& styles = GetStyles(app, context);
        if (icon == IconID::Invalid) return;
        tachyon::ID iconElemID = app.idManager.AllocateDynamicID();
        tachyon::Element iconElem{};
        iconElem.id       = iconElemID;
        iconElem.styleRef = styles.treeTableIconStyleRef;
        const bool hittable = static_cast<bool>(isOpen);
        iconElem.state    = app.guiStateManager.GetCurrentState(iconElemID);
        if (!hittable) iconElem.flags |= tachyon::ElementFlags::NoInput;
        const float iconSize = static_cast<float>(styles.treeTableIconSize);
        tachyon::ContentRun iconRun[] = {
            { .type = tachyon::ContentRun::Icon, .iconID = icon,
              .iconWidth = iconSize, .iconHeight = iconSize }
        };
        iconElem.textID = app.textSystem->RegisterRichText(iconElemID, iconRun,
                                                           styles.treeTableIconStyleRef, iconElem.state);
        if (hittable)
        {
            iconElem.eventHandler = [isOpen, tracker](tachyon::ElementEvent&& event) -> bool
            {
                if (event.type != tachyon::EventType::MouseDown) return false;
                if (!event.state.LeftPressed()) return false;
                const auto r = tracker->Update(event.id);
                if (r.sameAsPrevious && r.elapsedMs < DoubleClickMilliseconds())
                {
                    isOpen.Toggle();
                    tracker->Reset();
                    return true;
                }
                return false;
            };
        }
        auto res = app.elementStorage.Add(std::move(iconElem), tachyon::LayoutOverride::Auto());
        VERIFY(res.status);
        VERIFY(app.windowRegistry.Add(res.ref));
    }

    void Cell(GUIApplication& app, Context& context, std::string_view text)
    {
        const Styles& styles = GetStyles(app, context);
        if (!context.tableEmit.has_value())
        {
            app.ReportMisuse("GUIApplication: a table cell outside a table (ignored)");
            return;
        }
        if (context.tableEmit->isRecording)
        {
            RecordReplayCell(*context.tableEmit, [&app, text = std::string(text), &context]
                             { Cell(app, context, std::string_view(text)); });
            return;
        }
        const int     c        = CurrentCellCol(app, context);
        TableEmit&    emit     = *context.tableEmit;
        TableState*   state    = emit.userState;
        const bool    cellMode = emit.cellMode;
        const tachyon::ID rowID    = emit.currentRowID;
        const StyleRef columnStyle = emit.columns[c].column.cellStyle;
        const StyleRef styleRef = (columnStyle.layoutStyleIndex != LayoutStyleIndex::Invalid) ? columnStyle
            : (emit.cellStyleRef.layoutStyleIndex != LayoutStyleIndex::Invalid) ? emit.cellStyleRef
            : styles.tableCellStyleRef;

        const tachyon::ID cellID = app.idManager.AllocateDynamicID();
        auto [cellState, cellSelected] = ComputeCellSelectionBits(
            app.guiStateManager, state, cellID, rowID, c, cellMode);
        const tachyon::ElementFlags cellFlags =
            cellMode ? tachyon::ElementFlags::None : tachyon::ElementFlags::NoInput;

        const tachyon::TextID textID = app.textSystem->RegisterText(
            cellID, text, styleRef, cellState);

        const int32_t cellW = app.textSystem->GetTextMeasurement(textID).maxWidth;
        emit.columns[c].internal.maxContentWidth =
            std::max(emit.columns[c].internal.maxContentWidth, cellW);

        tachyon::EventHandler cellHandler;
        if (cellMode)
        {
            state->EnsureCellLookup()[cellID] = { rowID, c };
            cellHandler = emit.sharedCellHandler;
        }

        EmitDirectCellText(app, emit.columns[c], emit,
                           cellID, cellState, cellFlags, styleRef, std::move(cellHandler),
                           textID,
                           c, emit.directColStart,
                           static_cast<int16_t>(emit.directGridRow));
    }


    void Cell(GUIApplication& app, Context& context, std::function<void()> emit_fn)
    {
        const Styles& styles = GetStyles(app, context);
        if (!context.tableEmit.has_value())
        {
            app.ReportMisuse("GUIApplication: a table cell outside a table (ignored)");
            return;
        }
        if (context.tableEmit->isRecording)
        {
            RecordReplayCell(*context.tableEmit, [&app, fn = std::move(emit_fn), &context]
                             { Cell(app, context, fn); });
            return;
        }
        const int     c        = CurrentCellCol(app, context);
        TableEmit&    emit     = *context.tableEmit;
        TableState*   state    = emit.userState;
        const bool    cellMode = emit.cellMode;
        const tachyon::ID rowID    = emit.currentRowID;
        const StyleRef columnStyle = emit.columns[c].column.cellStyle;
        const StyleRef styleRef = (columnStyle.layoutStyleIndex != LayoutStyleIndex::Invalid) ? columnStyle
            : (emit.cellStyleRef.layoutStyleIndex != LayoutStyleIndex::Invalid) ? emit.cellStyleRef
            : styles.tableCellStyleRef;

        // Row-mode cells are NoInput (click -> select row), except columns that
        // host their own widget - those stay hittable so the widget gets input. Such a
        // cell is part of the row: it has the row's ID and passes its widgets' hover and
        // focus to the row, so the row stays highlighted over them. The widgets keep
        // their own IDs and handlers.
        const bool rowPart = !cellMode && emit.columns[c].column.interactiveContent;
        const tachyon::ID cellID = rowPart ? rowID : app.idManager.AllocateDynamicID();
        auto [cellState, cellSelected] = ComputeCellSelectionBits(
            app.guiStateManager, state, cellID, rowID, c, cellMode);
        const tachyon::ElementFlags cellFlags =
            rowPart  ? tachyon::ElementFlags::SharesID | tachyon::ElementFlags::PropagatesDescendantState
          : cellMode ? tachyon::ElementFlags::None
                     : tachyon::ElementFlags::NoInput;

        tachyon::EventHandler cellHandler;
        if (cellMode)
        {
            state->EnsureCellLookup()[cellID] = { rowID, c };
            cellHandler = emit.sharedCellHandler;
        }

        EmitDirectCellCustom(app, emit.columns[c], emit,
                             cellID, cellState, cellFlags, styleRef, std::move(cellHandler),
                             cellSelected, std::move(emit_fn),
                             c, emit.directColStart,
                             static_cast<int16_t>(emit.directGridRow));
    }


    void TreeCell(GUIApplication& app, Context& context, std::string_view text, int depth, TreeOpenRef isOpen,
                                  IconID icon, uint32_t ancestorLineMask,
                                  bool isLastSibling, std::string* renameBuffer,
                                  bool reserveExpander)
    {
        const Styles& styles = GetStyles(app, context);
        if (!context.tableEmit.has_value())
        {
            app.ReportMisuse("GUIApplication: a table cell outside a table (ignored)");
            return;
        }
        if (context.tableEmit->isRecording)
        {
            RecordReplayCell(*context.tableEmit,
                [&app, text = std::string(text), depth, isOpen, icon,
                 ancestorLineMask, isLastSibling, renameBuffer, reserveExpander, &context]
                { TreeCell(app, context, text, depth, isOpen, icon, ancestorLineMask,
                           isLastSibling, renameBuffer, reserveExpander); });
            return;
        }
        const int     c        = CurrentCellCol(app, context);
        TableEmit&    emit     = *context.tableEmit;
        TableState*   state    = emit.userState;
        const bool    cellMode = emit.cellMode;
        const tachyon::ID rowID    = emit.currentRowID;

        // Tree-row metadata; slots are reused across frames (no steady-state allocation).
        auto& info = state->EnsureTreeRowInfo()[rowID];
        info.isOpen      = isOpen;     // empty for leaves
        info.depth       = depth;
        info.renameBuf   = renameBuffer;
        info.hasChildren = static_cast<bool>(isOpen);
        if (renameBuffer != nullptr) info.renameSeed.assign(text);
        else                         info.renameSeed.clear();

        const tachyon::ID cellID = cellMode ? app.idManager.AllocateDynamicID() : rowID;
        auto [cellState, cellSelected] = ComputeCellSelectionBits(
            app.guiStateManager, state, cellID, rowID, c, cellMode);
        // In row mode the cell is the row (its state follows the row's): it shares the row's ID.
        const tachyon::ElementFlags cellFlags = cellID == rowID ? tachyon::ElementFlags::SharesID : tachyon::ElementFlags::None;

        const tachyon::ID bodyID = app.idManager.AllocateDynamicID();

        if (renameBuffer && context.rename.isActive &&
            context.rename.targetID == rowID &&
            !context.rename.firstFrame &&
            app.guiStateManager.Interaction().GetFocusedID() != bodyID)
        {
            context.rename.Cancel();
        }
        const bool renameActive = (renameBuffer != nullptr) &&
                                  context.rename.isActive &&
                                  context.rename.targetID == rowID;

        tachyon::EventHandler cellHandler;
        if (cellMode)
        {
            state->EnsureCellLookup()[cellID] = { rowID, c };
            cellHandler = emit.sharedCellHandler;
        }
        else
        {
            cellHandler = emit.currentRowHandler;
        }
        if (isOpen)
            cellHandler = MakeTreeCellDoubleClickToggle(&state->internal.treeCellClickTracker, isOpen, std::move(cellHandler));

        const StyleRef textStyle = styles.treeTableTextStyleRef;
        const tachyon::ElementState textState = app.guiStateManager.GetCurrentState(bodyID);
        const tachyon::TextID bodyTextID = app.textSystem->RegisterText(
            bodyID, text, textStyle, textState);
        // Branches always reserve the arrow / leaf-spacer column (the arrow lives
        // there); leaves only when reserveExpander is set.
        const bool hasExpanderColumn = reserveExpander || static_cast<bool>(isOpen);
        info.expanderColumn = hasExpanderColumn;
        int32_t prefix = (depth > 0 ? depth * styles.treeTableIndent : 0)
                       + (hasExpanderColumn ? styles.treeTableExpanderWidth : 0)
                       + (icon != IconID::Invalid ? styles.treeTableIconSize : 0);
        if (const tachyon::LayoutStyle* ts = app.styleManager.GetLayoutStyle(textStyle.layoutStyleIndex))
            prefix += ts->padding.Horizontal() + ts->borderWidths.Horizontal();
        const int32_t treeRowW = app.textSystem->GetTextMeasurement(bodyTextID).maxWidth + prefix;
        emit.columns[c].internal.maxContentWidth =
            std::max(emit.columns[c].internal.maxContentWidth, treeRowW);

        const StyleRef cellStyleRef = cellMode ? styles.treeTableCellStyleRef
                                               : styles.treeTableCellRowModeStyleRef;

        info.cellID  = cellID;
        info.cellRef = EmitDirectCellTree(app, context, emit.columns[c], emit,
                           cellID, cellState, cellFlags, cellStyleRef, std::move(cellHandler),
                           cellSelected, bodyTextID,
                           depth, isOpen, icon, ancestorLineMask, isLastSibling,
                           renameBuffer, renameActive, bodyID, reserveExpander,
                           c, emit.directColStart,
                           static_cast<int16_t>(emit.directGridRow));
    }


    void EmitDirectCellText(GUIApplication& app, const VirtualTableColumn& column, TableEmit& emit,
                                            tachyon::ID cellID, tachyon::ElementState cellState, tachyon::ElementFlags cellFlags,
                                            tachyon::StyleRef cellStyleRef, tachyon::EventHandler cellHandler,
                                            tachyon::TextID textID,
                                            int colIdx, int colStart, int16_t gridRow)
    {
        // Pre-resolved per-column track from VirtualTable's setup pass.
        const GridTrack& track = column.internal.columnTrack;

        tachyon::Element cell{};
        cell.id           = cellID;
        cell.flags        = cellFlags;
        cell.state        = cellState;
        cell.styleRef     = cellStyleRef;
        cell.textID       = textID;
        cell.eventHandler = std::move(cellHandler);
        tachyon::LayoutOverride cellLo;
        cellLo = ApplyColumnDragOffsetX(
                    std::move(cellLo)
                        .GridColumn(static_cast<int16_t>(colIdx - colStart))
                        .GridRow(gridRow)
                        .ColumnTrack(track), emit, colIdx);
        auto cRes = app.elementStorage.Add(std::move(cell), std::move(cellLo));
        VERIFY(cRes.status);
        VERIFY(app.windowRegistry.Add(cRes.ref));
    }


    void EmitDirectCellCustom(GUIApplication& app, const VirtualTableColumn& column, TableEmit& emit,
                                              tachyon::ID cellID, tachyon::ElementState cellState, tachyon::ElementFlags cellFlags,
                                              tachyon::StyleRef cellStyleRef, tachyon::EventHandler cellHandler,
                                              bool cellSelected,
                                              std::function<void()> emit_fn,
                                              int colIdx, int colStart, int16_t gridRow)
    {
        // Pre-resolved per-column track from VirtualTable's setup pass.
        const GridTrack& track = column.internal.columnTrack;

        tachyon::Element cell{};
        cell.id           = cellID;
        cell.flags        = cellFlags;
        cell.state        = cellState;
        cell.styleRef     = cellStyleRef;
        cell.eventHandler = std::move(cellHandler);
        tachyon::LayoutOverride cellLo;
        cellLo = ApplyColumnDragOffsetX(
                    std::move(cellLo)
                        .GridColumn(static_cast<int16_t>(colIdx - colStart))
                        .GridRow(gridRow)
                        .ColumnTrack(track), emit, colIdx);
        auto cRes = app.elementStorage.Add(std::move(cell), std::move(cellLo));
        VERIFY(cRes.status);
        VERIFY(app.windowRegistry.Add(cRes.ref));

        VERIFY(app.elementStorage.BeginChildren());
        if (cellSelected) app.guiStateManager.Construction().PushSelected();
        if (emit_fn) emit_fn();
        if (cellSelected) app.guiStateManager.Construction().PopSelected();
        VERIFY(app.elementStorage.EndChildren());
    }


    tachyon::ElementRef EmitDirectCellTree(GUIApplication& app, Context& context, const VirtualTableColumn& column, TableEmit& emit,
                                            tachyon::ID cellID, tachyon::ElementState cellState, tachyon::ElementFlags cellFlags,
                                            tachyon::StyleRef cellStyleRef, tachyon::EventHandler cellHandler,
                                            bool cellSelected,
                                            tachyon::TextID textID,
                                            int treeDepth, TreeOpenRef treeIsOpen, IconID treeIcon,
                                            uint32_t treeAncestorMask, bool treeIsLastSibling,
                                            std::string* treeRenameBuffer, bool treeRenameActive,
                                            tachyon::ID treeBodyID, bool reserveExpander,
                                            int colIdx, int colStart, int16_t gridRow)
    {
        const Styles& styles = GetStyles(app, context);
        // Pre-resolved per-column track from VirtualTable's setup pass.
        const GridTrack& track = column.internal.columnTrack;

        tachyon::Element cell{};
        cell.id           = cellID;
        cell.flags        = cellFlags;
        cell.state        = cellState;
        cell.styleRef     = cellStyleRef;
        cell.eventHandler = std::move(cellHandler);
        tachyon::LayoutOverride cellLo;
        cellLo = ApplyColumnDragOffsetX(
                    std::move(cellLo)
                        .GridColumn(static_cast<int16_t>(colIdx - colStart))
                        .GridRow(gridRow)
                        .ColumnTrack(track), emit, colIdx);
        auto cRes = app.elementStorage.Add(std::move(cell), std::move(cellLo));
        VERIFY(cRes.status);
        VERIFY(app.windowRegistry.Add(cRes.ref));

        // Tree-cell guide lines via custom-draw. The cell's overflow:visible
        // lets the lines extend into padding so they connect to the next
        // row's lines.
        if (treeDepth > 0)
        {
            [[maybe_unused]] auto cdResult = app.elementStorage.AddCustomDraw(cRes.ref,
                [depth          = treeDepth,
                 ancestorMask   = treeAncestorMask,
                 isLastSibling  = treeIsLastSibling,
                 hasArrow       = static_cast<bool>(treeIsOpen),
                 lineColor      = styles.treeGuideLineStyle,
                 treeIndent     = styles.treeTableIndent,
                 sm             = &app.styleManager,
                 cellStyle      = styles.treeTableCellStyleRef]
                (tachyon::CustomDrawContext& ctx)
                {
                    // Vertical guides span the full OUTER row so consecutive rows'
                    // guides stay connected (no padding-sized gaps between rows).
                    const auto outer = ctx.ElementRect();
                    const auto inner = ctx.ElementInnerRect();
                    const int32_t h    = outer.h;
                    const int32_t topY = outer.y - inner.y;
                    const int32_t leftX = outer.x - inner.x;
                    int32_t padLeft = 0;
                    if (const tachyon::LayoutStyle* ls = sm->GetLayoutStyle(cellStyle.layoutStyleIndex))
                        padLeft = ls->borderWidths.left + ls->padding.left;
                    const int32_t indent  = treeIndent;
                    const int32_t centerY = topY + h / 2;

                    tachyon::LineStyle style { .colorStyleIndex = lineColor, .lineWidth = sm->Px(1.f) };

                    for (int d = 0; d < depth - 1 && d < 32; d++)   // the mask is 32 bits wide
                    {
                        if ((ancestorMask & (1u << d)) == 0) continue;
                        int32_t x = leftX + padLeft + d * indent + indent / 2;
                        ctx.RenderLine({ x, topY }, { x, topY + h }, style);
                    }

                    const int32_t kLeafTickExtra = sm->Px(12);
                    int32_t x      = leftX + padLeft + (depth - 1) * indent + indent / 2;
                    int32_t bottom = isLastSibling ? centerY : topY + h;
                    int32_t tickX  = leftX + padLeft + depth * indent + (hasArrow ? 0 : kLeafTickExtra);
                    ctx.RenderLine({ x, topY },    { x,     bottom  }, style);
                    ctx.RenderLine({ x, centerY }, { tickX, centerY }, style);
                });
        }

        VERIFY(app.elementStorage.BeginChildren());
        if (cellSelected) app.guiStateManager.Construction().PushSelected();

        EmitTreeCellIndent(app, context, treeDepth);
        // Branches always keep their arrow; leaves keep the spacer only when
        // the tree reserves an expander column (false for flat trees).
        if (reserveExpander || treeIsOpen)
            EmitTreeCellArrowOrLeafSpacer(app, context, treeIsOpen);
        EmitTreeCellIcon(app, context, treeIcon, treeIsOpen, &emit.userState->internal.treeCellClickTracker);

        if (treeRenameActive)
        {
            TreeItemRenameCheck(app, context, treeBodyID, treeRenameBuffer,
                                styles.treeTableTextEditStyleRef);
        }
        else
        {
            tachyon::Element textElem{};
            textElem.id       = treeBodyID;
            textElem.styleRef = styles.treeTableTextStyleRef;
            textElem.flags    = tachyon::ElementFlags::NoInput;
            textElem.state    = app.guiStateManager.GetCurrentState(treeBodyID);
            textElem.textID   = textID;
            auto res = app.elementStorage.Add(std::move(textElem), tachyon::LayoutOverride::Auto());
            VERIFY(res.status);
            VERIFY(app.windowRegistry.Add(res.ref));
        }

        if (cellSelected) app.guiStateManager.Construction().PopSelected();
        VERIFY(app.elementStorage.EndChildren());
        return cRes.ref;
    }


}
