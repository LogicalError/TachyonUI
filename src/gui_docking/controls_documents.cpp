#include <gui_docking/gui_docking_internal.h>

#include <gui_docking/gui_dock_node.h>

#include <algorithm>
#include <string>

namespace tachyon::docking
{

    // ---------------------------------------------------------------------------
    // Documents: the level above panels. A bar of tabs, one per document, each in its
    // type's colors, over the active document's docking container.
    // ---------------------------------------------------------------------------

    namespace
    {
        // A document type's classes, or the plain ones when the theme has none for it.
        struct KindStyles
        {
            StyleRef tab;
            StyleRef name;
            StyleRef line;
        };

        KindStyles StylesOf(GUIApplication& app, Context& context, std::string_view kind)
        {
            auto find = [&](std::string_view part, StyleRef plain)
            {
                if (kind.empty())
                    return plain;
                std::string cssClass = "document-";
                cssClass.append(part).append("-").append(kind);
                const Result<StyleRef> found = app.theme.FindStyle(cssClass);
                return found ? *found : plain;
            };
            return { find("tab", GetStyles(app, context).documentTabStyleRef),
                     find("name", GetStyles(app, context).documentNameStyleRef),
                     find("line", GetStyles(app, context).documentLineStyleRef) };
        }

        // Moves a document within the set; the active one stays active.
        void MoveDocument(DocumentSet& set, int from, int to)
        {
            const int count = int(set.documents.size());
            if (from == to || from < 0 || from >= count || to < 0 || to >= count)
                return;
            std::unique_ptr<Document> moved = std::move(set.documents[size_t(from)]);
            set.documents.erase(set.documents.begin() + from);
            set.documents.insert(set.documents.begin() + to, std::move(moved));
            if (set.active == from)
                set.active = to;
            else if (from < to && set.active > from && set.active <= to)
                --set.active;
            else if (from > to && set.active >= to && set.active < from)
                ++set.active;
        }

        // Where a document dropped at `x` goes in `set`: before the first tab whose middle is
        // past it (last frame's tabs; one left out of the bar is skipped).
        int InsertionIndex(const DocumentSet& set, int32_t x)
        {
            const auto& rects = set.internal.tabRects;
            for (size_t i = 0; i < rects.size() && i < set.documents.size(); ++i)
                if (rects[i].w > 0 && x < rects[i].x + rects[i].w / 2)
                    return int(i);
            return int(set.documents.size());
        }

        // A dragged document's tab, as it looks active: its kind's tab and name.
        ElementRef DocumentTabPreview(GUIApplication& app, Context& context, const Document& document, ID id, LayoutOverride&& constraints)
        {
            const KindStyles kindStyles = StylesOf(app, context, document.kind);
            const ElementRef ref = app.RegisterElement(tachyon::Element{ .id = id, .styleRef = kindStyles.tab, .flags = ElementFlags::NoInput,
                                                                         .state = ElementState::Selected }, std::move(constraints));
            VERIFY(app.elementStorage.BeginChildren());
            [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);
            const ID nameID = app.idManager.AllocateDynamicID("name");
            app.RegisterElement(tachyon::Element{
                .id       = nameID,
                .textID   = app.textSystem->RegisterText(nameID, document.icon, document.name, kindStyles.name, ElementState::Selected),
                .styleRef = kindStyles.name,
                .flags    = ElementFlags::NoInput,
                .state    = ElementState::Selected }, LayoutOverride::Auto());
            const ID extensionID = app.idManager.AllocateDynamicID("extension");
            app.RegisterElement(tachyon::Element{
                .id       = extensionID,
                .textID   = app.textSystem->RegisterText(extensionID, IconID::Invalid, document.extension,
                                                         GetStyles(app, context).documentExtensionStyleRef, ElementState::Selected),
                .styleRef = GetStyles(app, context).documentExtensionStyleRef,
                .flags    = ElementFlags::NoInput,
                .state    = ElementState::Selected }, LayoutOverride::Auto());
            if (pushed)
                (void)app.idManager.PopParent();
            VERIFY(app.elementStorage.EndChildren());
            return ref;
        }

        // At the cursor, the window a drop would make: its document bar with the tab, over an
        // empty workspace.
        void DocumentGhost(GUIApplication& app, Context& context, const Document& document, int2 cursor)
        {
            const int2 size{ app.styleManager.Px(260), app.styleManager.Px(150) };
            if (app.BeginCursorGhostWindow(app.DragGhostWindowID(), cursor, size,
                                           app.theme.mainWindowStyleRef))
            {
                app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID("document_ghost_bar"),
                                                      .styleRef = GetStyles(app, context).documentBarStyleRef }, LayoutOverride::Auto());
                VERIFY(app.elementStorage.BeginChildren());
                app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID("document_ghost_row"),
                                                      .styleRef = GetStyles(app, context).documentRowStyleRef }, LayoutOverride::Auto());
                VERIFY(app.elementStorage.BeginChildren());
                DocumentTabPreview(app, context, document, app.idManager.AllocateDynamicID("document_ghost_tab"), LayoutOverride::Auto());
                VERIFY(app.elementStorage.EndChildren());
                app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID("document_ghost_line"),
                                                      .styleRef = StylesOf(app, context, document.kind).line }, LayoutOverride::Auto());
                VERIFY(app.elementStorage.EndChildren());
            }
            app.EndGhostWindow();
        }
    }

    Document& CreateDocument(GUIApplication& app, Context&, DocumentSet& set, std::string name, std::string extension,
                                             std::string kind, IconID icon)
    {
        auto document = std::make_unique<Document>();
        document->id        = app.idManager.CreateStaticID();
        document->name      = std::move(name);
        document->extension = std::move(extension);
        document->kind      = std::move(kind);
        document->icon      = icon;
        document->internal.dockID = app.idManager.CreateStaticID();
        set.documents.push_back(std::move(document));
        if (set.documents.size() == 1)
            set.active = 0;
        return *set.documents.back();
    }

    void ForgetDockingLayout(GUIApplication& app, Context& context, DockingLayout& layout)
    {
        for (size_t i = context.floatingDockWindows.size(); i-- > 0; )
            if (context.floatingDockWindows[i]->home == &layout)
                CloseFloatingDockWindow(app, context, i);
        std::erase(context.layoutsThisFrame, &layout);
        std::erase_if(context.persistedLayouts, [&](const auto& kept) { return kept.second == &layout; });
    }

    void ReleaseDockingLayout(GUIApplication& app, Context& context, DockingLayout& layout)
    {
        ForgetDockingLayout(app, context, layout);
        ErasePanels(app, context, layout);
        ReleaseDockTreeIDs(layout.root.get(), &app.idManager);
        layout.root.reset();
    }

    void CloseDocument(GUIApplication& app, Context& context, DocumentSet& set, int index)
    {
        if (index < 0 || index >= int(set.documents.size()))
            return;
        Document& document = *set.documents[size_t(index)];

        // A drag or drop of its tab ends with it: both point at the document.
        if (context.documentDrag.document == &document)
            context.documentDrag = {};
        if (context.documentMove && context.documentMove->document == &document)
            context.documentMove.reset();

        // Its panels, and its torn-off ones, go with it; they would dock back into a layout
        // that's gone.
        ReleaseDockingLayout(app, context, document.layout);
        app.idManager.ReleaseStaticID(document.internal.dockID);
        if (document.id.GetMode() == IDMode::Static)
            app.idManager.ReleaseStaticID(document.id);
        set.documents.erase(set.documents.begin() + index);

        // The active one stays; when it was this one, the one after it (else before it).
        if (set.active > index)
            --set.active;
        set.active = std::clamp(set.active, 0, std::max(0, int(set.documents.size()) - 1));
    }

    void CloseAllDocuments(GUIApplication& app, Context& context, DocumentSet& set)
    {
        while (!set.documents.empty())
            CloseDocument(app, context, set, int(set.documents.size()) - 1);
    }

    void Documents(GUIApplication& app, Context& context, ID id, DocumentSet& set, LayoutOverride&& constraints)
    {
        const Styles& styles = GetStyles(app, context);
        app.RegisterElement(tachyon::Element{ .id = id, .styleRef = styles.documentsStyleRef, .state = app.guiStateManager.GetCurrentState(id) },
                        std::move(constraints));
        VERIFY(app.elementStorage.BeginChildren());
        [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);
        DocumentBar(app, context, app.idManager.AllocateDynamicID("document_bar"), set);
        if (pushed)
            (void)app.idManager.PopParent();
        DocumentPanels(app, context, set);
        VERIFY(app.elementStorage.EndChildren());
    }

    void DocumentBar(GUIApplication& app, Context& context, ID id, DocumentSet& set, StyleRef style, LayoutOverride&& constraints)
    {
        const Styles& styles = GetStyles(app, context);
        // The documents whose tabs asked to close, now that no handler holds on to them.
        for (size_t i = set.documents.size(); i-- > 0; )
        {
            Document& document = *set.documents[i];
            if (!document.internal.closeAsked)
                continue;
            document.internal.closeAsked = false;
            if (!set.onClose || set.onClose(document))
                CloseDocument(app, context, set, int(i));
        }
        set.active = std::clamp(set.active, 0, std::max(0, int(set.documents.size()) - 1));
        context.documentSetsThisFrame.push_back(&set);
        set.internal.hostWindowID = app.CurrentWindowID();

        // Only the active document's panels are shown.
        Document* const active = set.Active();
        for (const auto& document : set.documents)
            if (document.get() != active)
                DisableAllPanels(app, context, document->layout);

        // ---- The bar: the tabs, "+", and the list of every document ----
        set.internal.barID = id;
        app.RegisterElement(tachyon::Element{ .id = id, .styleRef = style }, std::move(constraints));
        VERIFY(app.elementStorage.BeginChildren());
        [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);
        app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID("document_row"), .styleRef = styles.documentRowStyleRef },
                        LayoutOverride::Auto());
        VERIFY(app.elementStorage.BeginChildren());

        const ID tabBarID = app.idManager.AllocateDynamicID("document_tabs");
        set.internal.tabBarID = tabBarID;
        TabBarLayout oneRow = TabBarLayout::OneRow;
        DocumentSet* const setPtr = &set;

        // A tab dropped off the bar: onto another bar it moves there, elsewhere it's torn off
        // into a window of its own; either at the next frame's start. Only document bars take
        // documents: a drop on panels is a tear-off too.
        auto onDragOut = [&app, setPtr, &context](int index, int2 screenPos)
        {
            app.windowManager->RequestCloseAllowReopen(app.DragGhostWindowID());
            if (index < 0 || index >= int(setPtr->documents.size()))
                return;
            Document* const document = setPtr->documents[size_t(index)].get();
            // Its own bar, off the tabs ("+", the empty bar, "N open"): it moves along it, last
            // when it's past them.
            DocumentSet* const target = FindDocumentBarAt(app, context, screenPos);
            if (target)
                context.documentMove = DocumentMove{ document, setPtr, target, InsertionIndex(*target, screenPos.x), screenPos };
            else if (setPtr->onTearOff)
                context.documentMove = DocumentMove{ document, setPtr, nullptr, 0, screenPos };
        };
        // Off the bar: over another one its phantom tab shows where it goes, elsewhere the
        // window a drop would make follows the cursor.
        auto dragVisualizer = [&app, setPtr, &context](int index, int2 cursor)
        {
            if (index < 0 || index >= int(setPtr->documents.size()) || !setPtr->onTearOff)
                return;
            for (const IntRect& bar : context.documentBarRects)
                if (bar.Contains(cursor))
                    return;
            DocumentGhost(app, context, *setPtr->documents[size_t(index)], cursor);
        };
        app.BeginTabBar(tabBarID, &set.active,
                    [setPtr](int from, int to) { MoveDocument(*setPtr, from, to); },
                    [setPtr](int index) {
                        if (index >= 0 && index < int(setPtr->documents.size()))
                            setPtr->documents[size_t(index)]->internal.closeAsked = true;
                    },
                    std::move(onDragOut), std::move(dragVisualizer), styles.documentTabBarStyleRef, {}, &oneRow,
                    TabBarOptions{ .closeLabel = "Close Document", .listHidden = false, .layoutMenu = false,
                                   .dropArea = set.internal.barID });   // the whole bar, its line and "N open" too

        // This bar's tab being dragged: the other bars learn which document it is.
        const ReorderableDragState& drag = app.ReorderDrag();
        if (drag.IsDragging() && drag.groupID == tabBarID)
        {
            // The drag counts the tabs in the bar; the ones left out are skipped.
            int index = -1;
            for (int i = 0, slot = 0; i < int(set.documents.size()); ++i)
            {
                const auto& shown = app.CurrentTabBar().shown;
                if (!shown.empty() && (size_t(i) >= shown.size() || !shown[size_t(i)]))
                    continue;
                if (slot++ == drag.draggedIndex)
                {
                    index = i;
                    break;
                }
            }
            const bool measured = index >= 0 && drag.draggedIndex < int(drag.originalRects.size());
            if (index >= 0)
                context.documentDrag = { set.documents[size_t(index)].get(), &set,
                                   measured ? drag.originalRects[size_t(drag.draggedIndex)].w : 0,
                                   measured ? drag.press.drag.pressScreen.x - drag.originalRects[size_t(drag.draggedIndex)].x : 0 };
        }
        // Another bar's tab over this one: a phantom where it would go, the tabs moving apart.
        int phantomAt = -1;
        if (context.documentDrag.document && context.documentDrag.source != &set && drag.IsPressed() && drag.groupID != tabBarID
            && set.internal.barRect.Contains(drag.cursorScreen))
            phantomAt = InsertionIndex(set, drag.cursorScreen.x);
        // It follows the cursor, held where it was grabbed, over the other tabs, as a tab
        // dragged within its own bar does: offset from where the bar would put it (after the
        // tab before it, else where the tab after it starts).
        auto phantom = [&]
        {
            const ElementRef ref = DocumentTabPreview(app, context, *context.documentDrag.document, app.idManager.AllocateDynamicID("document_phantom"),
                                                      context.documentDrag.tabWidth > 0 ? LayoutOverride::Auto().Width(Pixels{ context.documentDrag.tabWidth })
                                                                                  : LayoutOverride::Auto());
            if (!app.elementStorage.IsValidRef(ref))
                return;
            const auto& rects = set.internal.tabRects;
            const LayoutStyle* barLayout = app.styleManager.GetLayoutStyle(styles.documentTabBarStyleRef.layoutStyleIndex);
            const int32_t gap = barLayout ? int32_t(barLayout->layoutData.flex.gap) : 0;
            int32_t placed = set.internal.barRect.x;
            bool found = false;
            for (int i = std::min(phantomAt, int(rects.size())) - 1; i >= 0 && !found; --i)
                if (rects[size_t(i)].w > 0)
                {
                    placed = rects[size_t(i)].x + rects[size_t(i)].w + gap;
                    found = true;
                }
            for (size_t i = size_t(phantomAt); i < rects.size() && !found; ++i)
                if (rects[i].w > 0)
                {
                    placed = rects[i].x;
                    found = true;
                }
            const int32_t offset = drag.cursorScreen.x - context.documentDrag.grabOffset - placed;
            auto& rect = app.elementStorage.GetElementRectUnsafe(ref);
            const LayoutOverride relative = LayoutOverride{}.Relative(static_cast<int16_t>(offset), 0);
            rect.constraints.x = relative.x;
            rect.constraints.y = relative.y;
            app.windowRegistry.MoveSubtreeToEnd(ref);
        };

        for (size_t i = 0; i < set.documents.size(); ++i)
        {
            if (int(i) == phantomAt)
                phantom();
            Document& document = *set.documents[i];
            const KindStyles kindStyles = StylesOf(app, context, document.kind);
            if (app.BeginTab(document.id, { document.icon, document.name }, kindStyles.tab, kindStyles.name))
            {
                const ElementState state = app.guiStateManager.GetCurrentState(app.CurrentTab().bodyID);
                [[maybe_unused]] const bool inTab = app.idManager.PushParent(document.id);

                // Name + extension: the extension right after the name, muted.
                const ID extensionID = app.idManager.AllocateDynamicID("extension");
                app.RegisterElement(tachyon::Element{
                    .id       = extensionID,
                    .textID   = app.textSystem->RegisterText(extensionID, IconID::Invalid, document.extension, styles.documentExtensionStyleRef, state),
                    .styleRef = styles.documentExtensionStyleRef,
                    .flags    = ElementFlags::NoInput,
                    .state    = state }, LayoutOverride::Auto());
                app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID("gap"), .styleRef = app.theme.emptyHorzStyleRef,
                                                  .flags = ElementFlags::NoInput }, LayoutOverride{}.FlexGrow(1));

                // Its close button on the active or hovered tab, else a dot for unsaved changes.
                // The slot keeps its size, so the tab doesn't change width on hover.
                app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID("mark"), .styleRef = styles.documentMarkStyleRef,
                                                  .state = state }, LayoutOverride::Auto());
                VERIFY(app.elementStorage.BeginChildren());
                const bool showClose = (state & (ElementState::Selected | ElementState::Hover)) != ElementState::None;
                if (showClose)
                {
                    Document* const target = &document;
                    app.Button(app.idManager.AllocateDynamicID("close"), app.theme.tabCloseIcon,
                           [target] { target->internal.closeAsked = true; }, styles.documentCloseStyleRef);
                }
                else if (document.dirty)
                    app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID("dirty"), .styleRef = styles.documentDirtyStyleRef,
                                                      .flags = ElementFlags::NoInput, .state = state }, LayoutOverride::Auto());
                VERIFY(app.elementStorage.EndChildren());

                if (inTab)
                    (void)app.idManager.PopParent();
            }
            app.EndTab();
        }
        if (phantomAt >= int(set.documents.size()))
            phantom();

        // "+" after the last tab; the bar leaves room for it when tabs don't all fit.
        auto& fit = app.guiStateManager.GetElementDataStore().GetOrCreate<TabBarMemory>(tabBarID);
        if (set.onNew)
        {
            const ID newID = app.idManager.AllocateDynamicID("document_new");
            app.Button(newID, app.theme.addIcon, [setPtr] { if (setPtr->onNew) setPtr->onNew(); }, styles.documentNewStyleRef,
                   LayoutOverride{}.NoGrow().NoShrink());
            if (const ElementRef ref = app.elementStorage.FindElementRefByID(newID); ref.IsValid())
                [[maybe_unused]] auto added = app.elementStorage.AddPostLayout(ref, [&app, tabBarID](PostLayoutContext& ctx)
                    { app.guiStateManager.GetElementDataStore().GetOrCreate<TabBarMemory>(tabBarID).trailingWidth = ctx.ElementRect().w; });
        }
        else
            fit.trailingWidth = 0;
        app.EndTabBar();

        // "N open": every document, the hidden ones too; picking one shows it.
        if (!set.documents.empty())
        {
            const ID listID = app.idManager.AllocateDynamicID("document_list");
            // A dropdown also when the bar is in a title bar, not one of its menus.
            if (app.BeginDropdownMenu(listID, std::to_string(set.documents.size()) + " open", styles.documentListStyleRef,
                                  app.theme.menuStyleRef, app.theme.menuItemRowStyleRef, LayoutOverride{}.NoGrow().NoShrink()))
            {
                for (size_t i = 0; i < set.documents.size(); ++i)
                {
                    const Document& document = *set.documents[i];
                    app.MenuItem({ document.icon, document.name + document.extension },
                             [setPtr, index = int(i)] { setPtr->active = index; });
                }
            }
            app.EndMenu();
        }

        VERIFY(app.elementStorage.EndChildren());   // row

        // The line under the bar, in the active document's color: the workspace below is its.
        // In a title bar it goes under the whole bar instead (DocumentLine).
        if (style != styles.titleBarDocumentsStyleRef)
            DocumentLine(app, context, set);
        if (pushed)
            (void)app.idManager.PopParent();
        VERIFY(app.elementStorage.EndChildren());   // bar
    }

    void DocumentLine(GUIApplication& app, Context& context, const DocumentSet& set, LayoutOverride&& constraints)
    {
        const Styles& styles = GetStyles(app, context);
        const Document* const active = set.Active();
        app.RegisterElement(tachyon::Element{ .id = app.idManager.AllocateDynamicID("document_line"),
                                          .styleRef = active ? StylesOf(app, context, active->kind).line : styles.documentLineStyleRef },
                        std::move(constraints));
    }

    void DocumentPanels(GUIApplication& app, Context& context, DocumentSet& set, LayoutOverride&& constraints)
    {
        const Styles& styles = GetStyles(app, context);
        if (Document* const active = set.Active())
        {
            active->layout.newTabMenu = set.newTabMenu;
            BeginDockingContainer(app, context, active->internal.dockID, &active->layout, styles.dockContainerMainStyleRef, std::move(constraints));
            EndDockingContainer(app, context);
        }
    }

    void ApplyDocumentMove(GUIApplication& app, Context& context)
    {
        if (!context.documentMove)
            return;
        const DocumentMove move = *context.documentMove;
        context.documentMove.reset();
        // Both sets were built last frame, so they're still there.
        auto built = [&app, &context](const DocumentSet* set)
            { return std::find(context.documentSetsThisFrame.begin(), context.documentSetsThisFrame.end(), set) != context.documentSetsThisFrame.end(); };
        if (!built(move.source) || (move.target && !built(move.target)) || (!move.target && !move.source->onTearOff))
            return;
        auto& from = move.source->documents;
        const auto it = std::find_if(from.begin(), from.end(), [&](const auto& d) { return d.get() == move.document; });
        if (it == from.end())
            return;   // closed meanwhile
        const int index = int(it - from.begin());
        std::unique_ptr<Document> taken = std::move(*it);
        from.erase(it);
        if (move.source->active > index)
            --move.source->active;
        move.source->active = std::clamp(move.source->active, 0, std::max(0, int(from.size()) - 1));

        if (!move.target)
        {
            move.source->onTearOff(std::move(taken), move.screenPos);
            return;
        }
        auto& to = move.target->documents;
        // Within its own set, the slots after it moved up one when it was taken out.
        const int wanted = move.target == move.source && move.index > index ? move.index - 1 : move.index;
        const int at = std::clamp(wanted, 0, int(to.size()));
        to.insert(to.begin() + at, std::move(taken));
        move.target->active = at;
        if (move.target->internal.hostWindowID != ID::Invalid())
            app.windowManager->BringToFront(move.target->internal.hostWindowID);
    }

    void SyncDocumentRects(GUIApplication& app, Context& context)
    {
        auto rectOf = [&app](ID id)
        {
            const auto* rect = app.elementStorage.GetElementRectPtr(app.elementStorage.FindElementRefByID(id));
            return rect ? rect->rect : IntRect{};
        };
        context.documentBarRects.clear();
        for (DocumentSet* set : context.documentSetsThisFrame)
        {
            set->internal.barRect = rectOf(set->internal.barID);
            set->internal.tabRects.clear();
            for (const auto& document : set->documents)
                set->internal.tabRects.push_back(rectOf(document->id));
            context.documentBarRects.push_back(set->internal.barRect);
        }
    }

    DocumentSet* FindDocumentBarAt(GUIApplication&, Context& context, int2 screenPos)
    {
        for (DocumentSet* set : context.documentSetsThisFrame)
            if (set->internal.barRect.Contains(screenPos))
                return set;
        return nullptr;
    }

    bool ActivateDocumentOf(GUIApplication&, Context& context, const DockingLayout* layout)
    {
        for (DocumentSet* set : context.documentSetsThisFrame)
            for (size_t i = 0; i < set->documents.size(); ++i)
                if (&set->documents[i]->layout == layout)
                {
                    set->active = int(i);
                    return true;
                }
        return false;
    }

}
