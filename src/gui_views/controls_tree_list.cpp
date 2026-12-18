#include <gui_views/gui_views.h>
#include <gui_views/controls_table_internal.h>
#include <gui_views/gui_tree_utils.h>

#include <algorithm>
#include <string>

namespace tachyon::views
{


    // ---------------------------------------------------------------------------
    // Tree/List shared helpers
    // ---------------------------------------------------------------------------

    bool IsTreeItemSelected(const Context& context, tachyon::ID id, int itemIndex)
    {
        if (context.treeState.multiSelect)
            return context.treeState.multiSelect->selectedIDs.count(id) > 0;
        if (context.treeState.selectedID)
            return *context.treeState.selectedID == id;
        if (context.treeState.selectedIndex)
            return *context.treeState.selectedIndex == itemIndex;
        return false;
    }


    tachyon::TextID TreeItemRegisterText(GUIApplication& app, tachyon::ID id, std::string_view text, IconID icon, StyleRef style, tachyon::ElementState state)
    {
        if (icon != IconID::Invalid)
        {
            tachyon::ContentRun runs[] = {
                { .type = tachyon::ContentRun::Icon, .iconID = icon, .iconWidth = 16.0f, .iconHeight = 16.0f },
                { .type = tachyon::ContentRun::Text, .text = text }
            };
            return app.textSystem->RegisterRichText(id, runs, style, state);
        }
        return app.textSystem->RegisterText(id, text, style, state);
    }



    // ---- Shared helpers for tree rows ----

    // Row drag/drop handler: advances the drag on MouseMove, tracks the drop zone on
    // DragEnter/DragOver, fires dd->onReorder on Drop. MouseDown is left to the caller,
    // which primes the drag alongside selection (Chain stops at its `return true`).
    //
    // Zones: branches use thirds (Before/Inside/After), leaves halves (Before/After).
    tachyon::EventHandler MakeTreeRowDragDropHandler(GUIApplication& app, Context& context, tachyon::ID rowID, bool rowHasChildren, ItemDragDropConfig* dd, bool* isOpen)
    {
        return [&context, &app, rowID, rowHasChildren, dd, isOpen](tachyon::ElementEvent&& event) -> bool
        {
            if (!dd || dd->payloadType == 0) return false;

            auto computeZone = [&](const tachyon::IntRect& rect) -> TreeDropPosition
            {
                if (dd->dropInsideOnly) return TreeDropPosition::InsideLast;
                // rect is layout-space - convert cursor through any ancestor
                // contentTransform first (e.g. a node-view canvas).
                const int32_t cursorY = event.LocalCursor(app.elementStorage).y;
                int relY = cursorY - rect.position.y;
                int h    = rect.size.y;
                if (h <= 0) return TreeDropPosition::None;
                if (rowHasChildren)
                {
                    // Branch zones (thirds):
                    //   top    -> Before
                    //   middle -> InsideLast (append child)
                    //   bottom -> Inside (prepend child) when open, After when closed
                    const bool openBranch = isOpen && *isOpen;
                    if (relY <  h / 3)       return TreeDropPosition::Before;
                    if (relY < (2 * h) / 3)  return TreeDropPosition::InsideLast;
                    return openBranch ? TreeDropPosition::Inside
                                      : TreeDropPosition::After;
                }
                else
                {
                    if (relY < h / 2)        return TreeDropPosition::Before;
                    return TreeDropPosition::After;
                }
            };

            switch (event.type)
            {
                case tachyon::EventType::MouseMove:
                {
                    if ((event.state.buttons & tachyon::MouseButtons::Left) == tachyon::MouseButtons::None) break;
                    app.guiStateManager.Drag().UpdateFromInput(event.state);
                    return app.guiStateManager.Drag().GetDraggedID() == rowID;
                }
                case tachyon::EventType::DragEnter:
                case tachyon::EventType::DragOver:
                {
                    if (event.state.dragPayloadType != dd->payloadType) return false;
                    if (!event.rect) return true;
                    // No indicator on the node being dragged itself, nor on
                    // rows that refuse this payload (canDrop).
                    if (event.state.dragSourceID == rowID
                        || (dd->canDrop && !dd->canDrop(event.state.dragPayloadValue, rowID))) {
                        if (context.treeDrop.targetRowID == rowID) context.treeDrop = {};
                        return true;
                    }
                    context.treeDrop.targetRowID  = rowID;
                    context.treeDrop.position     = computeZone(event.rect->rect);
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
                    TreeDropPosition pos = event.rect
                        ? computeZone(event.rect->rect)
                        : TreeDropPosition::None;
                    if (pos != TreeDropPosition::None && dd->onReorder)
                        dd->onReorder(event.state.dragPayloadValue, rowID, pos);
                    context.treeDrop = {};
                    return true;
                }
                default: break;
            }
            return false;
        };
    }

    // One AddCustomDraw for both the guide line and the drop indicator, so both get the
    // row's overflow:visible clip (AddCustomDrawAfter's tighter clip cuts off edge lines).
    void TreeItemRowCustomDraw(GUIApplication& app, Context& context, const tachyon::ElementRef& rowRef, bool hasArrow, tachyon::ID rowID)
    {
        const Styles& styles = GetStyles(app, context);
        bool drawGuideLine = (context.treeState.depth > 0);

        [[maybe_unused]]
        auto result =
        app.elementStorage.AddCustomDraw(rowRef,
            [&context, &app, hasArrow, rowID, drawGuideLine,
             lineColor      = styles.treeGuideLineStyle,
             indicatorColor = app.theme.treeDropIndicatorStyle]
            (tachyon::CustomDrawContext& ctx)
            {
                // Span the outer rect so lines are continuous between rows. Coords are
                // inner-rect-local, so the outer top is outer.y - inner.y.
                const auto outer = ctx.ElementRect();
                const auto inner = ctx.ElementInnerRect();
                const int32_t w    = outer.w;
                const int32_t h    = outer.h;
                const int32_t topY = outer.y - inner.y;
                const int32_t left = outer.x - inner.x;

                // -------- Tree guide line (indent gutter) --------
                if (drawGuideLine)
                {
                    // The tree indent sits halfway into the PARENT's left padding, which isn't
                    // derivable from this element's own rect - look up the parent.
                    tachyon::ElementRef parentRef       = ctx.GetParentRef(ctx.Ref());
                    tachyon::IntRect    parentRect      = ctx.GetElementRect(parentRef);
                    tachyon::IntRect    parentInnerRect = ctx.GetInnerRect(parentRef);
                    if (parentRect.w > 0)
                    {
                        int32_t leftPadding = parentInnerRect.x - parentRect.x;
                        int32_t lineX   = left - leftPadding / 2;  // left of row's left edge
                        int32_t centerY = topY + h / 2;

                        // Last sibling: vertical line stops at center. Otherwise extends to bottom.
                        tachyon::ElementRef nextSibling = ctx.GetNextSiblingRef(ctx.Ref());
                        int32_t bottom = nextSibling.IsValid() ? topY + h : centerY;

                        int32_t tickRight = left + (hasArrow ? 0 : app.styleManager.Px(10));

                        tachyon::LineStyle style { .colorStyleIndex = lineColor, .lineWidth = app.styleManager.Px(1.f) };
                        ctx.RenderLine({ lineX, topY },    { lineX,     bottom  }, style);
                        ctx.RenderLine({ lineX, centerY }, { tickRight, centerY }, style);
                    }
                }

                // -------- Drop indicator (when this is the current drop target) --------
                // A cancelled drag fires neither Drop nor DragOut; gate on the live drag.
                if (app.guiStateManager.Drag().IsDragging()
                    && context.treeDrop.targetRowID == rowID
                    && context.treeDrop.position != TreeDropPosition::None)
                {
                    const int32_t kIndent = app.styleManager.Px(16);  // one visual indent level
                    const int32_t thick   = app.styleManager.Px(3);
                    const int32_t half    = thick / 2;         // insets that keep the line inside the row
                    tachyon::LineStyle indStyle { .colorStyleIndex = indicatorColor, .lineWidth = float(thick) };

                    // InsideLast -> rectangle around the row (drop as last child).
                    if (context.treeDrop.position == TreeDropPosition::InsideLast)
                    {
                        const int32_t leftX  = left;
                        const int32_t rightX = left + w - 1;
                        const int32_t top    = topY + half;
                        const int32_t bot    = topY + h - 1 - half;
                        ctx.RenderLine({ leftX,  top }, { rightX, top }, indStyle);
                        ctx.RenderLine({ leftX,  bot }, { rightX, bot }, indStyle);
                        ctx.RenderLine({ leftX,  top }, { leftX,  bot }, indStyle);
                        ctx.RenderLine({ rightX, top }, { rightX, bot }, indStyle);
                        return;
                    }

                    int32_t lineLeft  = left;
                    int32_t lineRight = left + w;
                    int32_t y;

                    switch (context.treeDrop.position)
                    {
                        case TreeDropPosition::Before:
                            y = topY + half;
                            break;
                        case TreeDropPosition::After:
                            y = topY + h - 1 - half;
                            break;
                        case TreeDropPosition::Inside:
                            // Indent to signal "becomes first child" of this row.
                            lineLeft += kIndent;
                            y = topY + h - 1 - half;
                            break;
                        default: return;
                    }

                    ctx.RenderLine({ lineLeft, y }, { lineRight, y }, indStyle);
                }
            });
    }

    bool TreeItemRenameCheck(GUIApplication& app, Context& context, tachyon::ID bodyID, std::string* renameBuffer, StyleRef textStyle)
    {
        bool modified = false;
        // A click elsewhere took the focus. The editor committed its text as it lost the focus;
        // the field is built once more, without taking the focus back, to hand that text to
        // renameBuffer, and the rename ends with the new name, as with Enter.
        const bool focusLeft = !context.rename.firstFrame &&
                               app.guiStateManager.Interaction().GetFocusedID() != bodyID;
        if (!focusLeft)
        {
            app.guiStateManager.Interaction().SetFocusID(bodyID);
            app.guiStateManager.TextEditorFocus().Set(bodyID);
        }

        // Escape cancels the rename; everything else goes to the text box handler.
        tachyon::EventHandler textHandler = MakeTextBoxHandler(app.guiStateManager);
        tachyon::EventHandler editHandler =
            [&context, inner = std::move(textHandler)](tachyon::ElementEvent&& event) -> bool
            {
                if (event.type == tachyon::EventType::KeyDown &&
                    event.state.lastKey == tachyon::KeyCode::Escape)
                {
                    context.rename.Cancel();
                    return true;
                }
                return inner ? inner(std::move(event)) : false;
            };

        app.RegisterControl(tachyon::Element{ .id = bodyID, .eventHandler = std::move(editHandler), .styleRef = textStyle },
            [&app, &modified, renameBuffer](tachyon::Element& element)
            {
                return app.textSystem->RegisterEditableText(element.id, *renameBuffer, tachyon::TextEditBehavior::None, element.styleRef, element.state, modified);
            }, tachyon::LayoutOverride::Auto());

        // Skip commit check on first frame - SwitchTextEditor(..., Invalid) from a
        // previous deactivation leaves a stale pending_text_committed.
        if (context.rename.firstFrame)
            context.rename.firstFrame = false;
        else if (modified || focusLeft)
            context.rename.Cancel();

        return modified;
    }

    // ---------------------------------------------------------------------------
    // ListView
    // ---------------------------------------------------------------------------

    bool BeginListView(GUIApplication& app, Context& context, ID id, int* selectedIndex, int itemCount,
                                    ItemDragDropConfig* dragDrop,
                                    StyleRef style, LayoutOverride&& constraints)
    {
        context.treeState = {};
        context.treeState.containerID    = id;
        context.treeState.selectedIndex  = selectedIndex;
        context.treeState.totalItemCount = itemCount;
        context.treeState.dragDrop       = dragDrop;

        tachyon::Element container{};
        container.id       = id;
        container.styleRef = style;
        container.state    = app.guiStateManager.GetCurrentState(id);
        container.eventHandler = [&app, selectedIndex, itemCount](ElementEvent&& event) -> bool
        {
            switch (event.type)
            {
                case tachyon::EventType::MouseDown:
                    if (!event.state.LeftPressed()) break;
                    TakeFocus(app.guiStateManager, event.id);
                    return true;
                case tachyon::EventType::KeyDown:
                {
                    if ((app.guiStateManager.GetCurrentState(event.id) & ElementState::Focused) == ElementState::None)
                        break;
                    if (!selectedIndex) break;
                    switch (event.state.lastKey)
                    {
                        case tachyon::KeyCode::Up:   *selectedIndex = std::max(0, *selectedIndex - 1); return true;
                        case tachyon::KeyCode::Down: *selectedIndex = std::min(itemCount - 1, *selectedIndex + 1); return true;
                        default: break;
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

    void EndListView(GUIApplication& app, Context& context)
    {
        VERIFY(app.elementStorage.EndChildren());
        context.treeState = {};
    }

    bool ListItem(GUIApplication& app, Context& context, ID id, const GUIContent& content, StyleRef style, LayoutOverride&& constraints)
    {
        const Styles& styles = GetStyles(app, context);
        const IconID           icon = content.icon;
        const std::string_view text = content.text;
        app.ShowContentTooltip(id, content);
        if (context.treeState.containerID == ID::Invalid())
        {
            app.ReportMisuse("GUIApplication: ListItem outside a list or tree view (ignored)");
            return false;
        }
        int itemIndex = context.treeState.nextItemIndex++;
        bool selected = IsTreeItemSelected(context, id, itemIndex);

        // Capture user-owned pointers; context.treeState is gone by the time handlers run.
        tachyon::ID containerID    = context.treeState.containerID;
        int* selectedIndex     = context.treeState.selectedIndex;
        ItemDragDropConfig* dd = context.treeState.dragDrop;
        const bool dragEnabled = (dd && dd->payloadType != 0);

        // Record this item's index so end-of-frame onReorder lambdas can resolve target IDs.
        // This map is on the Application (not context.treeState) so it survives EndListView.
        if (dd)
            context.listItemIndexByID[id] = itemIndex;

        if (selected) app.guiStateManager.Construction().PushSelected();

        // ---------------------------------------------------------------------
        // Non-draggable path: single leaf element.
        // ---------------------------------------------------------------------
        if (!dragEnabled)
        {
            if (style == StyleRef{}) style = styles.listItemStyleRef;

            tachyon::Element item{};
            item.id       = id;
            item.state    = app.guiStateManager.GetCurrentState(id);
            item.styleRef = style;
            item.textID   = TreeItemRegisterText(app, id, text, icon, style, item.state);
            item.eventHandler = [&app, containerID, id, itemIndex, selectedIndex](ElementEvent&& event) -> bool
            {
                if (event.type == tachyon::EventType::MouseDown && event.state.LeftPressed())
                {
                    if (selectedIndex) *selectedIndex = itemIndex;
                    auto& scrollManagement = app.guiStateManager.GetScrollManagement(); 
                    scrollManagement.MakeElementVisibleHierarchically(app.elementStorage, event.elementRef);
                    TakeFocus(app.guiStateManager, containerID);
                    app.guiStateManager.Interaction().SetClicked(id);
                    return true;
                }
                return false;
            };

            auto addRes = app.elementStorage.Add(std::move(item), std::move(constraints));
            VERIFY(addRes.status);
            VERIFY(app.windowRegistry.Add(addRes.ref));

            if (selected) app.guiStateManager.Construction().PopSelected();
            return app.guiStateManager.Interaction().HasBeenClicked(id);
        }

        // ---------------------------------------------------------------------
        // Drag-enabled path: row container + drag knob + body layout.
        //
        // Structure:
        //   [row  listItemRowStyleRef, handles drop-target + selection fallback]
        //     +-- [knob listItemDragKnobStyleRef, MouseDown primes drag, MouseMove promotes drag]
        //     +-- [body listItemBodyStyleRef, textID, handles selection click]
        //
        // Selection background and drop target are on the row; child drag events bubble up to it.
        // ---------------------------------------------------------------------

        // 1) Outer row container.
        tachyon::Element row{};
        row.id       = id;
        row.state    = app.guiStateManager.GetCurrentState(id);
        row.styleRef = styles.listItemRowStyleRef;
        // Row handler: only DragDrop events matter here (from children bubbling up).
        // MouseDown on the row itself (margin area) also just selects.
        row.eventHandler = [&app, containerID, id, itemIndex, selectedIndex](ElementEvent&& event) -> bool
        {
            if (event.type == tachyon::EventType::MouseDown && event.state.LeftPressed())
            {
                if (selectedIndex) *selectedIndex = itemIndex;
                auto& scrollManagement = app.guiStateManager.GetScrollManagement(); 
                scrollManagement.MakeElementVisibleHierarchically(app.elementStorage, event.elementRef);
                TakeFocus(app.guiStateManager, containerID);
                app.guiStateManager.Interaction().SetClicked(id);
                return true;
            }
            return false;
        };
        row.eventHandler = tachyon::Chain(std::move(row.eventHandler),
            MakeTreeRowDragDropHandler(app, context, id, /*rowHasChildren=*/false, dd));

        auto rowRes = app.elementStorage.Add(std::move(row), std::move(constraints));
        VERIFY(rowRes.status);
        VERIFY(app.windowRegistry.Add(rowRes.ref));

        // Drop indicator line for this row when it's the current drop target.
        TreeItemRowCustomDraw(app, context, rowRes.ref, /*hasArrow=*/false, id);

        VERIFY(app.elementStorage.BeginChildren());

        // 2) Drag knob child (leftmost). It captures the mouse on MouseDown, so the drag
        //    must be advanced from its own MouseMove.
        {
            // The parts' IDs under the item's own, so they don't depend on what came before.
            [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);
            tachyon::ID knobID = app.idManager.AllocateDynamicID("list_drag_knob");
            if (pushed) (void)app.idManager.PopParent();
            tachyon::Element knob{};
            knob.id       = knobID;
            knob.state    = app.guiStateManager.GetCurrentState(knobID);
            knob.styleRef = app.theme.listItemDragKnobVertStyleRef;
            knob.eventHandler = [&app, rowID = id, itemIndex, selectedIndex, dd](ElementEvent&& event) -> bool
            {
                switch (event.type)
                {
                    case tachyon::EventType::MouseDown:
                    {
                        if (!event.state.LeftPressed()) break;
                        // Selection follows the click so the correct item is highlighted.
                        if (selectedIndex) *selectedIndex = itemIndex;
                        // Focus moves on MouseUp, not here, so grabbing the thumb doesn't
                        // interrupt editing another control.
                        app.guiStateManager.Interaction().SetClicked(rowID);
                        // Prime the drag. Payload = source index (via FindListItemIndex).
                        uintptr_t payloadValue = dd->getPayload ? dd->getPayload(rowID) : 0;
                        app.guiStateManager.Drag().Begin(rowID, dd->payloadType, payloadValue,
                                                  event.state.screenPos, std::any(),
                                                  dd->visualizer);
                        return true;
                    }
                    case tachyon::EventType::MouseMove:
                    {
                        if ((event.state.buttons & tachyon::MouseButtons::Left) == tachyon::MouseButtons::None) break;
                        app.guiStateManager.Drag().UpdateFromInput(event.state);
                        return app.guiStateManager.Drag().GetDraggedID() == rowID;
                    }
                    case tachyon::EventType::MouseUp:
                    {
                        if (!event.state.LeftReleased()) break;
                        // Focus the row's first control, if any; otherwise leave focus alone.
                        const ElementRef rowRef = app.elementStorage.GetParentRef(event.elementRef);
                        if (rowRef.IsValid())
                        {
                            const ID firstControl =
                                LabelBinding::FindFirstControlInSubtree(app.elementStorage, rowRef);
                            // Skip the knob itself in case it is ever flagged as a control.
                            if (firstControl != ID::Invalid() && firstControl != event.id)
                            {
                                TakeFocus(app.guiStateManager, firstControl);
                            }
                        }
                        // Don't consume - the drag system also wants to see MouseUp.
                        break;
                    }
                    default: break;
                }
                return false;
            };

            // Grip icon, sized by the knob style's -tachyon-icon-size.
            knob.textID  = app.textSystem->RegisterText(knobID, app.theme.dragHandleIcon, "", knob.styleRef, knob.state);
            auto knobRes = app.elementStorage.Add(std::move(knob), LayoutOverride{});
            VERIFY(knobRes.status);
            VERIFY(app.windowRegistry.Add(knobRes.ref));
        }

        // 3) Body child (text + icon, flex-grows to fill the remaining width).
        {
            [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);
            tachyon::ID bodyID = app.idManager.AllocateDynamicID("list_item_body");
            if (pushed) (void)app.idManager.PopParent();
            tachyon::Element body{};
            body.id       = bodyID;
            body.state    = app.guiStateManager.GetCurrentState(bodyID);
            body.styleRef = styles.listItemBodyStyleRef;
            body.textID   = TreeItemRegisterText(app, bodyID, text, icon, styles.listItemBodyStyleRef, body.state);
            body.eventHandler = [&app, rowID = id, itemIndex, selectedIndex, containerID](ElementEvent&& event) -> bool
            {
                if (event.type == tachyon::EventType::MouseDown && event.state.LeftPressed())
                {
                    if (selectedIndex) *selectedIndex = itemIndex;
                    auto& scrollManagement = app.guiStateManager.GetScrollManagement(); 
                    scrollManagement.MakeElementVisibleHierarchically(app.elementStorage, event.elementRef);
                    TakeFocus(app.guiStateManager, containerID);
                    app.guiStateManager.Interaction().SetClicked(rowID);
                    return true;
                }
                return false;
            };

            auto bodyRes = app.elementStorage.Add(std::move(body), LayoutOverride::Auto());
            VERIFY(bodyRes.status);
            VERIFY(app.windowRegistry.Add(bodyRes.ref));
        }

        VERIFY(app.elementStorage.EndChildren());

        if (selected) app.guiStateManager.Construction().PopSelected();
        return app.guiStateManager.Interaction().HasBeenClicked(id);
    }

    int FindListItemIndex(const Context& context, tachyon::ID id)
    {
        auto it = context.listItemIndexByID.find(id);
        return (it != context.listItemIndexByID.end()) ? it->second : -1;
    }


    // -----------------------------------------------------------------------
    // VirtualTreeView - flat-data, virtualized hierarchical view backed by a
    // single-column VirtualTable. The caller owns the row vector; mutations
    // call RebuildTreeViewIndex to refresh derived fields. Selection,
    // scroll, and drag-and-drop live on the supplied TableState.
    // -----------------------------------------------------------------------

    void RebuildTreeViewIndex(std::vector<TreeViewRow>& rows)
    {
        TreeUtils::RebuildTreeIndex(rows);
    }

    void WalkTreeViewVisibility(const std::vector<TreeViewRow>& rows,
                                                const std::unordered_set<tachyon::ID>& openRows,
                                                std::vector<int>& visibleIdx)
    {
        visibleIdx.clear();
        for (size_t i = 0; i < rows.size(); )
        {
            visibleIdx.push_back(int(i));
            if (rows[i].HasChildren() && !openRows.contains(TreeViewRowKey(rows[i], i)))
                i += 1 + size_t(rows[i].skipCount);
            else
                i += 1;
        }
    }

    // Row IDs are visible positions, so when the rows shown change the selection is
    // carried over to the same rows: by their own IDs where they have them, else by flat
    // index. A single selection hidden by a collapse moves to its nearest visible ancestor;
    // hidden multi-selection entries are dropped.
    static void RemapTreeSelection(const std::vector<TreeViewRow>& rows,
                                   const std::vector<int>& visibleIdx,
                                   TableState& state)
    {
        const std::vector<int>&         prevVisible = state.internal.treeVisibleIdx;
        const std::vector<tachyon::ID>& prevRowIDs  = state.internal.treeVisibleRowIDs;
        std::unordered_map<tachyon::ID, int> flatOfRowID;   // filled on first use
        auto flatOf = [&](size_t prevVis) -> int {
            const tachyon::ID rowID = prevVis < prevRowIDs.size() ? prevRowIDs[prevVis] : tachyon::ID::Invalid();
            if (rowID == tachyon::ID::Invalid())
                return prevVisible[prevVis];
            if (flatOfRowID.empty())
                for (size_t i = 0; i < rows.size(); ++i)
                    if (rows[i].id != tachyon::ID::Invalid())
                        flatOfRowID.emplace(rows[i].id, int(i));
            const auto it = flatOfRowID.find(rowID);
            return it != flatOfRowID.end() ? it->second : -1;   // removed
        };
        std::vector<int> flatToVisible(rows.size(), -1);
        for (size_t v = 0; v < visibleIdx.size(); ++v)
            flatToVisible[size_t(visibleIdx[v])] = int(v);

        auto visibleOrAncestor = [&](int flat) -> int
        {
            int depth = rows[size_t(flat)].depth;
            for (int j = flat; j >= 0; --j)
            {
                if (j != flat && rows[size_t(j)].depth >= depth) continue;
                if (flatToVisible[size_t(j)] >= 0) return flatToVisible[size_t(j)];
                depth = rows[size_t(j)].depth;
            }
            return -1;
        };

        auto remap = [&](tachyon::ID id, bool toAncestor) -> tachyon::ID
        {
            if (id.GetMode() != tachyon::IDMode::SubRange ||
                id.value.subRangeParts.parentHashValue != state.internal.rowsRangeID.value.rangedParts.hashValue)
                return id;
            const size_t prevVis = size_t(id.value.subRangeParts.index);
            if (prevVis >= prevVisible.size()) return tachyon::ID::Invalid();
            const int flat = flatOf(prevVis);
            if (flat < 0 || flat >= int(rows.size())) return tachyon::ID::Invalid();
            const int vis = toAncestor ? visibleOrAncestor(flat) : flatToVisible[size_t(flat)];
            return vis >= 0 ? state.RowIDInRange(vis) : tachyon::ID::Invalid();
        };

        state.selectedRowID = remap(state.selectedRowID, true);
        if (state.multiSelect)
        {
            std::unordered_set<tachyon::ID> remapped;
            for (tachyon::ID sel : state.multiSelect->selectedIDs)
                if (tachyon::ID moved = remap(sel, false); moved != tachyon::ID::Invalid())
                    remapped.insert(moved);
            state.multiSelect->selectedIDs = std::move(remapped);
            state.multiSelect->lastClickedID = remap(state.multiSelect->lastClickedID, true);
        }
    }

    void WalkTreeViewVisibility(const std::vector<TreeViewRow>& rows,
                                                std::vector<int>& visibleIdx, TableState& state)
    {
        WalkTreeViewVisibility(rows, state.openRows, visibleIdx);
        // The rows shown, by their own IDs: a move or an insert can leave the positions as
        // they were and still put other rows there.
        std::vector<tachyon::ID>& shownIDs = state.internal.treeVisibleRowIDs;
        bool sameRows = shownIDs.size() == visibleIdx.size();
        for (size_t v = 0; sameRows && v < visibleIdx.size(); ++v)
            sameRows = rows[size_t(visibleIdx[v])].id == shownIDs[v];
        if (state.internal.rowsRangeID != tachyon::ID::Invalid() && (!sameRows || visibleIdx != state.internal.treeVisibleIdx))
            RemapTreeSelection(rows, visibleIdx, state);
        state.internal.treeVisibleIdx = visibleIdx;
        if (!sameRows)
        {
            shownIDs.resize(visibleIdx.size());
            for (size_t v = 0; v < visibleIdx.size(); ++v)
                shownIDs[v] = rows[size_t(visibleIdx[v])].id;
        }
    }

    void VirtualTreeView(GUIApplication& app, Context& context, tachyon::ID id,
                                         std::vector<TreeViewRow>& rows,
                                         std::vector<int>& visibleIdx,
                                         TableState& state,
                                         StyleRef style,
                                         LayoutOverride&& constraints,
                                         std::string_view header)
    {
        const Styles& styles = GetStyles(app, context);
        // Rebuild the visible-row list each frame from the expand/collapse state.
        WalkTreeViewVisibility(rows, visibleIdx, state);

        // Reserve the arrow column only when some row can expand (avoids a stray indent on flat trees).
        bool anyExpandable = false;
        for (const TreeViewRow& r : rows)
            if (r.HasChildren()) { anyExpandable = true; break; }

        VirtualTableColumn cols[] = {
            {
                { .header = header },
                [&context, &app, &rows, &visibleIdx, &state, anyExpandable](int rowIdx) {
                    if (rowIdx < 0 || rowIdx >= int(visibleIdx.size())) return;
                    const size_t flat = size_t(visibleIdx[rowIdx]);
                    TreeViewRow& r = rows[flat];
                    TreeCell(app, context, r.name, r.depth,
                             TreeViewOpenRef(rows, flat, state),
                             r.icon,
                             r.ancestorLineMask,
                             r.isLastSibling,
                             r.renameBuffer,
                             /*reserveExpander*/anyExpandable);
                }
            }
        };

        const StyleRef tableStyle = (style != StyleRef{}) ? style : styles.treeViewStyleRef;

        // A tree is a list: rounded rows without stripes, unless the caller picked its own.
        const StyleRef callerRowStyle = state.rowStyle;
        if (callerRowStyle.layoutStyleIndex == LayoutStyleIndex::Invalid)
            state.rowStyle = styles.listRowStyleRef;
        state.showHeaders = !header.empty();
        VirtualTable(app, context, id, state,
                     std::span<VirtualTableColumn>(cols, 1),
                     int(visibleIdx.size()), 0, tableStyle,
                     std::move(constraints));
        state.rowStyle = callerRowStyle;
    }

}
