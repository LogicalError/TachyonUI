#include <gui_views/gui_views.h>
// Event-handler builders attached by BeginTable / BeginRow:
//   - BuildTableContainerHandler: MouseDown (focus), MouseScroll (routed to the
//     section body under the cursor), KeyDown (keyboard nav).
//   - BuildRowBackdropHandler: row click - single/double-click,
//     Ctrl+Shift / slow re-click (rename), Shift / Ctrl multi-select.
//
// Cell-emission: controls_table_cells.cpp. Structural emission:
// controls_table.cpp. Shared helpers: controls_table_internal.h.

#include <gui_views/controls_table_internal.h>

#include <gui_core/layout/gui_layout_helpers.h>

#include <algorithm>

namespace tachyon::views
{
    using namespace tachyon::views::TableInternal;

    tachyon::EventHandler BuildTableContainerHandler(GUIApplication& app, Context& context, TableState* state,
                                                                 tachyon::ID /*containerID*/)
    {
        TableState* statePtr = state;
        return [&context, &app, statePtr](ElementEvent&& event) -> bool
        {
            switch (event.type)
            {
                case tachyon::EventType::MouseDown:
                    if (!event.state.LeftPressed()) break;
                    TakeFocus(app.guiStateManager, event.id);
                    return true;

                case tachyon::EventType::MouseScroll:
                {
                    // Find which section's body the cursor is over and route
                    // the wheel there. X scrolls that section directly; Y
                    // gets mirrored across all sections by MirrorTableScroll.
                    const int n = statePtr->internal.sectionCount;
                    if (n <= 0) break;
                    const float step = app.styleManager.Px(kWheelScrollStep);
                    const int2 delta {
                        static_cast<int32_t>(event.state.scroll.x * step),
                        static_cast<int32_t>(event.state.scroll.y * step)
                    };
                    if (delta.x == 0 && delta.y == 0) return false;

                    tachyon::ID targetBodyID = tachyon::ID::Invalid();
                    // Compare against rect coords in layout space - convert the
                    // screen cursor through any ancestor contentTransform first.
                    const int2 localCursor = event.LocalCursor(app.elementStorage);
                    for (int i = 0; i < n; i++)
                    {
                        const tachyon::ID id = statePtr->SectionBodyID(i);
                        auto ref = app.elementStorage.FindElementRefByID(id);
                        if (!ref.IsValid()) continue;
                        const auto& r = app.elementStorage.GetElementRectUnsafe(ref).rect;
                        if (localCursor.x >= r.x && localCursor.x < r.x + r.w
                         && localCursor.y >= r.y && localCursor.y < r.y + r.h)
                        {
                            targetBodyID = id;
                            break;
                        }
                    }
                    if (targetBodyID == tachyon::ID::Invalid())
                        targetBodyID = statePtr->SectionBodyID(0);

                    auto bodyRef = app.elementStorage.FindElementRefByID(targetBodyID);
                    if (!bodyRef.IsValid()) return false;
                    const auto& bodyRect = app.elementStorage.GetElementRectUnsafe(bodyRef);

                    auto& scrollManagement = app.guiStateManager.GetScrollManagement();
                    auto handle = scrollManagement.GetOrCreateScrollOffsetHandle(targetBodyID);
                    const int2 offset = scrollManagement.GetScrollOffset(handle);
                    const int2 requested { offset.x + delta.x, offset.y + delta.y };
                    const int2 clamped = LayoutHelpers::ClampScrollOffsetToContent(requested, bodyRect);
                    if (clamped != offset)
                        scrollManagement.SetScrollOffset(handle, clamped);

                    // Always consume, even at the scroll limit, or hierarchical scroll
                    // leaks the wheel into an ancestor or another section.
                    return true;
                }

                case tachyon::EventType::KeyDown:
                {
                    if (statePtr->internal.totalRowCount <= 0
                        || statePtr->internal.rowsRangeID == tachyon::ID::Invalid()) break;

                    // The cursor is selectedRowID (every click and navigation
                    // moves it). MultiSelectState::lastClickedID is only the
                    // Shift-range anchor, which a Shift-click leaves in place.
                    tachyon::ID cursorID = (statePtr->selectedRowID == tachyon::ID::Invalid() && statePtr->multiSelect)
                        ? statePtr->multiSelect->lastClickedID
                        : statePtr->selectedRowID;

                    // Navigation uses dataset row indices from the sub-range ID, so it
                    // can move outside the virtualization window.
                    auto rowIndexOf = [](tachyon::ID id) -> int {
                        if (id.GetMode() != tachyon::IDMode::SubRange) return -1;
                        return static_cast<int>(id.value.subRangeParts.index);
                    };
                    const int totalRows = statePtr->internal.totalRowCount;
                    const int idx = rowIndexOf(cursorID);

                    const int colCount = int(statePtr->columnWidths.size());
                    const bool cellMode = (statePtr->selectionMode == TableSelectionMode::Cell);

                    // Fully visible rows per page: viewport minus the sticky header and,
                    // when shown, the H-scrollbar, so nav never lands on an occluded row.
                    const int32_t rh     = std::max<int32_t>(1, statePtr->internal.actualRowHeight);
                    // One row's worth before the first render has sampled the viewport.
                    const int32_t innerH = statePtr->internal.lastViewportH > 0
                        ? statePtr->internal.lastViewportH : rh;
                    // H-overflow from current layout: internal.anyHorzOverflow is set at render,
                    // which runs after input dispatch.
                    bool hOverflow = false;
                    {
                        const int n = statePtr->internal.sectionCount;
                        for (int i = 0; i < n; i++)
                        {
                            const tachyon::ID sid = statePtr->SectionBodyID(i);
                            if (sid == tachyon::ID::Invalid()) continue;
                            auto sref = app.elementStorage.FindElementRefByID(sid);
                            if (!sref.IsValid()) continue;
                            const auto& sr = app.elementStorage.GetElementRectUnsafe(sref);
                            if (sr.contentBounds.w > sr.innerRect.w)
                            {
                                hOverflow = true;
                                break;
                            }
                        }
                    }
                    const int32_t hPadKb = hOverflow
                        ? app.theme.scrollbarThickness : 0;
                    const int32_t headerRowH = statePtr->internal.hasHeaders ? rh : 0;
                    const int     rowsPerPage = std::max(1, (innerH - headerRowH - hPadKb) / rh);
                    // First fully visible row, from the body's scroll-Y.
                    int firstFullVis = 0;
                    {
                        auto& sm = app.guiStateManager.GetScrollManagement();
                        const auto h = sm.GetScrollOffsetHandle(statePtr->internal.bodyID);
                        if (sm.IsScrollOffsetHandleValid(h))
                            firstFullVis = std::max(0, -sm.GetScrollOffset(h).y / rh);
                    }
                    const int lastFullVis = std::min(totalRows - 1,
                                                     firstFullVis + rowsPerPage - 1);

                    // Up/Down/Page/Home/End move in VISUAL (sorted) order; idx is the
                    // dataset index, visIdx its visual position.
                    const int visIdx = (idx >= 0) ? statePtr->DatasetToVisual(idx) : -1;
                    int nextVis = visIdx;
                    int next = idx;
                    int nextCol = statePtr->selectedColumn;
                    switch (event.state.lastKey)
                    {
                        case tachyon::KeyCode::Down:
                            nextVis = (visIdx < 0) ? 0 : std::min(visIdx + 1, totalRows - 1);
                            break;
                        case tachyon::KeyCode::Up:
                            nextVis = (visIdx < 0) ? totalRows - 1 : std::max(visIdx - 1, 0);
                            break;
                        case tachyon::KeyCode::Home:
                            if (cellMode) nextCol = 0;
                            else          nextVis = 0;
                            break;
                        case tachyon::KeyCode::End:
                            if (cellMode) nextCol = std::max(0, colCount - 1);
                            else          nextVis = totalRows - 1;
                            break;
                        case tachyon::KeyCode::PageUp:
                            if (visIdx < 0) nextVis = firstFullVis;
                            else if (visIdx > firstFullVis) nextVis = firstFullVis;
                            else nextVis = std::max(0, visIdx - (rowsPerPage - 1));
                            break;
                        case tachyon::KeyCode::PageDown:
                            if (visIdx < 0) nextVis = lastFullVis;
                            else if (visIdx < lastFullVis) nextVis = lastFullVis;
                            else nextVis = std::min(totalRows - 1, visIdx + (rowsPerPage - 1));
                            break;
                        case tachyon::KeyCode::Space:
                        case tachyon::KeyCode::Return:
                            if (idx >= 0)
                            {
                                const auto* info = statePtr->FindTreeRow(statePtr->selectedRowID);
                                if (info && info->isOpen)
                                    { info->isOpen.Toggle(); app.guiStateManager.Interaction().SuppressHover(); return true; }
                            }
                            return false;
                        case tachyon::KeyCode::F2:
                            if (idx >= 0)
                            {
                                const auto* info = statePtr->FindTreeRow(statePtr->selectedRowID);
                                if (info && info->renameBuf)
                                {
                                    context.rename.Start(statePtr->selectedRowID,
                                                        info->renameBuf,
                                                        info->renameSeed);
                                    app.guiStateManager.Interaction().SuppressHover();
                                    return true;
                                }
                            }
                            return false;
                        case tachyon::KeyCode::Left:
                            if (cellMode) { nextCol = std::max(0, nextCol - 1); break; }
                            if (idx >= 0)
                            {
                                const auto* info = statePtr->FindTreeRow(statePtr->selectedRowID);
                                const bool isOpenBranch = (info && info->isOpen.IsOpen());
                                if (isOpenBranch) { info->isOpen.SetOpen(false); app.guiStateManager.Interaction().SuppressHover(); return true; }
                                if (info && info->depth > 0)
                                {
                                    // Walk back to the parent (nearest shallower row);
                                    // limited to the emitted window.
                                    const int myDepth = info->depth;
                                    for (int i = idx - 1; i >= 0; --i)
                                    {
                                        const tachyon::ID prevID = app.idManager.GetSubID(
                                            statePtr->internal.rowsRangeID, static_cast<uint32_t>(i));
                                        const auto* sib = statePtr->FindTreeRow(prevID);
                                        if (!sib) break;  // outside emit window
                                        if (sib->depth < myDepth) { next = i; break; }
                                    }
                                }
                            }
                            break;
                        case tachyon::KeyCode::Right:
                            if (cellMode) { nextCol = std::min(std::max(0, colCount - 1), nextCol + 1); break; }
                            if (idx >= 0)
                            {
                                const auto* info = statePtr->FindTreeRow(statePtr->selectedRowID);
                                if (info && info->isOpen)
                                {
                                    if (!info->isOpen.IsOpen()) { info->isOpen.SetOpen(true); app.guiStateManager.Interaction().SuppressHover(); return true; }
                                    if (idx + 1 < totalRows)
                                    {
                                        const tachyon::ID childID = app.idManager.GetSubID(
                                            statePtr->internal.rowsRangeID, static_cast<uint32_t>(idx + 1));
                                        const auto* child = statePtr->FindTreeRow(childID);
                                        if (child && child->depth == info->depth + 1)
                                            { next = idx + 1; break; }
                                    }
                                }
                            }
                            return false;
                        default: return false;
                    }

                    // Visual keys set nextVis; tree keys (Left/Right) set `next` directly.
                    if (nextVis != visIdx && nextVis >= 0 && nextVis < totalRows)
                        next = statePtr->VisualToDataset(nextVis);

                    bool changed = false;
                    tachyon::ID newID = tachyon::ID::Invalid();
                    if (next != idx && next >= 0 && next < totalRows)
                    {
                        newID = app.idManager.GetSubID(statePtr->internal.rowsRangeID,
                                                   static_cast<uint32_t>(next));
                    }
                    if (newID != tachyon::ID::Invalid() && newID != statePtr->selectedRowID)
                    {
                        statePtr->selectedRowID = newID;
                        if (statePtr->multiSelect)
                        {
                            auto& ms = *statePtr->multiSelect;
                            ms.selectedIDs.clear();
                            ms.selectedIDs.insert(newID);
                            ms.lastClickedID = newID;
                        }
                        changed = true;
                    }
                    if (cellMode && nextCol != statePtr->selectedColumn)
                    {
                        statePtr->selectedColumn = nextCol;
                        changed = true;
                    }
                    if (changed)
                    {
                        app.guiStateManager.Interaction().SuppressHover();
                        tachyon::ElementRef rowRef = app.elementStorage.FindElementRefByID(statePtr->selectedRowID);
                        auto& scrollManagement = app.guiStateManager.GetScrollManagement();

                        // Scroll the row clear of the sticky header (top) and the
                        // H-scrollbar overlay (bottom, when shown).
                        const int32_t headerH = statePtr->internal.hasHeaders
                            ? std::max<int32_t>(1, statePtr->internal.actualRowHeight)
                            : 0;
                        const int32_t hPad    = hOverflow
                            ? app.theme.scrollbarThickness : 0;
                        if (rowRef != tachyon::ElementRef::Invalid())
                        {
                            // Inflate the target by the header (top) and scrollbar (bottom).
                            const auto& rrect = app.elementStorage.GetElementRectUnsafe(rowRef).rect;
                            tachyon::IntRect target = rrect;
                            target.y -= headerH;
                            target.h += headerH + hPad;
                            scrollManagement.MakeRectVisibleHierarchically(
                                app.elementStorage, target, rowRef);
                        }
                        else if (statePtr->internal.rowsRangeID != tachyon::ID::Invalid()
                                 && statePtr->internal.actualRowHeight > 0
                                 && statePtr->internal.bodyID != tachyon::ID::Invalid())
                        {
                            // Row not emitted: scroll by its VISUAL position (sorting
                            // makes dataset index differ from scroll row).
                            const int datasetIdx = (newID.GetMode() == tachyon::IDMode::SubRange)
                                ? static_cast<int>(newID.value.subRangeParts.index) : 0;
                            const int rowIdx = statePtr->DatasetToVisual(datasetIdx);
                            if (rowIdx < 0) return true;  // not in dataset; nothing to scroll to
                            // Target row content-Y (includes the sticky header).
                            const int32_t rowTopContent = headerH + rowIdx * rh;
                            const int32_t rowBotContent = rowTopContent + rh;
                            // Apply to every section body (frozen tables stay in sync) and
                            // to internal.bodyID, VirtualTable's canonical scroll-Y, so it takes
                            // effect this frame. Clamp against real layout rects: arithmetic
                            // alone misses accumulated row gaps.
                            int32_t writtenY = 0;
                            bool anyChange = false;
                            const int n = statePtr->internal.sectionCount;
                            for (int i = 0; i < n; i++)
                            {
                                const tachyon::ID sid = statePtr->SectionBodyID(i);
                                if (sid == tachyon::ID::Invalid()) continue;
                                auto sref = app.elementStorage.FindElementRefByID(sid);
                                if (!sref.IsValid()) continue;
                                const auto& srect = app.elementStorage.GetElementRectUnsafe(sref);

                                auto h = scrollManagement.GetOrCreateScrollOffsetHandle(sid);
                                const int2 cur = scrollManagement.GetScrollOffset(h);
                                int32_t newY = cur.y;
                                const int32_t visibleTop = -cur.y + headerH;
                                const int32_t visibleBot = -cur.y + innerH - hPad;
                                if (rowTopContent < visibleTop)
                                    newY = -(rowTopContent - headerH);
                                else if (rowBotContent > visibleBot)
                                {
                                    // Overshoot; the clamp below lands on max scroll.
                                    newY = std::numeric_limits<int32_t>::min() / 2;
                                }
                                const int2 clamped = LayoutHelpers::ClampScrollOffsetToContent(
                                    int2{ cur.x, newY }, srect);
                                if (clamped != cur)
                                {
                                    scrollManagement.SetScrollOffset(h, clamped);
                                    anyChange = true;
                                }
                                writtenY = clamped.y;
                            }
                            if (anyChange && statePtr->internal.bodyID != tachyon::ID::Invalid())
                            {
                                auto bh = scrollManagement.GetOrCreateScrollOffsetHandle(statePtr->internal.bodyID);
                                const int2 bcur = scrollManagement.GetScrollOffset(bh);
                                if (bcur.y != writtenY)
                                    scrollManagement.SetScrollOffset(bh, int2{ 0, writtenY });
                            }
                        }
                    }
                    return changed;
                }

                default: break;
            }
            return false;
        };
    }


    // One row-backdrop handler shared by every row; the row ID is the event's
    // element ID. With state->rowDragDrop set it also handles drag-and-drop with
    // Before/Inside/After zones (same contract as MakeTreeRowDragDropHandler).
    tachyon::EventHandler BuildRowBackdropHandler(GUIApplication& app, Context& context, TableState* state,
                                                              tachyon::ID containerID)
    {
        return [&context, &app, state, containerID](ElementEvent&& event) -> bool
        {
            const tachyon::ID rowID = event.id;
            ItemDragDropConfig* dd = state->rowDragDrop;
            const bool dragDropEnabled = (dd && dd->payloadType != 0);

            // With drag-and-drop, selection is deferred to MouseUp
            // (TableState::internal.pendingRowClick) and dropped if a drag starts.

            // Selection shared by the immediate (MouseDown) and deferred (MouseUp) paths.
            auto applyClickSelection = [&](tachyon::ID id, tachyon::KeyModifier mods) {
                const bool ctrlSel  = (mods & tachyon::KeyModifier::Control) != tachyon::KeyModifier::None;
                const bool shiftSel = (mods & tachyon::KeyModifier::Shift)   != tachyon::KeyModifier::None;
                if (state->multiSelect)
                {
                    auto& ms = *state->multiSelect;
                    if (shiftSel && ms.lastClickedID != tachyon::ID::Invalid())
                    {
                        const bool anchorRanged  = ms.lastClickedID.GetMode() == tachyon::IDMode::SubRange;
                        const bool currentRanged = id.GetMode() == tachyon::IDMode::SubRange;
                        if (anchorRanged && currentRanged
                            && state->internal.rowsRangeID != tachyon::ID::Invalid())
                        {
                            const int anchorDs = static_cast<int>(ms.lastClickedID.value.subRangeParts.index);
                            const int currDs   = static_cast<int>(id.value.subRangeParts.index);
                            const int anchorVis = state->DatasetToVisual(anchorDs);
                            const int currVis   = state->DatasetToVisual(currDs);
                            if (anchorVis >= 0 && currVis >= 0)
                            {
                                const int firstVis = std::min(anchorVis, currVis);
                                const int lastVis  = std::max(anchorVis, currVis);
                                if (!ctrlSel) ms.selectedIDs.clear();
                                for (int v = firstVis; v <= lastVis; ++v)
                                {
                                    const int ds = state->VisualToDataset(v);
                                    ms.selectedIDs.insert(app.idManager.GetSubID(
                                        state->internal.rowsRangeID, static_cast<uint32_t>(ds)));
                                }
                            }
                        }
                    }
                    else if (ctrlSel)
                    {
                        if (ms.selectedIDs.count(id)) ms.selectedIDs.erase(id);
                        else                          ms.selectedIDs.insert(id);
                        ms.lastClickedID = id;
                    }
                    else
                    {
                        ms.selectedIDs.clear();
                        ms.selectedIDs.insert(id);
                        ms.lastClickedID = id;
                    }
                    state->selectedRowID = id;
                }
                else
                {
                    state->selectedRowID = id;
                }
            };

            // ---- MouseUp: resolve a deferred click selection, if any ----
            if (event.type == tachyon::EventType::MouseUp && event.state.LeftReleased())
            {
                PendingRowClick& pending = state->internal.pendingRowClick;
                if (pending.Release(event) == PointerDrag::Ended::Click && dragDropEnabled)
                    applyClickSelection(rowID, pending.before);
                // Always clear on any LeftReleased - the click is over.
                pending = {};
                return false;
            }

            // ---- Drag-and-drop event branches (only when enabled) ----
            // MouseDown (selection + drag prime) is handled below.
            if (dragDropEnabled && event.type != tachyon::EventType::MouseDown)
            {
                auto computeZone = [&](const tachyon::IntRect& rect) -> TreeDropPosition
                {
                    if (dd->dropInsideOnly) return TreeDropPosition::InsideLast;
                    // rect is in layout space - convert cursor through any
                    // ancestor contentTransform first.
                    const int32_t cursorY = event.LocalCursor(app.elementStorage).y;
                    int relY = cursorY - rect.position.y;
                    int h    = rect.size.y;
                    if (h <= 0) return TreeDropPosition::None;
                    const auto* info = state->FindTreeRow(rowID);
                    const bool branch = info && info->hasChildren;
                    if (branch)
                    {
                        // Branch zones (thirds):
                        //   top    -> Before
                        //   middle -> InsideLast (append child)
                        //   bottom -> Inside (prepend child) when open, After when closed
                        const bool openBranch = info->isOpen.IsOpen();
                        if (relY <  h / 3)      return TreeDropPosition::Before;
                        if (relY < (2 * h) / 3) return TreeDropPosition::InsideLast;
                        return openBranch ? TreeDropPosition::Inside
                                          : TreeDropPosition::After;
                    }
                    if (relY < h / 2)      return TreeDropPosition::Before;
                    return TreeDropPosition::After;
                };

                // A gap between two rows has one drop line. Below this row is the same place
                // as above the next one when the next row is where the drop goes: a sibling
                // after this row, or an open branch's first child. Then it's the next row's
                // Before.
                struct DropTarget { tachyon::ID rowID; TreeDropPosition position; int depth; };
                auto resolveTarget = [&](TreeDropPosition pos) -> DropTarget
                {
                    const auto* info  = state->FindTreeRow(rowID);
                    const int   depth = info ? info->depth : 0;
                    if ((pos != TreeDropPosition::After && pos != TreeDropPosition::Inside)
                        || rowID.GetMode() != tachyon::IDMode::SubRange)
                        return { rowID, pos, depth };
                    const int vis = state->DatasetToVisual(int(rowID.value.subRangeParts.index));
                    if (vis < 0 || vis + 1 >= state->internal.totalRowCount)
                        return { rowID, pos, depth };
                    const tachyon::ID next = state->RowIDInRange(state->VisualToDataset(vis + 1));
                    const auto* nextInfo = state->FindTreeRow(next);
                    const int lineDepth = pos == TreeDropPosition::Inside ? depth + 1 : depth;
                    if (nextInfo && nextInfo->depth == lineDepth)
                        return { next, TreeDropPosition::Before, nextInfo->depth };
                    return { rowID, pos, depth };
                };

                // Auto-scroll near the body's top/bottom edge during a drag. Edge zones
                // start below the sticky header and above the H-scrollbar.
                auto autoScrollY = [&]() {
                    if (state->internal.sectionCount <= 0) return;
                    const tachyon::ID body0 = state->SectionBodyID(0);
                    if (body0 == tachyon::ID::Invalid()) return;
                    auto bodyRef = app.elementStorage.FindElementRefByID(body0);
                    if (!bodyRef.IsValid()) return;
                    const auto& bodyRect = app.elementStorage.GetElementRectUnsafe(bodyRef);
                    const int kEdgeZoneHeight     = app.styleManager.Px(30);
                    const int kAutoScrollPerEvent = app.styleManager.Px(12);
                    const int32_t headerH = state->internal.hasHeaders
                        ? std::max<int32_t>(0, state->internal.actualRowHeight) : 0;
                    const int32_t hPad    = state->internal.anyHorzOverflow
                        ? app.theme.scrollbarThickness : 0;
                    // bodyRect.innerRect is layout-space - convert cursor too.
                    const int32_t mouseY    = event.LocalCursor(app.elementStorage).y;
                    const int32_t innerTop  = bodyRect.innerRect.y + headerH;
                    const int32_t innerBot  = bodyRect.innerRect.y + bodyRect.innerRect.h - hPad;
                    int32_t scrollDelta = 0;
                    if (mouseY < innerTop + kEdgeZoneHeight)
                        scrollDelta = +kAutoScrollPerEvent;   // content moves down (offset toward 0)
                    else if (mouseY > innerBot - kEdgeZoneHeight)
                        scrollDelta = -kAutoScrollPerEvent;
                    if (scrollDelta == 0) return;

                    auto& sm = app.guiStateManager.GetScrollManagement();
                    const int n = state->internal.sectionCount;
                    for (int i = 0; i < n; i++)
                    {
                        const tachyon::ID sid = state->SectionBodyID(i);
                        if (sid == tachyon::ID::Invalid()) continue;
                        auto sref = app.elementStorage.FindElementRefByID(sid);
                        if (!sref.IsValid()) continue;
                        const auto& srect = app.elementStorage.GetElementRectUnsafe(sref);
                        auto h = sm.GetOrCreateScrollOffsetHandle(sid);
                        const int2 cur = sm.GetScrollOffset(h);
                        const int2 requested { cur.x, cur.y + scrollDelta };
                        const int2 clamped = LayoutHelpers::ClampScrollOffsetToContent(requested, srect);
                        if (clamped != cur) sm.SetScrollOffset(h, clamped);
                    }
                };

                switch (event.type)
                {
                    case tachyon::EventType::MouseMove:
                    {
                        if ((event.state.buttons & tachyon::MouseButtons::Left) == tachyon::MouseButtons::None) break;
                        app.guiStateManager.Drag().UpdateFromInput(event.state);
                        // A real drag cancels the deferred click selection: the drag manager has
                        // decided it, so the press is a drag at any distance.
                        if (app.guiStateManager.Drag().GetDraggedID() == rowID)
                            state->internal.pendingRowClick.Move(event, 0);
                        return app.guiStateManager.Drag().GetDraggedID() == rowID;
                    }
                    case tachyon::EventType::DragEnter:
                    case tachyon::EventType::DragOver:
                    {
                        if (event.state.dragPayloadType != dd->payloadType) return false;
                        if (!event.rect) return true;
                        autoScrollY();
                        // No indicator on the row being dragged itself, nor on
                        // rows that refuse this payload (canDrop).
                        if (event.state.dragSourceID == rowID
                            || (dd->canDrop && !dd->canDrop(event.state.dragPayloadValue, rowID)))
                        {
                            if (context.treeDrop.targetRowID == rowID) context.treeDrop = {};
                            return true;
                        }
                        const DropTarget target = resolveTarget(computeZone(event.rect->rect));
                        if (target.rowID == event.state.dragSourceID)   // right above the dragged row: it stays
                        {
                            context.treeDrop = {};
                            return true;
                        }
                        context.treeDrop.targetRowID  = target.rowID;
                        context.treeDrop.position     = target.position;
                        context.treeDrop.targetDepth  = target.depth;
                        return true;
                    }
                    case tachyon::EventType::DragOut:
                    {
                        if (event.state.dragPayloadType != dd->payloadType) return false;
                        if (context.treeDrop.targetRowID == rowID) context.treeDrop = {};
                        return true;
                    }
                    case tachyon::EventType::Drop:
                    {
                        if (event.state.dragPayloadType != dd->payloadType) return false;
                        if (event.state.dragSourceID == rowID) { context.treeDrop = {}; return true; }
                        if (dd->canDrop && !dd->canDrop(event.state.dragPayloadValue, rowID))
                        {
                            context.treeDrop = {};
                            return true;
                        }
                        const DropTarget target = resolveTarget(event.rect
                            ? computeZone(event.rect->rect)
                            : TreeDropPosition::None);
                        if (target.position != TreeDropPosition::None && dd->onReorder)
                            dd->onReorder(event.state.dragPayloadValue, target.rowID, target.position);
                        context.treeDrop = {};
                        return true;
                    }
                    default: break;
                }
                return false;
            }

            if (event.type != tachyon::EventType::MouseDown) return false;
            if (!event.state.LeftPressed()) return false;

            // One tracker for double-click (toggle branch; in row mode the tree cell shares
            // rowID, so it lands here) and slow re-click (rename).
            const auto clickInfo = state->internal.rowClickTracker.Update(rowID);
            const bool  sameDbl = clickInfo.sameAsPrevious;
            const float dblMs   = clickInfo.elapsedMs;
            const bool wasSelected = (state->selectedRowID == rowID)
                || (state->multiSelect && state->multiSelect->selectedIDs.count(rowID) > 0);

            const bool ctrl  = (event.state.modifiers & tachyon::KeyModifier::Control) != tachyon::KeyModifier::None;
            const bool shift = (event.state.modifiers & tachyon::KeyModifier::Shift)   != tachyon::KeyModifier::None;
            const bool ctrlShift = ctrl && shift;

            const auto* info = state->FindTreeRow(rowID);
            const bool hasRename = (info && info->renameBuf);

            // Ctrl+Shift+Click - start rename. Don't touch focus here:
            // next frame's TreeItemRenameCheck moves focus to the editor.
            if (hasRename && ctrlShift)
            {
                context.rename.Start(rowID, info->renameBuf, info->renameSeed);
                state->internal.rowClickTracker.Reset();
                return true;
            }

            // Double-click -> caller's row handler (if set) else toggle tree branch.
            if (sameDbl && dblMs < DoubleClickMilliseconds())
            {
                if (state->onRowDoubleClick)
                {
                    state->onRowDoubleClick(rowID);
                    state->internal.rowClickTracker.Reset();
                    if (!context.rename.firstFrame) context.rename.Cancel();
                    return true;
                }
                if (info && info->isOpen)
                {
                    info->isOpen.Toggle();
                    state->internal.rowClickTracker.Reset();
                    if (!context.rename.firstFrame) context.rename.Cancel();
                    return true;
                }
            }

            // Slow re-click (after a double-click would have ended, within 3 s) on a selected
            // renameable row -> rename.
            // Off with drag-and-drop (it would fire before the drag threshold);
            // F2 and Ctrl+Shift+Click still work.
            if (hasRename && wasSelected && sameDbl
                && dblMs >= std::max(500.0f, DoubleClickMilliseconds()) && dblMs < 3000.0f
                && !dragDropEnabled)
            {
                context.rename.Start(rowID, info->renameBuf, info->renameSeed);
                state->internal.rowClickTracker.Reset();
                return true;
            }

            // Plain click cancels rename (not on its activation frame).
            if (!context.rename.firstFrame) context.rename.Cancel();

            TakeFocus(app.guiStateManager, containerID);
            app.guiStateManager.Interaction().SetClicked(rowID);

            if (dragDropEnabled)
            {
                // Defer selection to MouseUp so a drag doesn't select the source row.
                state->internal.pendingRowClick.Press(event, app.elementStorage, app.guiStateManager, event.state.modifiers,
                                                      { .focus = false, .capture = false });

                // Prime a drag (inlined: Chain stops at our `return true`).
                uintptr_t payloadValue = dd->getPayload ? dd->getPayload(rowID) : 0;
                app.guiStateManager.Drag().Begin(rowID, dd->payloadType, payloadValue,
                                             event.state.screenPos, std::any(),
                                             dd->visualizer);
            }
            else
            {
                // No drag-and-drop -> select immediately on MouseDown.
                applyClickSelection(rowID, event.state.modifiers);
            }
            return true;
        };
    }
}
