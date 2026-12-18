#include <gui_views/gui_views.h>
#include <gui_views/controls_table_internal.h>
#include <gui_views/gui_table_helpers.h>

#include <algorithm>
#include <cstdint>

namespace tachyon::views
{


    // ---------------------------------------------------------------------------
    // GridView
    // ---------------------------------------------------------------------------

    bool BeginGridView(GUIApplication& app, Context& context, ID id, int* selectedIndex, StyleRef style,
                                    MultiSelectState* multiSelect,
                                    ItemDragDropConfig* dragDrop,
                                    LayoutOverride&& constraints)
    {
        context.gridViewState = {};
        context.gridViewState.containerID   = id;
        context.gridViewState.selectedIndex = selectedIndex;
        context.gridViewState.multiSelect   = multiSelect;
        context.gridViewState.dragDrop      = dragDrop;
        // A slow second click on a selected item renames it, as in the virtual grid. One
        // tracker serves every such grid: a click elsewhere ends a pair of clicks anyway.
        context.gridViewState.clickTracker       = &context.gridItemClickTracker;
        context.gridViewState.pendingRenameClick = &context.gridPendingRenameClick;

        if (multiSelect)
            multiSelect->orderedItemIDs.clear();

        // Capture pointers for the container keyboard handler
        int* selIdx = selectedIndex;

        tachyon::Element container{};
        container.id       = id;
        container.styleRef = style;
        container.state    = app.guiStateManager.GetCurrentState(id);
        container.eventHandler = [&context, &app, id, selIdx, multiSelect](ElementEvent&& event) -> bool
        {
            switch (event.type)
            {
                case tachyon::EventType::MouseDown:
                    if (!event.state.LeftPressed()) break;
                    TakeFocus(app.guiStateManager, event.id);
                    return true;

                case tachyon::EventType::KeyDown:
                {
                    // F2 renames the selected item: the last one clicked with multi-select.
                    if (event.state.lastKey == tachyon::KeyCode::F2)
                    {
                        tachyon::ID target = tachyon::ID::Invalid();
                        if (multiSelect)
                            target = multiSelect->lastClickedID;
                        else if (selIdx && *selIdx >= 0)
                        {
                            // The items are the grid's children, in order.
                            const ElementRef containerRef = app.elementStorage.FindElementRefByID(id);
                            const auto       children     = app.elementStorage.GetChildRange(containerRef);
                            if (uint32_t(*selIdx) < children.Size())
                                target = app.elementStorage.GetElementUnsafe(
                                    ElementRef{ containerRef.depth + 1, children.begin + uint32_t(*selIdx) }).id;
                        }
                        auto it = context.gridItemRenameByID.find(target);
                        if (it != context.gridItemRenameByID.end() && it->second.renameBuf)
                        {
                            context.rename.Start(target, it->second.renameBuf, it->second.renameSeed);
                            return true;
                        }
                        break;
                    }
                    if (!selIdx) break;

                    // Compute grid dimensions from laid-out child rects
                    auto containerRef = app.elementStorage.FindElementRefByID(id);
                    auto childRange = app.elementStorage.GetChildRange(containerRef);
                    int total = static_cast<int>(childRange.Size());
                    if (total <= 0) break;

                    // Columns per row = items laid out on the first row (gaps and
                    // wrapping included), not innerWidth / itemWidth.
                    uint32_t childDepth = containerRef.depth + 1;
                    int cols = 1;
                    if (const auto* firstRect = app.elementStorage.GetElementRectPtr(ElementRef{childDepth, childRange.begin}))
                    {
                        while (cols < total)
                        {
                            const auto* r = app.elementStorage.GetElementRectPtr(
                                ElementRef{ childDepth, childRange.begin + static_cast<uint32_t>(cols) });
                            if (!r || r->rect.y != firstRect->rect.y) break;
                            ++cols;
                        }
                    }

                    int cur = std::clamp(*selIdx, 0, total - 1);
                    int next = cur;

                    switch (event.state.lastKey)
                    {
                        case tachyon::KeyCode::Right: next = std::min(cur + 1, total - 1); break;
                        case tachyon::KeyCode::Left:  next = std::max(cur - 1, 0); break;
                        case tachyon::KeyCode::Down:  next = std::min(cur + cols, total - 1); break;
                        case tachyon::KeyCode::Up:    next = std::max(cur - cols, 0); break;
                        default: return false;
                    }

                    if (next != cur)
                    {
                        *selIdx = next;
                        return true;
                    }
                    break;
                }

                default: break;
            }
            return false;
        };

        app.RegisterElement(std::move(container), std::move(constraints));
        app.RegisterTabStop(id);
        VERIFY(app.elementStorage.BeginChildren());
        return true;
    }

    void EndGridView(GUIApplication& app, Context& context)
    {
        VERIFY(app.elementStorage.EndChildren());
        context.gridViewState = {};
    }

    bool GridViewItem(GUIApplication& app, Context& context, ID id, const GUIContent& content,
                                   tachyon::ElementState extraState, std::string* renameBuffer,
                                   StyleRef itemStyle, LayoutOverride&& constraints)
    {
        const Styles& styles = GetStyles(app, context);
        const IconID           icon = content.icon;
        const std::string_view text = content.text;
        app.ShowContentTooltip(id, content);
        int itemIndex = context.gridViewState.nextItemIndex++;
        int* selectedIndex        = context.gridViewState.selectedIndex;
        MultiSelectState* multi   = context.gridViewState.multiSelect;
        tachyon::ID containerID       = context.gridViewState.containerID;
        ItemDragDropConfig* dd    = context.gridViewState.dragDrop;
        DoubleClickTracker* clickTracker = context.gridViewState.clickTracker;
        tachyon::ID* pendingRename    = context.gridViewState.pendingRenameClick;

        bool selected = false;
        if (multi)
            selected = multi->selectedIDs.count(id) > 0;
        else if (selectedIndex)
            selected = *selectedIndex == itemIndex;

        StyleRef style = (itemStyle != StyleRef{}) ? itemStyle : styles.gridViewItemStyleRef;

        // Record the rename binding for the F2 / Ctrl+Shift+Click / slow re-click triggers.
        if (renameBuffer)
        {
            auto& info = context.gridItemRenameByID[id];
            info.renameBuf = renameBuffer;
            info.renameSeed.assign(text);
        }

        // Renaming: the cell becomes [icon, one-line inline editor], laid out like the
        // item's icon placement. Not selectable / draggable while editing.
        if (renameBuffer && context.rename.isActive && context.rename.targetID == id)
        {
            if (multi)
                multi->orderedItemIDs.push_back(id);

            const VisualTextStyle* vts =
                app.styleManager.GetVisualTextStyle(style.visualTextStyleIndex, tachyon::ElementState::None);
            const bool iconBeside = vts && (vts->iconSide == IconSide::Left
                                         || vts->iconSide == IconSide::Right);
            const int32_t iconSize = (vts && vts->iconSize > 0) ? vts->iconSize : app.styleManager.Px(16);

            // The parts' IDs under the item's own, so they don't depend on what came before.
            [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);
            const tachyon::ID boxID      = app.idManager.AllocateDynamicID("rename_box");
            const tachyon::ID iconElemID = app.idManager.AllocateDynamicID("rename_icon");
            if (pushed) (void)app.idManager.PopParent();
            tachyon::Element box{};
            box.id       = boxID;
            box.styleRef = iconBeside ? styles.gridViewRenameListItemStyleRef
                                      : styles.gridViewRenameItemStyleRef;
            box.state    = app.guiStateManager.GetCurrentState(boxID);
            auto boxRes = app.elementStorage.Add(std::move(box), std::move(constraints));
            VERIFY(boxRes.status);
            VERIFY(app.windowRegistry.Add(boxRes.ref));
            VERIFY(app.elementStorage.BeginChildren());

            if (icon != IconID::Invalid)
            {
                tachyon::Element icn{};
                icn.id       = iconElemID;
                icn.iconID   = icon;
                icn.flags    = tachyon::ElementFlags::NoInput;
                icn.styleRef = styles.gridViewRenameIconStyleRef;
                icn.state    = app.guiStateManager.GetCurrentState(iconElemID);
                auto icnRes = app.elementStorage.Add(std::move(icn),
                    LayoutOverride{}.Size(Pixels{ iconSize }, Pixels{ iconSize }).NoGrow().NoShrink());
                VERIFY(icnRes.status);
                VERIFY(app.windowRegistry.Add(icnRes.ref));
            }

            TreeItemRenameCheck(app, context, id, renameBuffer,
                                iconBeside ? styles.treeTableTextEditStyleRef
                                           : styles.gridViewRenameEditStyleRef);

            VERIFY(app.elementStorage.EndChildren());
            return false;
        }

        if (selected) app.guiStateManager.Construction().PushSelected();

        tachyon::Element item{};
        item.id       = id;
        item.state    = app.guiStateManager.GetCurrentState(id) | extraState;
        // The item a drag would drop into stands out: shown as pressed (:active).
        if (dd && dd->payloadType != 0 && app.guiStateManager.Drag().IsDropTargetFor(id, dd->payloadType)
            && (!dd->canDrop || dd->canDrop(app.guiStateManager.Drag().GetPayloadValue(), id)))
            item.state |= tachyon::ElementState::Active;
        item.styleRef = style;
        item.iconID   = icon;
        item.textID   = app.textSystem->RegisterText(id, icon, text, style, item.state);

        item.eventHandler = [&app, &context, containerID, id, itemIndex, selectedIndex, multi, dd,
                             clickTracker, pendingRename, onOpen = context.gridViewState.onOpen,
                             wasSelected = selected, canRename = (renameBuffer != nullptr)]
            (ElementEvent&& event) -> bool
        {
            switch (event.type)
            {
                case tachyon::EventType::MouseDown:
                {
                    if (!event.state.LeftPressed()) break;

                    bool ctrl  = (event.state.modifiers & tachyon::KeyModifier::Control) != tachyon::KeyModifier::None;
                    bool shift = (event.state.modifiers & tachyon::KeyModifier::Shift) != tachyon::KeyModifier::None;

                    // Ctrl+Shift+Click - start rename (same as table rows).
                    if (canRename && ctrl && shift)
                    {
                        auto it = context.gridItemRenameByID.find(id);
                        if (it != context.gridItemRenameByID.end() && it->second.renameBuf)
                        {
                            context.rename.Start(id, it->second.renameBuf, it->second.renameSeed);
                            if (clickTracker) clickTracker->Reset();
                            return true;
                        }
                    }

                    // Slow re-click on a selected item arms a rename, started on MouseUp
                    // so dragging a selected item never opens an editor.
                    if (clickTracker && pendingRename)
                    {
                        const auto clickInfo = clickTracker->Update(id);
                        *pendingRename = (canRename && wasSelected && !ctrl && !shift && clickInfo.IsSlowSecondClick())
                                       ? id : tachyon::ID::Invalid();
                        // A double-click opens it (once selected, below); a third click starts over.
                        if (onOpen && *onOpen && !ctrl && !shift && clickInfo.sameAsPrevious
                            && clickInfo.elapsedMs < DoubleClickMilliseconds())
                        {
                            clickTracker->Reset();
                            (*onOpen)(id);
                        }
                    }

                    if (multi)
                    {
                        if (shift && multi->lastClickedID != tachyon::ID::Invalid())
                        {
                            const tachyon::ID anchor = multi->lastClickedID;
                            const bool sameRange = anchor.GetMode() == tachyon::IDMode::SubRange && id.GetMode() == tachyon::IDMode::SubRange &&
                                anchor.value.subRangeParts.parentHashValue == id.value.subRangeParts.parentHashValue;
                            const auto& ordered = multi->orderedItemIDs;
                            auto itAnchor  = std::find(ordered.begin(), ordered.end(), anchor);
                            auto itCurrent = std::find(ordered.begin(), ordered.end(), id);

                            if (sameRange)
                            {
                                // Virtual grid: every item is a sub-ID of one range, so the range
                                // comes from the indices, even when the anchor isn't emitted.
                                if (!ctrl)
                                    multi->selectedIDs.clear();
                                const uint64_t a  = anchor.value.subRangeParts.index;
                                const uint64_t b  = id.value.subRangeParts.index;
                                for (uint64_t i = std::min(a, b); i <= std::max(a, b); ++i)
                                {
                                    tachyon::ID item = id;
                                    item.value.subRangeParts.index = i;
                                    multi->selectedIDs.insert(item);
                                }
                            }
                            else if (itAnchor != ordered.end() && itCurrent != ordered.end())
                            {
                                if (!ctrl)
                                    multi->selectedIDs.clear();
                                auto first = std::min(itAnchor, itCurrent);
                                auto last  = std::max(itAnchor, itCurrent);
                                for (auto it = first; it <= last; ++it)
                                    multi->selectedIDs.insert(*it);
                            }
                            // Don't update lastClickedID on Shift+Click
                        }
                        else if (ctrl)
                        {
                            if (multi->selectedIDs.count(id)) multi->selectedIDs.erase(id);
                            else multi->selectedIDs.insert(id);
                            multi->lastClickedID = id;
                        }
                        else
                        {
                            multi->selectedIDs.clear();
                            multi->selectedIDs.insert(id);
                            multi->lastClickedID = id;
                        }
                    }
                    else if (selectedIndex)
                    {
                        *selectedIndex = itemIndex;
                    }

                    TakeFocus(app.guiStateManager, containerID);
                    app.guiStateManager.Interaction().SetClicked(id);

                    // Prime a pending drag (promoted once past the threshold). Inlined rather
                    // than chaining MakeDragSourceHandler: Chain stops at the `return true` below.
                    if (dd && dd->payloadType != 0)
                    {
                        uintptr_t payloadValue = dd->getPayload ? dd->getPayload(id) : 0;
                        app.guiStateManager.Drag().Begin(id, dd->payloadType, payloadValue,
                                                  event.state.screenPos, std::any(),
                                                  dd->visualizer);
                    }
                    return true;
                }

                case tachyon::EventType::MouseMove:
                {
                    if (!dd || dd->payloadType == 0) break;
                    if ((event.state.buttons & tachyon::MouseButtons::Left) == tachyon::MouseButtons::None) break;
                    app.guiStateManager.Drag().UpdateFromInput(event.state);
                    // A press that became a drag doesn't rename on release, even dropped back on
                    // the item: the drop ends the drag before the item sees its MouseUp.
                    if (pendingRename && *pendingRename == id && app.guiStateManager.Drag().IsDragging())
                        *pendingRename = tachyon::ID::Invalid();
                    return app.guiStateManager.Drag().GetDraggedID() == id;
                }

                case tachyon::EventType::MouseUp:
                {
                    if (!event.state.LeftReleased()) break;
                    if (pendingRename && *pendingRename == id)
                    {
                        *pendingRename = tachyon::ID::Invalid();
                        // A promoted drag supersedes the armed rename.
                        if (!app.guiStateManager.Drag().IsDragging())
                        {
                            auto it = context.gridItemRenameByID.find(id);
                            if (it != context.gridItemRenameByID.end() && it->second.renameBuf)
                            {
                                context.rename.Start(id, it->second.renameBuf, it->second.renameSeed);
                                return true;
                            }
                        }
                    }
                    break;
                }

                default: break;
            }
            return false;
        };

        // Track item ID for Shift+Click range selection
        if (multi)
            multi->orderedItemIDs.push_back(id);

        // The drop target only handles drag events, so chaining it after MouseDown is safe.
        if (dd && dd->payloadType != 0)
        {
            auto capturedID = id;
            item.eventHandler = tachyon::Chain(std::move(item.eventHandler),
                tachyon::MakeDropTargetHandler(dd->payloadType,
                    [dd, capturedID](uintptr_t payloadValue, tachyon::ID /*sourceID*/) {
                        if (dd->onDrop) dd->onDrop(payloadValue, capturedID);
                    },
                    [dd, capturedID](uintptr_t payloadValue) {
                        return !dd->canDrop || dd->canDrop(payloadValue, capturedID);
                    }));
        }

        auto addRes = app.elementStorage.Add(std::move(item), std::move(constraints));
        VERIFY(addRes.status);
        VERIFY(app.windowRegistry.Add(addRes.ref));

        if (selected) app.guiStateManager.Construction().PopSelected();
        return app.guiStateManager.Interaction().HasBeenClicked(id);
    }

    // ---------------------------------------------------------------------------
    // VirtualGridView - GridViewItems in a virtualized, self-scrolling viewport.
    // Only visible rows are emitted; spacers stand in for the rest so the
    // content height (and scrollbar) spans the whole grid.
    // ---------------------------------------------------------------------------
    void VirtualGridView(GUIApplication& app, Context& context, ID id, GridViewVirtualState& vstate,
                                         int itemCount, int2 cellSize,
                                         const std::function<void(int index, ID itemID)>& generateItem,
                                         int* selectedIndex,
                                         MultiSelectState* multiSelect,
                                         ItemDragDropConfig* dragDrop,
                                         StyleRef scrollStyle,
                                         StyleRef rowStyle,
                                         LayoutOverride&& constraints)
    {
        const Styles& styles = GetStyles(app, context);
        if (scrollStyle == StyleRef{}) scrollStyle = styles.gridViewScrollStyleRef;
        if (rowStyle    == StyleRef{}) rowStyle    = styles.gridViewRowStyleRef;

        // Per-frame state read by GridViewItem (selection / drag-drop / id).
        context.gridViewState = {};
        context.gridViewState.containerID        = id;
        context.gridViewState.selectedIndex      = selectedIndex;
        context.gridViewState.multiSelect        = multiSelect;
        context.gridViewState.dragDrop           = dragDrop;
        context.gridViewState.clickTracker       = &vstate.internal.itemClickTracker;
        context.gridViewState.pendingRenameClick = &vstate.internal.pendingRenameClick;
        context.gridViewState.onOpen             = &vstate.onOpen;
        if (multiSelect)
            multiSelect->orderedItemIDs.clear();

        // Wheel-scroll and the scrollbar both need the scroll-offset handle to exist.
        auto& scrollManagement = app.guiStateManager.GetScrollManagement();
        (void)scrollManagement.GetOrCreateScrollOffsetHandle(id);

        const LayoutStyle* rowLayout = app.styleManager.GetLayoutStyle(rowStyle.layoutStyleIndex);
        const int kGap                = rowLayout ? rowLayout->layoutData.flex.gap : 0;
        constexpr int kBufferRows     = 2;

        const int cellW     = std::max(1, cellSize.x);
        const int cellH     = std::max(1, cellSize.y);
        const int colStride = cellW + kGap;
        const int rowStride = cellH + kGap;

        // Column/row counts from last frame's viewport, minus the scrollbar gutter when overflowing.
        const int viewW = vstate.lastViewportW;
        const int viewH = vstate.lastViewportH;
        auto colsForWidth = [&](int w) { return std::max(1, (w + kGap) / colStride); };
        int availW    = viewW;
        int cols      = colsForWidth(availW);
        int totalRows = (itemCount + cols - 1) / cols;
        const int scrollbarThickness = app.theme.scrollbarThickness;
        if (static_cast<int64_t>(totalRows) * rowStride > viewH && viewW > scrollbarThickness)
        {
            availW    = viewW - scrollbarThickness;
            cols      = colsForWidth(availW);
            totalRows = (itemCount + cols - 1) / cols;
        }

        // Cell widths that exactly fill the row: leftover pixels are spread by floor-boundary
        // rounding, so resizing grows one cell at a time. colBound(k) is column k's left edge;
        // the per-column width is published right before each generateItem call. Fewer items
        // than a row holds: they keep their own width, not a share of the room beside them.
        const bool fillsRow = itemCount >= cols;
        const int  contentW = fillsRow ? std::max(0, availW - (cols - 1) * kGap) : cols * cellW;
        auto colBound = [contentW, cols](int k)
        { return static_cast<int>((int64_t)k * contentW / cols); };
        vstate.cellStretchedW = std::max(cellW, contentW / cols);
        vstate.internal.cols          = cols;
        vstate.internal.rowStride     = rowStride;
        vstate.internal.cellH         = cellH;

        int scrollY = 0;
        {
            const auto handle = scrollManagement.GetScrollOffsetHandle(id);
            if (scrollManagement.IsScrollOffsetHandleValid(handle))
                scrollY = -scrollManagement.GetScrollOffset(handle).y; // negative offset = scrolled down
        }
        const auto range = tachyon::views::TableHelpers::ComputeVirtualRowRange(
            scrollY, viewH, rowStride, totalRows, kBufferRows);
        const int firstRow = range.firstVisible;
        const int lastRow  = range.lastVisible;

        // ---- Scroll container ------------------------------------------------
        tachyon::Element container{};
        container.id       = id;
        container.styleRef = scrollStyle;
        container.state    = app.guiStateManager.GetCurrentState(id);
        container.eventHandler =
            [&context, &app, selectedIndex, multiSelect, itemCount, vsPtr = &vstate](ElementEvent&& event) -> bool
            {
                switch (event.type)
                {
                    case tachyon::EventType::MouseDown:
                        if (!event.state.LeftPressed()) break;
                        TakeFocus(app.guiStateManager, event.id);
                        return true;

                    case tachyon::EventType::KeyDown:
                    {
                        // F2 - rename the selected item (only while it's within the emitted window).
                        if (event.state.lastKey == tachyon::KeyCode::F2)
                        {
                            tachyon::ID target = tachyon::ID::Invalid();
                            if (multiSelect)
                                target = multiSelect->lastClickedID;
                            else if (selectedIndex && *selectedIndex >= 0
                                     && vsPtr->internal.itemsRangeID != tachyon::ID::Invalid())
                                target = app.idManager.GetSubID(vsPtr->internal.itemsRangeID,
                                                            static_cast<uint32_t>(*selectedIndex));
                            auto it = context.gridItemRenameByID.find(target);
                            if (it != context.gridItemRenameByID.end() && it->second.renameBuf)
                            {
                                context.rename.Start(target, it->second.renameBuf, it->second.renameSeed);
                                return true;
                            }
                            break;
                        }
                        // Enter opens the selected item.
                        const tachyon::KeyCode key = event.state.lastKey;
                        if ((key == tachyon::KeyCode::Return || key == tachyon::KeyCode::Return2 || key == tachyon::KeyCode::KeyPadEnter)
                            && vsPtr->onOpen)
                        {
                            tachyon::ID target = tachyon::ID::Invalid();
                            if (multiSelect)
                                target = multiSelect->selectedIDs.count(multiSelect->lastClickedID) ? multiSelect->lastClickedID : tachyon::ID::Invalid();
                            else if (selectedIndex && *selectedIndex >= 0 && *selectedIndex < itemCount
                                     && vsPtr->internal.itemsRangeID != tachyon::ID::Invalid())
                                target = app.idManager.GetSubID(vsPtr->internal.itemsRangeID, static_cast<uint32_t>(*selectedIndex));
                            if (target == tachyon::ID::Invalid())
                                break;
                            vsPtr->onOpen(target);
                            return true;
                        }
                        if (!selectedIndex || itemCount <= 0) break;
                        const int navCols = std::max(1, vsPtr->internal.cols);
                        const int cur  = std::clamp(*selectedIndex, 0, itemCount - 1);
                        int       next = cur;
                        switch (event.state.lastKey)
                        {
                            case tachyon::KeyCode::Right: next = std::min(cur + 1, itemCount - 1); break;
                            case tachyon::KeyCode::Left:  next = std::max(cur - 1, 0); break;
                            case tachyon::KeyCode::Down:  next = std::min(cur + navCols, itemCount - 1); break;
                            case tachyon::KeyCode::Up:    next = std::max(cur - navCols, 0); break;
                            default: return false;
                        }
                        if (next == cur) break;
                        *selectedIndex = next;

                        // Scroll the new item's row into view; it may lie outside the
                        // virtualization window, so work from the row pitch, not an element.
                        auto& sm = app.guiStateManager.GetScrollManagement();
                        const auto handle = sm.GetOrCreateScrollOffsetHandle(event.id);
                        const int2 offset = sm.GetScrollOffset(handle);
                        const int  top    = (next / navCols) * vsPtr->internal.rowStride;
                        const int  bottom = top + vsPtr->internal.cellH;
                        int scrollY = -offset.y;
                        if (top < scrollY)                                 scrollY = top;
                        else if (bottom > scrollY + vsPtr->lastViewportH)  scrollY = bottom - vsPtr->lastViewportH;
                        if (scrollY != -offset.y) sm.SetScrollOffset(handle, int2{ offset.x, -scrollY });
                        return true;
                    }
                    default: break;
                }
                return false;
            };

        // Background drop target: onDrop fires with the container's ID ("dropped into the view").
        if (dragDrop && dragDrop->payloadType != 0)
        {
            container.eventHandler = tachyon::Chain(std::move(container.eventHandler),
                tachyon::MakeDropTargetHandler(dragDrop->payloadType,
                    [dd = dragDrop, id](uintptr_t payloadValue, tachyon::ID /*sourceID*/) {
                        if (dd->onDrop) dd->onDrop(payloadValue, id);
                    },
                    [dd = dragDrop, id](uintptr_t payloadValue) {
                        return !dd->canDrop || dd->canDrop(payloadValue, id);
                    }));
        }
        app.RegisterElement(std::move(container), std::move(constraints));
        app.RegisterTabStop(id);

        // Capture this frame's viewport for next frame's column / row-window math.
        const auto containerRef = app.elementStorage.FindElementRefByID(id);
        if (containerRef.IsValid())
        {
            GridViewVirtualState* vs = &vstate;
            (void)app.elementStorage.AddPostLayout(containerRef,
                [vs](tachyon::PostLayoutContext& plctx)
                {
                    const auto inner = plctx.ElementInnerRect();
                    vs->lastViewportW = inner.w;
                    vs->lastViewportH = inner.h;
                });
        }

        // Scope internal dynamic IDs under `id`: the emitted row count varies with scroll and
        // would otherwise shift the IDs of later siblings. The scrollbar ID comes first so it's stable.
        (void)app.idManager.PushParent(id);
        const tachyon::ID scrollbarID = app.idManager.AllocateDynamicID("_grid_vscroll");

        // One ranged ID spans all items; an item's ID is the sub-ID at its dataset index,
        // so it's stable across frames and the index is recoverable from it.
        const uint64_t prevItemsHash = vstate.internal.itemsRangeID != tachyon::ID::Invalid()
            ? vstate.internal.itemsRangeID.value.rangedParts.hashValue : 0;
        const tachyon::ID itemsRangeID = (itemCount > 0)
            ? app.idManager.AllocateRangedID(static_cast<uint32_t>(itemCount), "_grid_items")
            : tachyon::ID::Invalid();
        vstate.internal.itemsRangeID = itemsRangeID; // read by the container's F2 handler

        // Items past the new count are gone: out of the selection, or they'd come back
        // selected on whatever item takes their index when items are added again.
        if (prevItemsHash != 0)
        {
            auto pastEnd = [&](tachyon::ID item) {
                return item.GetMode() == tachyon::IDMode::SubRange &&
                       item.value.subRangeParts.parentHashValue == prevItemsHash &&
                       item.value.subRangeParts.index >= uint64_t(std::max(0, itemCount));
            };
            if (multiSelect)
            {
                std::erase_if(multiSelect->selectedIDs, pastEnd);
                if (pastEnd(multiSelect->lastClickedID))
                    multiSelect->lastClickedID = tachyon::ID::Invalid();
            }
        }
        if (selectedIndex && *selectedIndex >= itemCount)
            *selectedIndex = itemCount - 1;

        VERIFY(app.elementStorage.BeginChildren());

        // Transparent, non-interactive block reserving the height of the rows
        // scrolled off above / below the visible window.
        auto emitSpacer = [&app](int height)
        {
            if (height <= 0) return;
            const tachyon::ID spacerID = app.idManager.AllocateDynamicID("_grid_spacer");
            tachyon::Element spacer{};
            spacer.id       = spacerID;
            spacer.styleRef = app.theme.emptyHorzStyleRef;
            spacer.flags    = tachyon::ElementFlags::NoInput;
            app.RegisterElement(std::move(spacer),
                            tachyon::LayoutOverride{}.Height(Pixels{ height }).NoGrow().NoShrink());
        };

        emitSpacer(firstRow * rowStride);

        for (int r = firstRow; r < lastRow; ++r)
        {
            const tachyon::ID rowID = app.idManager.AllocateDynamicID("_grid_row");
            tachyon::Element row{};
            row.id       = rowID;
            row.styleRef = rowStyle;
            app.RegisterElement(std::move(row),
                            tachyon::LayoutOverride{}.Height(Pixels{ rowStride }).NoGrow().NoShrink());
            VERIFY(app.elementStorage.BeginChildren());
            const int base = r * cols;
            for (int c = 0; c < cols; ++c)
            {
                const int idx = base + c;
                if (idx >= itemCount) break;
                // This column's share of the row's leftover pixels.
                vstate.cellStretchedW = std::max(cellW, colBound(c + 1) - colBound(c));
                // GridViewItem reads nextItemIndex as the dataset index, so
                // per-item selection and drag payloads map to the real index.
                context.gridViewState.nextItemIndex = idx;
                const tachyon::ID itemID = app.idManager.GetSubID(itemsRangeID, static_cast<uint32_t>(idx));
                generateItem(idx, itemID);
            }
            VERIFY(app.elementStorage.EndChildren());
        }

        emitSpacer((totalRows - lastRow) * rowStride);

        // Vertical scrollbar overlay - self-hides when there's no overflow.
        app.VerticalScrollbar(scrollbarID, id);

        VERIFY(app.elementStorage.EndChildren());
        (void)app.idManager.PopParent();
        context.gridViewState = {};
    }
}