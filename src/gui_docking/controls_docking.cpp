#include <gui_docking/gui_docking_internal.h>

#include <gui_docking/gui_dock_node.h>

#include <gui_core/state/gui_scroll_management.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_set>

namespace tachyon::docking
{

    // ---------------------------------------------------------------------------
    // Panel docking: widget wiring for the dock tree (tree ops live in gui_dock_node).
    //
    // Sizing is CSS flex (.dock-split-*, .dock-leaf, .dock-content grow/shrink);
    // the only sizing here is pinning each split's sized child to `splitSize`.
    // ---------------------------------------------------------------------------

    namespace
    {
        constexpr int kSizerThickness           = 4;   // CSS pixels
        constexpr float kRectAnimationTimeSecs  = 0.02f;

        IntRect LerpRect(IntRect a, IntRect b, float t)
        {
            auto lerp = [](int32_t a, int32_t b, float t) -> int32_t {
                return a + static_cast<int32_t>((b - a) * t);
            };
            return { lerp(a.x, b.x, t), lerp(a.y, b.y, t),
                     lerp(a.w, b.w, t), lerp(a.h, b.h, t) };
        }

        // Compute the overlay rect for a given drop zone without rendering it.
        IntRect ComputeDropZoneRect(DockNode* targetLeaf, DockDropZone zone)
        {
            IntRect contentRect = targetLeaf->cachedContentRect;
            IntRect leafRect    = targetLeaf->cachedLeafRect;
            if (contentRect.w <= 0 || contentRect.h <= 0) return {};
            if (leafRect.w <= 0 || leafRect.h <= 0) leafRect = contentRect;

            IntRect fullRect {
                contentRect.x,
                leafRect.y,
                contentRect.w,
                contentRect.y + contentRect.h - leafRect.y
            };

            const int32_t edgeW = contentRect.w / 4;
            const int32_t edgeH = contentRect.h / 4;
            IntRect overlay = fullRect;
            switch (zone)
            {
                case DockDropZone::Left:   overlay.w = edgeW; break;
                case DockDropZone::Right:  overlay.x += fullRect.w - edgeW; overlay.w = edgeW; break;
                case DockDropZone::Top:    overlay.h = edgeH + (contentRect.y - leafRect.y); break;
                case DockDropZone::Bottom: overlay.y += fullRect.h - edgeH; overlay.h = edgeH; break;
                default: return {};
            }
            return overlay;
        }

        // Cross-container tab-drop hit rect: the cached bar plus one tab row. The phantom
        // can wrap onto a new row that the one-frame-old cached rect doesn't include yet;
        // the extra row keeps it from flickering. Only consulted mid-drag.
        IntRect TabBarDropHitRect(const DockNode* leaf)
        {
            IntRect r = leaf->cachedTabBarRect;
            if (r.w <= 0 || r.h <= 0)
                return r;
            // A row's height, from a tab in the bar (an empty rect is one in the overflow list).
            for (const IntRect& tab : leaf->cachedTabRects)
                if (tab.w > 0)
                {
                    r.h += tab.h;
                    break;
                }
            return r;
        }

        // Does the cursor sit on this tab's row?
        inline bool TabOnCursorRow(const IntRect& r, int cursorY) { return r.y <= cursorY && cursorY < r.y + r.h; }

        // Emit a phantom tab element matching the dragged panel's appearance.
        // Returns the element ref for position offset / render-on-top.
        tachyon::ElementRef EmitPhantomTab(GUIApplication& app, const DockTabDragInfo& dragInfo)
        {
            tachyon::ID phantomID = app.idManager.AllocateDynamicID("dock_phantom_tab");
            // Selected state, to match the dragged tab (always its bar's selected tab).
            auto phantomState = app.guiStateManager.GetCurrentState(phantomID)
                              | tachyon::ElementState::Selected;
            tachyon::Element phantom {};
            phantom.id       = phantomID;
            phantom.styleRef = app.theme.tabStyleRef;
            phantom.state    = phantomState;
            if (dragInfo.icon != IconID::Invalid)
            {
                tachyon::ContentRun runs[] = {
                    { .type = tachyon::ContentRun::Icon, .iconID = dragInfo.icon,
                      .iconWidth = 16.0f, .iconHeight = 16.0f },
                    { .type = tachyon::ContentRun::Text, .text = dragInfo.title }
                };
                phantom.textID = app.textSystem->RegisterRichText(
                    phantomID, runs, app.theme.tabStyleRef, phantomState);
            }
            else
            {
                phantom.textID = app.textSystem->RegisterText(
                    phantomID, dragInfo.title, app.theme.tabStyleRef, phantomState);
            }
            // Use the dragged tab's real width so the target bar's wrap decision is
            // stable and matches the post-drop layout.
            auto layout = (dragInfo.tabWidth > 0)
                ? LayoutOverride::Auto().Width(Pixels{ dragInfo.tabWidth })
                : LayoutOverride::Auto();
            auto res = app.elementStorage.Add(std::move(phantom), std::move(layout));
            VERIFY(res.status);
            VERIFY(app.windowRegistry.Add(res.ref));
            return res.ref;
        }

        // X offset that makes the phantom tab follow the mouse, like within-bar reorder.
        // Flow-X is estimated from the cursor's row, not the previous row's right edge.
        int16_t ComputePhantomOffsetX(const DockNode* node, int phantomIdx, int phantomWidth,
                                       const ReorderableDragState& drag,
                                       tachyon::int2 mousePos)
        {
            const auto& rects = node->cachedTabRects;

            // Estimate where layout will place the phantom's left edge. If the
            // tab just before the insertion point shares the cursor's row and the
            // phantom fits after it, it flows right after it; otherwise it begins a
            // (possibly new) row, which is left-aligned to the bar.
            const int rowY = TabRowCursor(*node, mousePos).y;
            const IntRect& bar = node->cachedTabBarRect;
            // The tab before it in the bar: tabs in the overflow list (empty rects) are skipped.
            int pred = std::min(phantomIdx, (int)rects.size()) - 1;
            while (pred >= 0 && rects[pred].w <= 0)
                --pred;
            const bool flowsAfterPred =
                pred >= 0
                && TabOnCursorRow(rects[pred], rowY)
                && rects[pred].x + rects[pred].w + phantomWidth <= bar.x + bar.w;
            const int estimatedX = flowsAfterPred
                ? rects[pred].x + rects[pred].w
                : bar.x;

            // Grab offset: distance from tab left edge to mouse at drag start
            int grabOffset = drag.draggedIndex < (int)drag.originalRects.size()
                ? drag.press.drag.pressScreen.x - drag.originalRects[drag.draggedIndex].x
                : 0;
            return static_cast<int16_t>(mousePos.x - grabOffset - estimatedX);
        }

        void EmitDockNode(GUIApplication& app, Context& context, tachyon::docking::DockingLayout* layout, DockNode* node);

        // Ghost panel at the cursor previewing the floating window a drop would create:
        // a dock-leaf box with the dragged tab and an empty content area.
        void EmitGhostTab(GUIApplication& app, Context& context, const tachyon::docking::Panel& panel, tachyon::int2 mousePos)
        {
            // Smaller than the real 400x300 spawn so it doesn't swamp the cursor.
            const tachyon::int2 kGhostSize { app.styleManager.Px(220), app.styleManager.Px(150) };
            if (app.BeginCursorGhostWindow(app.DragGhostWindowID(), mousePos, kGhostSize,
                                           GetStyles(app, context).dockLeafStyleRef))
            {
                // Tab bar across the top, holding the single dragged tab.
                tachyon::ID barID = app.idManager.AllocateDynamicID("dock_ghost_bar");
                tachyon::Element bar{};
                bar.id       = barID;
                bar.styleRef = app.theme.tabBarStyleRef;
                bar.state    = app.guiStateManager.GetCurrentState(barID);
                app.RegisterElement(std::move(bar), {});
                VERIFY(app.elementStorage.BeginChildren());
                {
                    tachyon::ID ghostTabID = app.idManager.AllocateDynamicID("dock_tab_ghost");
                    // Selected, to match the dragged tab.
                    tachyon::ElementState state = app.guiStateManager.GetCurrentState(ghostTabID)
                                            | tachyon::ElementState::Selected;
                    tachyon::Element ghostTab{};
                    ghostTab.id       = ghostTabID;
                    ghostTab.styleRef = app.theme.tabStyleRef;
                    ghostTab.state    = state;
                    if (panel.icon != tachyon::IconID::Invalid)
                    {
                        tachyon::ContentRun runs[] = {
                            { .type = tachyon::ContentRun::Icon, .iconID = panel.icon,
                              .iconWidth = 16.0f, .iconHeight = 16.0f },
                            { .type = tachyon::ContentRun::Text, .text = panel.title }
                        };
                        ghostTab.textID = app.textSystem->RegisterRichText(
                            ghostTabID, runs, app.theme.tabStyleRef, state);
                    }
                    else
                    {
                        ghostTab.textID = app.textSystem->RegisterText(
                            ghostTabID, panel.title, app.theme.tabStyleRef, state);
                    }
                    auto tabRes = app.elementStorage.Add(std::move(ghostTab), LayoutOverride::Auto());
                    VERIFY(tabRes.status);
                    VERIFY(app.windowRegistry.Add(tabRes.ref));
                }
                VERIFY(app.elementStorage.EndChildren());

                // Empty content area filling the rest of the panel.
                tachyon::ID contentID = app.idManager.AllocateDynamicID("dock_ghost_content");
                tachyon::Element content{};
                content.id       = contentID;
                content.styleRef = GetStyles(app, context).dockContentStyleRef;
                content.state    = app.guiStateManager.GetCurrentState(contentID);
                app.RegisterElement(std::move(content), tachyon::LayoutOverride{}.FlexGrow(1));
            }
            app.EndGhostWindow();
        }

        // Render a drop-zone overlay as a ghost window at the given rect.
        void EmitDropZoneOverlayRect(GUIApplication& app, IntRect overlay)
        {
            if (overlay.w <= 0 || overlay.h <= 0) return;
            app.BeginGhostWindow(app.DragGhostWindowID(),
                                 { overlay.x, overlay.y },
                                 { overlay.w, overlay.h }, app.theme.panelDropVisualizationStyleRef);   // the window itself is the overlay
            app.EndGhostWindow();
        }

        // A torn-off window's resize grip: two diagonal strokes in the bottom-right corner.
        void DrawResizeGrip(CustomDrawContext& ctx, const GUITheme& theme, float px)
        {
            const IntRect r = ctx.ElementRect();
            const int right = r.x + r.w - int(3 * px), bottom = r.y + r.h - int(3 * px);
            const auto at = [&](float x, float y) { return int2{ right - int((12.0f - x) * px), bottom - int((12.0f - y) * px) }; };
            const LineStyle line{ .colorStyleIndex = theme.lineGrayStyle, .lineWidth = 1.2f * px };
            ctx.RenderLine(at(11.0f, 5.0f), at(5.0f, 11.0f), line);
            ctx.RenderLine(at(11.0f, 8.5f), at(8.5f, 11.0f), line);
        }

        // The start of a torn-off window's title bar: the bar and its grip.
        void BeginDockTitleBar(GUIApplication& app, ID barID)
        {
            app.BeginTitleBar(barID, app.theme.titleBarStyleRef);
            tachyon::Element grip{};
            grip.id       = app.idManager.AllocateDynamicID("dock_grip");
            grip.iconID   = app.theme.dragHandleIcon;
            grip.flags    = ElementFlags::NoInput;
            grip.styleRef = app.theme.titleBarGripStyleRef;
            app.RegisterElement(std::move(grip), tachyon::LayoutOverride{});
        }

        // Its end: Dock, then the window buttons (EndTitleBar adds those).
        void EndDockTitleBar(GUIApplication& app, Context& context, const tachyon::docking::DockingLayout* layout)
        {
            if (layout->onDock)
            {
                app.Button(app.idManager.AllocateDynamicID("dock_back"), { GetStyles(app, context).dockIcon, "Dock" }, layout->onDock,
                           app.theme.titleBarTextButtonStyleRef);
                app.SetTooltip("Dock back into the main window");
            }
            app.EndTitleBar();
        }

        void EmitDockLeaf(GUIApplication& app, Context& context, tachyon::docking::DockingLayout* layout, DockNode* node)
        {
            // A torn-off window's only leaf: its tabs go in the title bar, the panel inset under it.
            const bool inTitleBar = layout->tabsInTitleBar && node == layout->root.get();

            tachyon::Element leafElem{};
            leafElem.id       = node->nodeID;
            leafElem.styleRef = inTitleBar ? GetStyles(app, context).dockWindowLeafStyleRef : GetStyles(app, context).dockLeafStyleRef;
            leafElem.state    = app.guiStateManager.GetCurrentState(node->nodeID);
            const tachyon::ElementRef leafRef = app.RegisterElement(std::move(leafElem), {});
            VERIFY(app.elementStorage.BeginChildren());
            if (inTitleBar)
            {
                VERIFY(app.elementStorage.AddCustomDrawAfter(leafRef, [&theme = app.theme, px = app.styleManager.GetUIScale()](CustomDrawContext& ctx)
                    { DrawResizeGrip(ctx, theme, px); }));
                (void)app.idManager.PushParent(node->nodeID);
                BeginDockTitleBar(app, app.idManager.AllocateDynamicID("dock_title_bar"));
                (void)app.idManager.PopParent();
            }

            auto onReorder = [layout, node](int from, int to) {
                (void)layout;
                ReorderLeafTabs(*node, from, to);
            };
            auto onClose = [&app, layout, node, &context](int tabIndex) {
                CloseDockedPanel(app, context, *layout, *node, tabIndex);
            };

            // Snapshot the selection to restore on drag-out (MouseDown selected the dragged tab).
            if (!app.ReorderDrag().IsPressed() || app.ReorderDrag().groupID != node->tabBarID)
                node->selectedTabBeforeDrag = node->selectedTab;

            // Publish cross-container drag info when this leaf is the drag source
            // (reset in BeginFrame when no drag is active).
            {
                auto& drag = app.ReorderDrag();
                if (drag.IsDragging() && drag.groupID == node->tabBarID
                    && drag.draggedIndex >= 0 && drag.draggedIndex < (int)node->panelIds.size())
                {
                    auto& info = context.tabDrag.Info();
                    tachyon::ID pid = node->panelIds[drag.draggedIndex];
                    auto panelIt = layout->panels.find(pid);
                    if (panelIt != layout->panels.end())
                    {
                        info.panelID  = pid;
                        info.title    = panelIt->second.title;
                        info.icon     = panelIt->second.icon;
                        info.tabWidth = drag.draggedIndex < (int)drag.originalRects.size()
                                      ? drag.originalRects[drag.draggedIndex].w : 0;
                    }
                }
            }

            // ----- onDragOut: full priority chain -----
            // Fires end-of-frame when a tab is released outside the bar bounds.
            auto onDragOut = [&app, layout, node, &context](int tabIndex, tachyon::int2 mousePos)
            {
                context.tabDrag.DropZoneAnim().hasTarget = false;
                app.windowManager->RequestCloseAllowReopen(app.DragGhostWindowID());

                if (tabIndex < 0 || tabIndex >= (int)node->panelIds.size()) return;

                node->selectedTab = node->selectedTabBeforeDrag;

                tachyon::ID panelID = node->panelIds[tabIndex];

                // 1. Tab-bar drop - insert as tab at the hovered position.
                //    TransferPanel moves the Panel object too when crossing layouts.
                auto tabResult = FindDockLeafAtScreenPos(app, context, mousePos);
                if (tabResult.leaf && tabResult.leaf != node)
                {
                    int insertIdx = TabInsertionIndex(*tabResult.leaf, mousePos);
                    insertIdx = std::clamp(insertIdx, 0, (int)tabResult.leaf->panelIds.size());
                    TransferPanel(panelID, node, layout, tabResult.layout);
                    tabResult.leaf->panelIds.insert(tabResult.leaf->panelIds.begin() + insertIdx, panelID);
                    tabResult.leaf->selectedTab = insertIdx;
                    // Raise the destination, or the OS may focus an unrelated window
                    // when an emptied source window is destroyed.
                    if (tabResult.layout->hostWindowID != tachyon::ID::Invalid())
                        app.windowManager->BringToFront(tabResult.layout->hostWindowID);
                    return;
                }

                // 2. Content-area edge drop -> split the target leaf.
                //    Center is not a target, so a floating window can always be made.
                auto dropResult = FindDockDropTargetAtScreenPos(app, context, mousePos);
                if (dropResult.target.leaf
                    && dropResult.target.zone != DockDropZone::None
                    && dropResult.target.zone != DockDropZone::Center)
                {
                    auto* ownerPtr = FindNodeOwner(dropResult.layout->root, dropResult.target.leaf);
                    if (ownerPtr)
                    {
                        TransferPanel(panelID, node, layout, dropResult.layout);
                        SplitLeafAtZone(*ownerPtr, panelID, dropResult.target.zone);
                        if (dropResult.layout->hostWindowID != tachyon::ID::Invalid())
                            app.windowManager->BringToFront(dropResult.layout->hostWindowID);
                    }
                    return;
                }

                // 3. No valid target -> tear off into a floating window
                FloatPanel(app, context, *layout, panelID, mousePos);
            };

            // ----- dragVisualizer: drop-zone overlay OR ghost tab -----
            // Animated overlay over an edge drop zone, otherwise a ghost panel at the
            // cursor. Both share the ghost window ID; only one renders per frame.
            auto dragVisualizer = [&app, layout, node, &context](int tabIndex, tachyon::int2 mousePos)
            {
                if (tabIndex < 0 || tabIndex >= (int)node->panelIds.size()) return;
                tachyon::ID panelID = node->panelIds[tabIndex];
                auto panelIt = layout->panels.find(panelID);
                if (panelIt == layout->panels.end()) return;

                // 1. Tab-bar hover -> the target bar's phantom tab is the visual.
                DockNode* tabTarget = FindDockLeafTabBarCachedAtScreenPos(app, context, mousePos);
                if (tabTarget && tabTarget != node && !tabTarget->cachedTabRects.empty())
                {
                    context.tabDrag.DropZoneAnim().hasTarget = false;
                    return;
                }

                // 2. Content-area edge drop zone -> animated overlay
                auto dropResult = FindDockDropTargetAtScreenPos(app, context, mousePos);
                if (dropResult.target.leaf
                    && dropResult.target.zone != DockDropZone::None
                    && dropResult.target.zone != DockDropZone::Center)
                {
                    IntRect targetRect = ComputeDropZoneRect(dropResult.target.leaf, dropResult.target.zone);
                    if (targetRect.w <= 0 || targetRect.h <= 0) return;

                    auto now = std::chrono::steady_clock::now();
                    if (context.tabDrag.DropZoneAnim().hasTarget)
                    {
                        // Animate from current position toward target
                        float dt = std::chrono::duration<float>(now - context.tabDrag.DropZoneAnim().lastTime).count();
                        float t = 1.0f - std::exp(-dt / kRectAnimationTimeSecs);
                        context.tabDrag.DropZoneAnim().currentRect = LerpRect(context.tabDrag.DropZoneAnim().currentRect, targetRect, t);
                    }
                    else
                    {
                        // First frame with a drop zone - snap immediately
                        context.tabDrag.DropZoneAnim().currentRect = targetRect;
                    }
                    context.tabDrag.DropZoneAnim().targetRect = targetRect;
                    context.tabDrag.DropZoneAnim().hasTarget  = true;
                    context.tabDrag.DropZoneAnim().lastTime   = now;

                    EmitDropZoneOverlayRect(app, context.tabDrag.DropZoneAnim().currentRect);
                }
                else
                {
                    // Center zone or no target -> ghost panel (drop makes a floating window)
                    context.tabDrag.DropZoneAnim().hasTarget = false;
                    EmitGhostTab(app, context, panelIt->second, mousePos);
                }
            };

            if (app.BeginTabBar(node->tabBarID, &node->selectedTab,
                                std::move(onReorder), std::move(onClose),
                                std::move(onDragOut), std::move(dragVisualizer),
                                inTitleBar ? app.theme.titleBarTabBarStyleRef : app.theme.tabBarStyleRef,
                                LayoutOverride{}, &node->tabLayout))
            {
                // Between the tabs, the strip drags the window.
                if (inTitleBar) app.TitleBarCaption(node->tabBarID);
                const int count = static_cast<int>(node->panelIds.size());
                if (count > 0 && (node->selectedTab < 0 || node->selectedTab >= count))
                    node->selectedTab = std::clamp(node->selectedTab, 0, count - 1);

                // ----- Cross-container phantom tab detection -----
                // A tab dragged from another bar over this one gets a phantom at the
                // insertion point so the real tabs shift apart, like within-bar reorder.
                auto& drag = app.ReorderDrag();
                const auto& dragInfo = context.tabDrag.Info();
                tachyon::int2 mousePos = drag.cursorScreen;
                bool emitPhantom = false;
                int phantomIdx = 0;
                tachyon::ElementRef phantomRef {};

                if (drag.IsPressed() && drag.groupID != node->tabBarID
                    && dragInfo.panelID != tachyon::ID::Invalid()
                    && !node->cachedTabRects.empty()
                    && node->cachedTabBarRect.w > 0 && node->cachedTabBarRect.h > 0
                    && TabBarDropHitRect(node).Contains(mousePos))
                {
                    emitPhantom = true;
                    phantomIdx = TabInsertionIndex(*node, mousePos);
                    phantomIdx = std::clamp(phantomIdx, 0, count);
                }

                // The group holding the focus, in its panel (as built last frame) or on its
                // tabs, marks its tabs, so the panel the keyboard reaches is told apart from
                // the other groups' shown ones.
                const auto& interaction = app.guiStateManager.Interaction();
                const bool holdsFocus = interaction.IsFocusWithin(node->lastContentID) || interaction.IsFocusWithin(node->tabBarID);
                const tachyon::StyleRef tabStyle = inTitleBar ? (holdsFocus ? app.theme.titleBarTabPanelFocusedStyleRef : app.theme.titleBarTabStyleRef)
                                                              : (holdsFocus ? app.theme.tabPanelFocusedStyleRef : app.theme.tabStyleRef);
                for (int i = 0; i < count; ++i)
                {
                    if (emitPhantom && i == phantomIdx)
                        phantomRef = EmitPhantomTab(app, dragInfo);

                    auto it = layout->panels.find(node->panelIds[i]);
                    if (it == layout->panels.end()) continue;
                    app.Tab(it->second.id, { it->second.icon, it->second.title }, tabStyle);
                }

                if (emitPhantom && phantomIdx >= count)
                    phantomRef = EmitPhantomTab(app, dragInfo);

                // "+" right after the last tab: the panels that can be added to this group. The
                // tabs that fit leave room for it.
                auto& fit = app.guiStateManager.GetElementDataStore().GetOrCreate<TabBarMemory>(node->tabBarID);
                if (layout->newTabMenu)
                {
                    [[maybe_unused]] const bool pushed = app.idManager.PushParent(node->tabBarID);
                    const tachyon::ID plusID = app.idManager.AllocateDynamicID("new_tab");
                    if (pushed) (void)app.idManager.PopParent();
                    if (app.BeginMenu(plusID, { app.theme.addIcon, {}, "Add a tab" }, app.theme.iconMenuButtonStyleRef,
                                      app.theme.menuStyleRef, app.theme.menuItemRowStyleRef, LayoutOverride{}.NoGrow().NoShrink()))
                        layout->newTabMenu(*layout, node->nodeID);
                    app.EndMenu();
                    if (const ElementRef ref = app.elementStorage.FindElementRefByID(plusID); ref.IsValid())
                        [[maybe_unused]] auto added = app.elementStorage.AddPostLayout(ref, [&app, barID = node->tabBarID](PostLayoutContext& ctx)
                            { app.guiStateManager.GetElementDataStore().GetOrCreate<TabBarMemory>(barID).trailingWidth = ctx.ElementRect().w; });
                }
                else
                    fit.trailingWidth = 0;

                // Phantom follows the mouse and renders on top.
                if (emitPhantom && app.elementStorage.IsValidRef(phantomRef))
                {
                    int16_t offsetX = ComputePhantomOffsetX(node, phantomIdx, dragInfo.tabWidth, drag, mousePos);
                    auto& elemRect = app.elementStorage.GetElementRectUnsafe(phantomRef);
                    auto pc = LayoutOverride{}.Relative(offsetX, 0);
                    elemRect.constraints.x = pc.x;
                    elemRect.constraints.y = pc.y;

                    app.windowRegistry.MoveSubtreeToEnd(phantomRef);
                }

                app.EndTabBar();
            }
            if (inTitleBar)
            {
                (void)app.idManager.PushParent(node->nodeID);
                EndDockTitleBar(app, context, layout);
                (void)app.idManager.PopParent();
                app.BeginArea(GetStyles(app, context).dockWindowPanelStyleRef, tachyon::LayoutOverride{}.FlexGrow(1));
            }

            // ----- Content area -----
            node->lastContentID      = tachyon::ID::Invalid();
            node->lastContentPanelID = tachyon::ID::Invalid();
            const int count = static_cast<int>(node->panelIds.size());
            if (count > 0 && node->selectedTab >= 0 && node->selectedTab < count)
            {
                const tachyon::ID selectedPanelID = node->panelIds[node->selectedTab];
                (void)app.idManager.PushParent(selectedPanelID);
                tachyon::ID contentID = app.idManager.AllocateDynamicID("dock_content");
                (void)app.idManager.PopParent();
                node->lastContentID      = contentID;
                node->lastContentPanelID = selectedPanelID;
                // Record panel->content so InvalidatePanel(app, context, panelId) can resolve it.
                NotePanelContentID(app, context, selectedPanelID, contentID);

                auto panelIt = layout->panels.find(selectedPanelID);
                if (panelIt != layout->panels.end())
                {
                    auto& scrollManagement = app.guiStateManager.GetScrollManagement();
                    auto handle = scrollManagement.GetOrCreateScrollOffsetHandle(contentID);
                    scrollManagement.SetScrollOffset(handle, panelIt->second.scrollOffset);
                }

                // Panels are cached by default; a panel's cacheSignature can
                // version the cache (return a value) or opt out (return nullopt).
                std::optional<uint64_t> cacheKey; // nullopt -> not cached (plain BeginArea)
                if (panelIt != layout->panels.end())
                {
                    cacheKey = uint64_t(0); // default: cache with a constant signature
                    if (panelIt->second.cacheSignature)
                        cacheKey = panelIt->second.cacheSignature();
                }

                if (cacheKey.has_value())
                {
                    // BeginCached is the content container: it scopes the panel's
                    // dynamic IDs under contentID and skips onPanelGUI on a cache hit.
                    if (app.BeginCached(contentID, GetStyles(app, context).dockContentStyleRef, *cacheKey, {}))
                    {
                        if (panelIt != layout->panels.end() && panelIt->second.onPanelGUI)
                            panelIt->second.onPanelGUI();
                    }
                    app.EndCached();
                }
                else if (app.BeginArea(contentID, GetStyles(app, context).dockContentStyleRef, {}))
                {
                    // Opted out (or no panel): scope the panel's dynamic IDs under
                    // its content area so they can't leak their counter into the
                    // dock or sibling panels.
                    (void)app.idManager.PushParent(contentID);
                    if (panelIt != layout->panels.end() && panelIt->second.onPanelGUI)
                        panelIt->second.onPanelGUI();
                    (void)app.idManager.PopParent();
                    app.EndArea();
                }
            }
            if (inTitleBar)
                app.EndArea();

            VERIFY(app.elementStorage.EndChildren());
        }

        void EmitDockSplit(GUIApplication& app, Context& context, tachyon::docking::DockingLayout* layout, DockNode* node)
        {
            const bool horizontal = IsHorizontalSplit(node->mode);
            const bool pinSecond  = PinsSecondChild(node->mode);

            tachyon::Element container{};
            container.id       = node->nodeID;
            container.styleRef = horizontal ? GetStyles(app, context).dockSplitHorzStyleRef : GetStyles(app, context).dockSplitVertStyleRef;
            container.state    = app.guiStateManager.GetCurrentState(node->nodeID);
            app.RegisterElement(std::move(container), {});
            VERIFY(app.elementStorage.BeginChildren());

            EmitDockNode(app, context, layout, node->first.get());

            // Pin the sized child: first by default, second when pinSecond.
            if (!pinSecond)
            {
                auto childRef = app.elementStorage.FindElementRefByID(node->first->nodeID);
                if (auto* childRect = app.elementStorage.GetElementRectPtr(childRef))
                {
                    if (horizontal) childRect->constraints.width.value  = app.styleManager.Px(node->splitSize.value);
                    else            childRect->constraints.height.value = app.styleManager.Px(node->splitSize.value);
                    childRect->constraints.flex.grow   = 0;
                    childRect->constraints.flex.shrink = 0;
                }
            }

            {
                tachyon::ID sizerID = app.idManager.AllocateDynamicID("dock_sizer");
                tachyon::Element sizer{};
                sizer.id       = sizerID;
                sizer.styleRef = horizontal ? GetStyles(app, context).dockSizerHorzStyleRef : GetStyles(app, context).dockSizerVertStyleRef;
                sizer.state    = app.guiStateManager.GetCurrentState(sizerID);
                // Last frame's laid-out extent bounds the split so a shrunken window or a long
                // drag can't squeeze the other child below its minimum. No extent yet: unbounded.
                // Split sizes are CSS pixels, so the extent is converted to them.
                const float uiScale = app.styleManager.GetUIScale();
                const int extent = int(float(horizontal ? node->cachedSplitRect.w : node->cachedSplitRect.h) / uiScale);
                SplitSizeRange range { node->minFirstSize.value, node->minFirstSize.value + 10000 };
                if (extent > 0)
                {
                    range = ComputeSplitSizeRange(*node, extent, kSizerThickness);
                    node->splitSize = std::clamp(node->splitSize.value, range.min, range.max);
                }
                if (horizontal)
                {
                    sizer.eventHandler = MakeHorizontalSizerHandler(
                        app.guiStateManager, app.elementStorage, node->splitSize.value, range.min, range.max,
                        nullptr, nullptr, pinSecond, uiScale);
                    app.RegisterElement(std::move(sizer), LayoutOverride::FixedWidth(CssPx(kSizerThickness)));
                }
                else
                {
                    sizer.eventHandler = MakeVerticalSizerHandler(
                        app.guiStateManager, app.elementStorage, node->splitSize.value, range.min, range.max,
                        nullptr, nullptr, pinSecond, uiScale);
                    app.RegisterElement(std::move(sizer), LayoutOverride::FixedHeight(CssPx(kSizerThickness)));
                }
            }

            EmitDockNode(app, context, layout, node->second.get());

            // When pinSecond, pin the second child after it's been emitted.
            if (pinSecond)
            {
                auto childRef = app.elementStorage.FindElementRefByID(node->second->nodeID);
                if (auto* childRect = app.elementStorage.GetElementRectPtr(childRef))
                {
                    if (horizontal) childRect->constraints.width.value  = app.styleManager.Px(node->splitSize.value);
                    else            childRect->constraints.height.value = app.styleManager.Px(node->splitSize.value);
                    childRect->constraints.flex.grow   = 0;
                    childRect->constraints.flex.shrink = 0;
                }
            }

            VERIFY(app.elementStorage.EndChildren());
        }

        void EmitDockNode(GUIApplication& app, Context& context, tachyon::docking::DockingLayout* layout, DockNode* node)
        {
            if (!node) return;
            if (node->isLeaf) EmitDockLeaf(app, context, layout, node);
            else              EmitDockSplit(app, context, layout, node);
        }
    } // namespace

    // ---------------------------------------------------------------------------
    // Per-frame docking bookkeeping
    // ---------------------------------------------------------------------------

    void BeginFrame(GUIApplication& app, Context& context)
    {
        context.closedPanels.clear();   // the last frame that could point into them is drawn
        context.layoutsThisFrame.clear();
        if (!app.ReorderDrag().IsPressed())
        {
            context.tabDrag.Info() = {};
            context.documentDrag = {};
        }
        ApplyDocumentMove(app, context);   // last frame's sets are still alive: nothing has been built yet
        context.documentSetsThisFrame.clear();
    }

    void EndFrame(GUIApplication& app, Context& context)
    {
        SyncDockingScrollOffsets(app, context);
        SyncDocumentRects(app, context);
    }

    // ---------------------------------------------------------------------------
    // Panel lifecycle (onEnable / onDisable)
    // ---------------------------------------------------------------------------

    namespace
    {
        // Walk the dock tree, calling visit(panelId) for each leaf's currently
        // selected tab. Panels in non-selected tabs and panels not in the tree
        // at all are skipped - those are the "hidden" ones.
        template <typename F>
        void ForEachVisiblePanelID(const DockNode* node, F&& visit)
        {
            if (!node) return;
            if (node->isLeaf)
            {
                const int n = (int)node->panelIds.size();
                if (n > 0 && node->selectedTab >= 0 && node->selectedTab < n)
                    visit(node->panelIds[node->selectedTab]);
                return;
            }
            ForEachVisiblePanelID(node->first.get(),  visit);
            ForEachVisiblePanelID(node->second.get(), visit);
        }
    }

    void DisableAllPanels(GUIApplication&, Context&, DockingLayout& layout)
    {
        for (auto& [id, panel] : layout.panels)
        {
            if (!panel.internal.enabled) continue;
            if (panel.onDisable) panel.onDisable();
            panel.internal.enabled = false;
        }
    }

    void EnableVisiblePanels(GUIApplication&, Context&, DockingLayout& layout)
    {
        // Mark visible panels first so we can do the disable pass with a
        // single tree walk instead of one walk per panel.
        std::unordered_set<tachyon::ID> visible;
        ForEachVisiblePanelID(layout.root.get(), [&](tachyon::ID pid) { visible.insert(pid); });

        // Disable panels that are enabled but no longer visible.
        for (auto& [id, panel] : layout.panels)
        {
            if (panel.internal.enabled && !visible.count(id))
            {
                if (panel.onDisable) panel.onDisable();
                panel.internal.enabled = false;
            }
        }

        // Enable panels that are visible but not yet enabled.
        for (tachyon::ID pid : visible)
        {
            auto it = layout.panels.find(pid);
            if (it == layout.panels.end()) continue;
            Panel& panel = it->second;
            if (panel.internal.enabled) continue;
            if (panel.onEnable) panel.onEnable();
            panel.internal.enabled = true;
        }
    }

    // ---------------------------------------------------------------------------
    // Application API
    // ---------------------------------------------------------------------------

    // Drops tabs naming a panel the layout no longer has (an app erased it): each tab's
    // index must stay its panel's index in panelIds, which Close and selection go by.
    static void DropMissingPanels(DockNode* node, const DockingLayout& layout)
    {
        if (node == nullptr)
            return;
        if (!node->isLeaf)
        {
            DropMissingPanels(node->first.get(), layout);
            DropMissingPanels(node->second.get(), layout);
            return;
        }
        for (int i = int(node->panelIds.size()); i-- > 0; )
            if (!layout.panels.contains(node->panelIds[size_t(i)]))
                CloseLeafTab(*node, i);
    }

    bool BeginDockingContainer(GUIApplication& app, Context& context, ID id, DockingLayout* layout, StyleRef style, LayoutOverride&& constraints)
    {
        context.dockingState = {};
        context.dockingState.containerID = id;
        context.dockingState.layout      = layout;

        if (layout)
        {
            context.layoutsThisFrame.push_back(layout);
            // Stamp the hosting OS window so cross-window drops can raise
            // the destination after the source window is destroyed.
            layout->hostWindowID = app.CurrentWindowID();
        }

        tachyon::Element container{};
        container.id       = id;
        container.styleRef = style;
        container.state    = app.guiStateManager.GetCurrentState(id);
        app.RegisterElement(std::move(container), std::move(constraints));
        VERIFY(app.elementStorage.BeginChildren());

        if (!layout) return true;

        DropMissingPanels(layout->root.get(), *layout);
        CollapseEmptyLeaves(layout->root, &app.idManager);
        AssignMissingNodeIDs(layout->root.get(), app.idManager);

        // Fire onEnable/onDisable transitions before any panel's onPanelGUI
        // runs, so a freshly-visible panel's resources are ready by emit time.
        EnableVisiblePanels(app, context, *layout);

        if (layout->root && !(layout->root->isLeaf && layout->root->panelIds.empty()))
            EmitDockNode(app, context, layout, layout->root.get());
        return true;
    }

    void EndDockingContainer(GUIApplication& app, Context& context)
    {
        VERIFY(app.elementStorage.EndChildren());
        context.dockingState = {};
    }

    // ---------------------------------------------------------------------------
    // Panel transfer helper
    // ---------------------------------------------------------------------------

    void TransferPanel(tachyon::ID panelID, DockNode* sourceNode,
                                    DockingLayout* sourceLayout,
                                    DockingLayout* targetLayout)
    {
        // Remove from source node's panel list
        auto it = std::find(sourceNode->panelIds.begin(), sourceNode->panelIds.end(), panelID);
        if (it != sourceNode->panelIds.end())
        {
            int removedIdx = (int)(it - sourceNode->panelIds.begin());
            sourceNode->panelIds.erase(it);
            int cnt = (int)sourceNode->panelIds.size();
            if (cnt == 0) { sourceNode->selectedTab = 0; }
            else
            {
                int sel = sourceNode->selectedTab;
                if (removedIdx < sel) sel -= 1;
                if (sel >= cnt) sel = cnt - 1;
                if (sel < 0) sel = 0;
                sourceNode->selectedTab = sel;
            }
        }

        // Move Panel object between layouts (if they differ and targetLayout is given)
        if (targetLayout && targetLayout != sourceLayout && sourceLayout)
        {
            auto panelIt = sourceLayout->panels.find(panelID);
            if (panelIt != sourceLayout->panels.end())
            {
                targetLayout->panels[panelID] = std::move(panelIt->second);
                sourceLayout->panels.erase(panelIt);
            }
        }
    }

    // ---------------------------------------------------------------------------
    // Hit-testing
    // ---------------------------------------------------------------------------

    tachyon::docking::DockLeafResult FindDockLeafAtScreenPos(GUIApplication& app, Context& context, int2 screenPos)
    {
        DockLeafResult found {};
        auto walk = [&app, screenPos, &found](auto& self, DockNode* node, DockingLayout* layout) -> void
        {
            if (!node || found.leaf) return;
            if (node->isLeaf)
            {
                auto ref = app.elementStorage.FindElementRefByID(node->tabBarID);
                if (const auto* rectPtr = app.elementStorage.GetElementRectPtr(ref))
                    if (rectPtr->rect.Contains(screenPos))
                        found = { node, layout };
                return;
            }
            self(self, node->first.get(),  layout);
            if (!found.leaf) self(self, node->second.get(), layout);
        };

        for (DockingLayout* layout : context.layoutsThisFrame)
        {
            if (!layout || found.leaf) break;
            walk(walk, layout->root.get(), layout);
        }
        return found;
    }

    DockNode* FindDockLeafTabBarCachedAtScreenPos(GUIApplication&, Context& context, int2 screenPos)
    {
        DockNode* found = nullptr;
        auto walk = [screenPos, &found](auto& self, DockNode* node) -> void
        {
            if (!node || found) return;
            if (node->isLeaf)
            {
                if (node->cachedTabBarRect.w > 0 && node->cachedTabBarRect.h > 0
                    && TabBarDropHitRect(node).Contains(screenPos))
                    found = node;
                return;
            }
            self(self, node->first.get());
            if (!found) self(self, node->second.get());
        };

        for (DockingLayout* layout : context.layoutsThisFrame)
        {
            if (!layout || found) break;
            walk(walk, layout->root.get());
        }
        return found;
    }

    tachyon::docking::DockDropResult FindDockDropTargetAtScreenPos(GUIApplication&, Context& context, int2 screenPos)
    {
        // Uses last frame's cachedContentRect; called during construction, before layout.
        DockDropResult result {};
        auto walk = [screenPos, &result](auto& self, DockNode* node, DockingLayout* layout) -> void
        {
            if (!node || result.target.leaf) return;
            if (node->isLeaf)
            {
                if (node->cachedContentRect.w > 0 && node->cachedContentRect.h > 0)
                {
                    DockDropZone zone = ComputeDropZone(node->cachedContentRect, screenPos);
                    if (zone != DockDropZone::None)
                    {
                        result = { { node, zone }, layout };
                        return;
                    }
                }
                return;
            }
            self(self, node->first.get(), layout);
            if (!result.target.leaf) self(self, node->second.get(), layout);
        };

        for (DockingLayout* layout : context.layoutsThisFrame)
        {
            if (!layout || result.target.leaf) break;
            walk(walk, layout->root.get(), layout);
        }
        return result;
    }

    // ---------------------------------------------------------------------------
    // Floating dock windows
    // ---------------------------------------------------------------------------

    void CloseDockedPanel(GUIApplication& app, Context& context, DockingLayout& layout, DockNode& leaf, int tabIndex)
    {
        if (!leaf.isLeaf || tabIndex < 0 || tabIndex >= int(leaf.panelIds.size())) return;
        const tachyon::ID panelID = leaf.panelIds[size_t(tabIndex)];
        CloseLeafTab(leaf, tabIndex);

        // Closing is permanent: the panel and its state are destroyed (a new
        // panel can be created later), after its onDisable if it was shown.
        ClosePanel(app, context, layout, panelID);
    }

    void ClosePanel(GUIApplication& app, Context& context, DockingLayout& layout, ID panelID)
    {
        if (layout.root)
            (void)RemovePanel(layout.root, panelID, &app.idManager);
        auto it = layout.panels.find(panelID);
        if (it == layout.panels.end()) return;
        if (it->second.internal.enabled && it->second.onDisable) it->second.onDisable();
        if (it->second.internal.ownsID) app.idManager.ReleaseStaticID(panelID);
        // Out of the layout now; destroyed when the next frame starts. Closed while input is
        // handled, this frame's drawing, recorded after, may still point into what it holds
        // (a viewport's scene, a custom draw).
        context.closedPanels.push_back(std::move(it->second));
        layout.panels.erase(it);
    }

    void ErasePanels(GUIApplication& app, Context& context, DockingLayout& layout)
    {
        DisableAllPanels(app, context, layout);
        for (auto& [id, panel] : layout.panels)
        {
            if (panel.internal.ownsID)
                app.idManager.ReleaseStaticID(id);
            context.closedPanels.push_back(std::move(panel));   // as ClosePanel: gone next frame
        }
        layout.panels.clear();
    }

    void CloseFloatingDockWindow(GUIApplication& app, Context& context, size_t index)
    {
        if (index >= context.floatingDockWindows.size()) return;
        auto& fw = *context.floatingDockWindows[index];
        // Closing the window closes its panels for good: they're disabled and
        // destroyed with the window's layout, and every ID it held is released.
        ErasePanels(app, context, fw.layout);
        ReleaseDockTreeIDs(fw.layout.root.get(), &app.idManager);
        fw.layout.root.reset();
        app.idManager.ReleaseStaticID(fw.windowID);
        context.floatingDockWindows.erase(context.floatingDockWindows.begin() + (ptrdiff_t)index);
    }

    bool FloatPanel(GUIApplication& app, Context& context, DockingLayout& layout, ID panelID, int2 screenPos)
    {
        DockNode* leaf = nullptr;
        auto find = [&](auto& self, DockNode* node) -> void
        {
            if (!node || leaf) return;
            if (node->isLeaf)
            {
                if (std::find(node->panelIds.begin(), node->panelIds.end(), panelID) != node->panelIds.end()) leaf = node;
                return;
            }
            self(self, node->first.get());
            self(self, node->second.get());
        };
        find(find, layout.root.get());
        auto panelIt = layout.panels.find(panelID);
        if (!leaf || panelIt == layout.panels.end()) return false;

        TransferPanel(panelID, leaf, &layout, nullptr);
        auto fw = std::make_unique<FloatingDockWindow>();
        fw->windowID      = app.idManager.CreateStaticID();
        fw->spawnPosition = screenPos;
        fw->layout.root   = MakeLeaf({ panelID });
        fw->layout.panels[panelID] = std::move(panelIt->second);
        layout.panels.erase(panelIt);
        // Dock returns it here; floated from another torn-off window, to that one's home.
        fw->home       = &layout;
        fw->homeLeafID = leaf->nodeID;
        for (const auto& other : context.floatingDockWindows)
            if (&other->layout == &layout) { fw->home = other->home; fw->homeLeafID = other->homeLeafID; }
        context.floatingDockWindows.push_back(std::move(fw));
        return true;
    }

    void DockFloatingWindow(GUIApplication& app, Context& context, FloatingDockWindow& fw)
    {
        fw.dockRequested = false;
        // Its home must still be docked this frame (not a closed window's layout).
        DockingLayout* home = fw.home;
        if (home == &fw.layout)
            return;
        if (std::find(context.layoutsThisFrame.begin(), context.layoutsThisFrame.end(), home) == context.layoutsThisFrame.end())
        {
            // A document that's open but not shown: show it, and dock once it's built.
            if (ActivateDocumentOf(app, context, home))
                fw.dockRequested = true;
            return;
        }
        if (!home->root)
            return;

        // The leaf it came from, else the first one.
        DockNode* target = nullptr;
        auto find = [&](auto& self, DockNode* node) -> void
        {
            if (!node || (target && target->nodeID == fw.homeLeafID)) return;
            if (node->isLeaf)
            {
                if (!target || node->nodeID == fw.homeLeafID) target = node;
                return;
            }
            self(self, node->first.get());
            self(self, node->second.get());
        };
        find(find, home->root.get());
        if (!target) return;

        // Every panel, in order, as tabs there; the last one selected.
        std::vector<std::pair<DockNode*, ID>> moves;
        auto collect = [&](auto& self, DockNode* node) -> void
        {
            if (!node) return;
            if (node->isLeaf) { for (ID id : node->panelIds) moves.push_back({ node, id }); return; }
            self(self, node->first.get());
            self(self, node->second.get());
        };
        collect(collect, fw.layout.root.get());
        for (auto& [leaf, panelID] : moves)
        {
            TransferPanel(panelID, leaf, &fw.layout, home);
            target->panelIds.push_back(panelID);
        }
        if (!moves.empty())
            target->selectedTab = int(target->panelIds.size()) - 1;
        CollapseEmptyLeaves(fw.layout.root, &app.idManager);
        if (home->hostWindowID != ID::Invalid())
            app.windowManager->BringToFront(home->hostWindowID);
    }

    void EmitFloatingDockWindows(GUIApplication& app, Context& context)
    {
        EmitFloatingDockWindowsOf(app, context, nullptr);
    }

    void EmitFloatingDockWindows(GUIApplication& app, Context& context, const DocumentSet& documents)
    {
        EmitFloatingDockWindowsOf(app, context, &documents);
    }

    void EmitFloatingDockWindowsOf(GUIApplication& app, Context& context, const DocumentSet* documents)
    {
        const Styles& styles = GetStyles(app, context);
        // A set's: those torn from its documents, wherever they were torn from since.
        auto ofSet = [documents](const FloatingDockWindow& fw)
        {
            if (!documents)
                return true;
            for (const auto& document : documents->documents)
                if (fw.home == &document->layout)
                    return true;
            return false;
        };
        for (size_t i = 0; i < context.floatingDockWindows.size(); )
        {
            auto& fw = *context.floatingDockWindows[i];
            if (!ofSet(fw))
            {
                ++i;
                continue;
            }
            if (fw.dockRequested)
                DockFloatingWindow(app, context, fw);

            // Check if layout is empty (all panels were dragged out)
            bool isEmpty = !fw.layout.root
                        || (fw.layout.root->isLeaf && fw.layout.root->panelIds.empty());
            if (isEmpty)
            {
                CloseFloatingDockWindow(app, context, i);
                continue;
            }

            // Determine window title from selected tab
            std::string title = "Panel";
            if (fw.layout.root && fw.layout.root->isLeaf && !fw.layout.root->panelIds.empty())
            {
                int sel = std::clamp(fw.layout.root->selectedTab, 0,
                                     (int)fw.layout.root->panelIds.size() - 1);
                auto pIt = fw.layout.panels.find(fw.layout.root->panelIds[sel]);
                if (pIt != fw.layout.panels.end())
                    title = pIt->second.title;
            }

            auto constraints = LayoutOverride::FixedSize(400, 300);
            if (!fw.positioned)
            {
                // First frame: place the window at the mouse position where
                // the tab was released. After this the OS window manager tracks
                // the position (UserControlled), so we only set Fixed once.
                constraints.x = PositionConstraintAxis::Fixed(
                    static_cast<int16_t>(fw.spawnPosition.x));
                constraints.y = PositionConstraintAxis::Fixed(
                    static_cast<int16_t>(fw.spawnPosition.y));
                fw.positioned = true;
            }
            const bool open = app.BeginWindow(fw.windowID, title, styles.dockWindowStyleRef, std::move(constraints),
                                          ElementFlags::WindowUserControlled | ElementFlags::WindowCustomTitleBar | ElementFlags::WindowCloseWithParent);
            if (open)
            {
                // Custom chrome: a lone leaf puts its tabs in the title bar; a split gets a bar
                // with the window's name over it.
                fw.layout.tabsInTitleBar = fw.layout.root && fw.layout.root->isLeaf;
                fw.layout.onDock = fw.home ? std::function<void()>([&fw] { fw.dockRequested = true; }) : std::function<void()>{};
                if (fw.home)
                    fw.layout.newTabMenu = fw.home->newTabMenu;
                tachyon::ID containerID = app.idManager.AllocateDynamicID("floating_dock_container");
                if (fw.layout.tabsInTitleBar)
                    BeginDockingContainer(app, context, containerID, &fw.layout);
                else
                {
                    (void)app.idManager.PushParent(fw.windowID);
                    BeginDockTitleBar(app, app.idManager.AllocateDynamicID("dock_title_bar"));
                    app.Text(app.idManager.AllocateDynamicID("dock_title"), title, app.theme.titleBarTitleStyleRef, LayoutOverride{}.FlexGrow(1));
                    EndDockTitleBar(app, context, &fw.layout);
                    (void)app.idManager.PopParent();
                    BeginDockingContainer(app, context, containerID, &fw.layout, styles.dockWindowBodyStyleRef);
                }
                EndDockingContainer(app, context);
            }
            app.EndWindow();
            if (open)
                ++i;
            else
                CloseFloatingDockWindow(app, context, i);   // closed by the user
        }
    }

    // ---------------------------------------------------------------------------
    // Scroll offset sync
    // ---------------------------------------------------------------------------

    void SyncDockingScrollOffsets(GUIApplication& app, Context& context)
    {
        auto walk = [&app](auto& self, DockNode* node, DockingLayout* layout) -> void
        {
            if (!node || !layout) return;
            if (node->isLeaf)
            {
                if (node->lastContentID == ID::Invalid())      return;
                if (node->lastContentPanelID == ID::Invalid())  return;
                auto panelIt = layout->panels.find(node->lastContentPanelID);
                if (panelIt == layout->panels.end()) return;

                auto& scrollManagement = app.guiStateManager.GetScrollManagement();
                auto handle = scrollManagement.GetScrollOffsetHandle(node->lastContentID);
                if (handle != ScrollOffsetHandle::Invalid)
                    panelIt->second.scrollOffset = scrollManagement.GetScrollOffset(handle);

                // Cache rects for next frame's construction-time hit-testing and overlays.
                auto contentRef = app.elementStorage.FindElementRefByID(node->lastContentID);
                if (const auto* rectPtr = app.elementStorage.GetElementRectPtr(contentRef))
                    node->cachedContentRect = rectPtr->rect;
                auto leafRef = app.elementStorage.FindElementRefByID(node->nodeID);
                if (const auto* leafRectPtr = app.elementStorage.GetElementRectPtr(leafRef))
                    node->cachedLeafRect = leafRectPtr->rect;

                // Cache tab bar and tab rects for cross-container insertion. Tabs are looked
                // up by panel ID so the phantom is excluded (avoids feedback oscillation).
                node->cachedTabRects.clear();
                auto tabBarRef = app.elementStorage.FindElementRefByID(node->tabBarID);
                if (const auto* tabBarRectPtr = app.elementStorage.GetElementRectPtr(tabBarRef))
                    node->cachedTabBarRect = tabBarRectPtr->rect;
                // One per panel, so the index is the panel's; an empty rect for a tab that's in
                // the overflow list rather than the bar.
                for (const auto& panelId : node->panelIds)
                {
                    auto tabRef = app.elementStorage.FindElementRefByID(panelId);
                    const auto* r = app.elementStorage.GetElementRectPtr(tabRef);
                    node->cachedTabRects.push_back(r ? r->rect : IntRect{});
                }
                return;
            }
            auto splitRef = app.elementStorage.FindElementRefByID(node->nodeID);
            if (const auto* splitRectPtr = app.elementStorage.GetElementRectPtr(splitRef))
                node->cachedSplitRect = splitRectPtr->rect;
            self(self, node->first.get(),  layout);
            self(self, node->second.get(), layout);
        };

        for (DockingLayout* layout : context.layoutsThisFrame)
        {
            if (!layout) continue;
            walk(walk, layout->root.get(), layout);
        }
        // context.layoutsThisFrame stays: onDragOut, run during input dispatch, reads it.
        // BeginFrame clears it.
    }
    void ReportChangedPanels(GUIApplication& app, Context& context, std::span<const ID> actedOn)
    {
        if (actedOn.empty() || context.layoutsThisFrame.empty())
            return;
        // Each element's ancestors: a panel holds it when its content area is one of them.
        std::vector<ID> ancestors;
        for (const ID id : actedOn)
            for (ElementRef r = app.elementStorage.FindElementRefByID(id); r != ElementRef::Invalid(); r = app.elementStorage.GetParentRef(r))
                if (const Element* e = app.elementStorage.GetElementPtr(r))
                    ancestors.push_back(e->id);
        if (ancestors.empty())
            return;
        // Gathered first: an onChanged may change the layouts.
        std::vector<std::function<void()>> calls;
        for (DockingLayout* layout : context.layoutsThisFrame)
            for (auto& [panelID, panel] : layout->panels)
            {
                if (!panel.onChanged)
                    continue;
                const ID* content = context.panelContentIDs.Find(panelID);
                if (content && std::find(ancestors.begin(), ancestors.end(), *content) != ancestors.end())
                    calls.push_back(panel.onChanged);
            }
        for (const std::function<void()>& call : calls)
            call();
    }
}