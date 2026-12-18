#pragma once

// Views: list views, tree views, grid views, tables and the settings panel. A library of its
// own on gui_controls, in namespace tachyon::views: each control is a free function that takes
// the application and a views::Context, which the app owns.
//
//     views::Context viewsContext;   // a member of the app class
//
//     if (auto table = views::Table(*this, viewsContext, columns, tableState))
//         for (const Asset& asset : assets)
//             if (auto row = views::Row(*this, viewsContext))
//                 views::Cell(*this, viewsContext, asset.name);
//     views::EndGUI(*this, viewsContext);   // last in OnGUI

#include <gui_controls/gui_application.h>
#include <gui_views/gui_table_types.h>
#include <gui_views/gui_tree_grid_types.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace tachyon::views
{
    /// @addtogroup controls
    /// @{

    /// The views' styles, icons and sizes, looked up in the theme after each load.
    struct Styles
    {
        StyleRef tableStyleRef {};   ///< Table: the table
        StyleRef tableFillStyleRef {};
        StyleRef tableHeaderSectionStyleRef {};
        StyleRef tableBodiesRowStyleRef {};   ///< row holding the table's body sections, bounded to the table
        StyleRef tableScrollableBodyStyleRef {};   ///< a scrolling section body
        StyleRef tableFitContentBodyStyleRef {};
        StyleRef tableRowStyleRef {};   ///< row backdrop (odd rows)
        StyleRef tableRowAltStyleRef {};   ///< row backdrop (even rows)
        StyleRef tableRowBarStyleRef {};   ///< accent bar on a selected row's left
        StyleRef listRowStyleRef {};   ///< rounded row without stripes (tree views, TableState::rowStyle)
        StyleRef treeTableCellRowModeStyleRef {};
        StyleRef treeTableArrowGlyphStyleRef {};
        StyleRef treeTableTextEditStyleRef {};
        StyleRef tableHeaderStyleRef {};   ///< a column header
        StyleRef tableHeaderLockedStyleRef {};
        StyleRef tableHeaderEndStyleRef {};   ///< as tableHeaderStyleRef, over cells aligned to the end (numbers)
        StyleRef tableHeaderLockedEndStyleRef {};   ///< as tableHeaderLockedStyleRef, over cells aligned to the end
        StyleRef tableSizerStyleRef {};   ///< a column's resize handle
        StyleRef tableSeparatorStyleRef {};   ///< the divider between table sections
        StyleRef tableCellStyleRef {};   ///< a cell
        StyleRef tableCellNumberStyleRef {};   ///< right-aligned number cell (TableColumn::cellStyle)
        StyleRef tableCellCompactStyleRef {};   ///< tighter-padded cell for dense tables (opt-in via VirtualTable cellStyle)
        StyleRef treeTableCellStyleRef {};
        StyleRef treeTableIndentStyleRef {};
        StyleRef treeTableArrowStyleRef {};
        StyleRef treeTableIconStyleRef {};
        StyleRef treeTableTextStyleRef {};
        StyleRef listViewStyleRef {};   ///< BeginListView's default
        StyleRef listItemStyleRef {};   ///< ListItem's default
        StyleRef listItemRowStyleRef {};   ///< reorderable list item outer container
        StyleRef listItemBodyStyleRef {};   ///< reorderable list item text/icon body
        StyleRef treeViewStyleRef {};   ///< a tree view
        StyleRef gridViewStyleRef {};   ///< BeginGridView's default
        StyleRef gridViewItemStyleRef {};   ///< a grid view cell, by default
        StyleRef gridViewScrollStyleRef {};   ///< virtualized grid scroll viewport (column)
        StyleRef gridViewRowStyleRef {};   ///< one row strip of cells in the virtual grid
        StyleRef gridViewRenameItemStyleRef {};   ///< rename-mode cell: icon above inline editor
        StyleRef gridViewRenameListItemStyleRef {};   ///< rename-mode list row: icon left of editor
        StyleRef gridViewRenameIconStyleRef {};   ///< the icon child of a renaming cell
        StyleRef gridViewRenameEditStyleRef {};   ///< grid-mode inline editor (full cell width)
        StyleRef settingsPageSelectionRef {};   ///< the settings page list (.settings-page-selection)
        StyleRef settingsPageStyleRef {};   ///< settings page body - dock-content layout + left padding off the sizer
        StyleRef settingsSizerStyleRef {};   ///< between the page list and the page: a 1px line, lit while hovered
        IconID sortArrowUpIcon {};   ///< table header: sorted descending
        IconID sortArrowDownIcon {};   ///< table header: sorted ascending
        VisualColorStyleIndex treeGuideLineStyle {};   ///< --tree-guide: tree guide lines (transparent: none)

        /// Table row height in pixels, measured from the font: it must match the rows as
        /// drawn, or the largest scroll keeps changing.
        int32_t tableRowHeight = 0;
        /// @name Tree table metrics
        /// Pixels, from the stylesheet; a theme without one gets the text's line height.
        ///@{
        int32_t treeTableIndent         = 0; ///< per indent level
        int32_t treeTableExpanderWidth  = 0; ///< the expander column (arrow or leaf spacer)
        int32_t treeTableIconSize       = 0; ///< a node's icon
        int32_t treeTableArrowGlyphSize = 0; ///< the expander arrow
        ///@}

        /// Looks them all up in `app`'s theme, after it loads.
        void Load(GUIApplication& app);
    };

    /// In-place rename of a tree / list / grid row (F2, Ctrl+Shift+Click or a slow re-click);
    /// the target row emits a text field instead of its label. One rename at a time.
    struct RenameState
    {
        tachyon::ID      targetID   = tachyon::ID::Invalid();   ///< the row being renamed
        bool         isActive   = false;
        /// Set on the frame the rename starts, when a commit left over from an earlier edit
        /// must not end it; cleared once the field is built.
        bool         firstFrame = false;
        std::string* editBuffer = nullptr;   ///< the caller's buffer the field edits

        /// Starts renaming row `id`: `buffer` is set to `text` and edited in place.
        void Start(tachyon::ID id, std::string* buffer, std::string_view text)
        {
            targetID = id; isActive = true; firstFrame = true;
            editBuffer = buffer; *buffer = text;
        }
        /// Ends the rename without touching the buffer.
        void Cancel()
        {
            targetID = tachyon::ID::Invalid(); isActive = false; firstFrame = false; editBuffer = nullptr;
        }
    };

    /// What the views keep from frame to frame, the app's to own and pass to each of them.
    /// Handlers hold it by reference, so it stays where it is (it can't be copied).
    struct Context
    {
        Context() = default;
        Context(const Context&)            = delete;
        Context& operator=(const Context&) = delete;

        Styles   styles;
        uint32_t stylesGeneration = 0;   ///< the app's StylesGeneration the styles were looked up at
        bool     frameEnded       = false;   ///< EndGUI ran: the next view starts a frame

        RenameState     rename;       ///< the inline rename open, if any
        ColumnDragState columnDrag;   ///< a table column being dragged
        TreeDropState   treeDrop;     ///< where a drag over a tree would drop

        /// The list items by ID, for the handlers that run after the frame is built; filled
        /// by the lists with drag and drop.
        std::unordered_map<ID, int> listItemIndexByID;
        /// The grid items' rename buffers by ID, likewise.
        std::unordered_map<ID, GridItemRenameInfo> gridItemRenameByID;
        DoubleClickTracker gridItemClickTracker;                     ///< internal: BeginGridView's slow second click
        ID                 gridPendingRenameClick = ID::Invalid();   ///< internal: the item it renames on mouse up

        /// Between a Begin and its End only: the list or tree, the grid, the table being built
        /// (and the tables around it, innermost last). Handlers run later, so they hold
        /// pointers and never read these.
        TreeViewState treeState;
        GridViewState gridViewState;
        std::optional<TableEmit> tableEmit;
        std::vector<std::optional<TableEmit>> outerTableEmits;
    };

    /// The views' styles in `app`'s theme, looked up again after each theme load.
    const Styles& GetStyles(GUIApplication& app, Context& context);

    /// After everything the frame builds: reports (and closes) a list, grid or table left
    /// open. Call it last in OnGUI, every frame.
    void EndGUI(GUIApplication& app, Context& context);

    /// @name List and tree views
    ///@{

    // ---- ListView: scrollable list with selectable items ----
    /// Opens a list view of ListItems. selectedIndex (optional) holds the selection, which a
    /// click or Up / Down changes; itemCount bounds the keys. dragDrop (optional) lets items be dragged.
    bool        BeginListView(GUIApplication& app, Context& context, ID id, int* selectedIndex, int itemCount, ItemDragDropConfig* dragDrop, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, without drag and drop.
    inline bool BeginListView(GUIApplication& app, Context& context, ID id, int* selectedIndex, int itemCount, StyleRef style, LayoutOverride&& constraints = {}) { return BeginListView(app, context, id, selectedIndex, itemCount, nullptr, style, std::move(constraints)); }
    /// As above, without drag and drop, in the theme's list style.
    inline bool BeginListView(GUIApplication& app, Context& context, ID id, int* selectedIndex, int itemCount, LayoutOverride&& constraints = {}) { return BeginListView(app, context, id, selectedIndex, itemCount, nullptr, GetStyles(app, context).listViewStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline bool BeginListView(GUIApplication& app, Context& context,        int* selectedIndex, int itemCount, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginListView(app, context, app.idManager.AllocateDynamicID(site), selectedIndex, itemCount, nullptr, GetStyles(app, context).listViewStyleRef, std::move(constraints)); }
    /// As above, with drag and drop, in the theme's list style.
    inline bool BeginListView(GUIApplication& app, Context& context, ID id, int* selectedIndex, int itemCount, ItemDragDropConfig* dragDrop, LayoutOverride&& constraints = {}) { return BeginListView(app, context, id, selectedIndex, itemCount, dragDrop, GetStyles(app, context).listViewStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline bool BeginListView(GUIApplication& app, Context& context,        int* selectedIndex, int itemCount, ItemDragDropConfig* dragDrop, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginListView(app, context, app.idManager.AllocateDynamicID(site), selectedIndex, itemCount, dragDrop, GetStyles(app, context).listViewStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID, in `style`.
    inline bool BeginListView(GUIApplication& app, Context& context,        int* selectedIndex, int itemCount, ItemDragDropConfig* dragDrop, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginListView(app, context, app.idManager.AllocateDynamicID(site), selectedIndex, itemCount, dragDrop, style, std::move(constraints)); }
    /// As above, without drag and drop, with the call site as the ID, in `style`.
    inline bool BeginListView(GUIApplication& app, Context& context,        int* selectedIndex, int itemCount, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginListView(app, context, app.idManager.AllocateDynamicID(site), selectedIndex, itemCount, nullptr, style, std::move(constraints)); }
    /// Closes BeginListView.
    void EndListView(GUIApplication& app, Context& context);

    /// A list item's index by ID, for end-of-frame handlers; -1 if unknown. Filled only for
    /// lists with drag and drop.
    int FindListItemIndex(const Context& context, tachyon::ID id);

    /// One item of a list view, drawn selected when it is the selected index. True when clicked.
    bool        ListItem(GUIApplication& app, Context& context, ID id, const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, in the theme's item style.
    inline bool ListItem(GUIApplication& app, Context& context, ID id, const GUIContent& content, LayoutOverride&& constraints = {}) { return ListItem(app, context, id, content, GetStyles(app, context).listItemStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline bool ListItem(GUIApplication& app, Context& context,        const GUIContent& content, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return ListItem(app, context, app.idManager.AllocateDynamicID(site), content, GetStyles(app, context).listItemStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID, in `style`.
    inline bool ListItem(GUIApplication& app, Context& context,        const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return ListItem(app, context, app.idManager.AllocateDynamicID(site), content, style, std::move(constraints)); }


    /// Recomputes skipCount / ancestorLineMask / isLastSibling from row depths.
    /// Call after any structural change. O(n^2) worst case.
    void RebuildTreeViewIndex(std::vector<TreeViewRow>& rows);

    /// Writes the flat indices of the rows shown to visibleIdx: those under no closed
    /// branch, the open ones being in `openRows` (by TreeViewRowKey).
    void WalkTreeViewVisibility(const std::vector<TreeViewRow>& rows,
                                const std::unordered_set<ID>& openRows,
                                std::vector<int>& visibleIdx);
    /// As above, for a tree drawn by a table with `state`, open as its openRows says: when
    /// rows were opened or closed, its selection stays on the same rows (row IDs are
    /// visible positions). For a tree built on VirtualTable directly; VirtualTreeView does
    /// this itself.
    void WalkTreeViewVisibility(const std::vector<TreeViewRow>& rows,
                                std::vector<int>& visibleIdx, TableState& state);
    /// The TreeCell open state of flat row `flat` in the view with `state`: its key in
    /// state.openRows, or nothing for a row without children.
    inline TreeOpenRef TreeViewOpenRef(const std::vector<TreeViewRow>& rows, size_t flat, TableState& state)
    {
        const TreeViewRow& row = rows[flat];
        return row.HasChildren() ? TreeOpenRef{ .set = &state.openRows, .key = TreeViewRowKey(row, flat) } : TreeOpenRef{};
    }

    /// Single-column virtualized tree view (a VirtualTable with one TreeCell column).
    /// A non-empty header shows the header row.
    void VirtualTreeView(GUIApplication& app, Context& context, ID id,
                         std::vector<TreeViewRow>& rows,
                         std::vector<int>& visibleIdx,
                         TableState& state,
                         StyleRef style = {},
                         LayoutOverride&& constraints = {},
                         std::string_view header = {});
    /// As above, with the call site as the ID.
    inline void VirtualTreeView(GUIApplication& app, Context& context, std::vector<TreeViewRow>& rows, std::vector<int>& visibleIdx, TableState& state,
                                StyleRef style = {}, LayoutOverride&& constraints = {}, std::string_view header = {},
                                std::source_location site = std::source_location::current())
        { VirtualTreeView(app, context, app.idManager.AllocateDynamicID(site), rows, visibleIdx, state, style, std::move(constraints), header); }

    /// The tree row a drag is over (drives the drop indicator), or Invalid.
    inline ID TreeDropTargetRow(const Context& context) { return context.treeDrop.targetRowID; }

    ///@}

    /// @name Grid views
    ///@{

    // ---- GridView: 2D icon grid (like file explorer) ----
    /// Opens a grid view of GridViewItems. selectedIndex (optional) holds a single selection,
    /// multiSelect (optional) a multi-selection; dragDrop (optional) lets items be dragged.
    /// Arrow keys move the selection.
    bool        BeginGridView(GUIApplication& app, Context& context, ID id, int* selectedIndex, StyleRef style, MultiSelectState* multiSelect = nullptr, ItemDragDropConfig* dragDrop = nullptr, LayoutOverride&& constraints = {});
    /// As above, in the theme's grid style.
    inline bool BeginGridView(GUIApplication& app, Context& context, ID id, int* selectedIndex = nullptr, MultiSelectState* multiSelect = nullptr, ItemDragDropConfig* dragDrop = nullptr, LayoutOverride&& constraints = {}) { return BeginGridView(app, context, id, selectedIndex, GetStyles(app, context).gridViewStyleRef, multiSelect, dragDrop, std::move(constraints)); }
    /// As above, with the call site as the ID, in `style`.
    inline bool BeginGridView(GUIApplication& app, Context& context, int* selectedIndex, StyleRef style, MultiSelectState* multiSelect = nullptr, ItemDragDropConfig* dragDrop = nullptr, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginGridView(app, context, app.idManager.AllocateDynamicID(site), selectedIndex, style, multiSelect, dragDrop, std::move(constraints)); }
    /// As above, with the call site as the ID, in the theme's grid style.
    inline bool BeginGridView(GUIApplication& app, Context& context, int* selectedIndex, MultiSelectState* multiSelect = nullptr, ItemDragDropConfig* dragDrop = nullptr, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginGridView(app, context, app.idManager.AllocateDynamicID(site), selectedIndex, GetStyles(app, context).gridViewStyleRef, multiSelect, dragDrop, std::move(constraints)); }
    /// Closes BeginGridView.
    void EndGridView(GUIApplication& app, Context& context);

    /// renameBuffer (optional) enables in-place rename: F2, Ctrl+Shift+Click or a slow
    /// re-click opens an editor. Enter commits; Escape or focus loss cancels.
    bool        GridViewItem(GUIApplication& app, Context& context, ID id, const GUIContent& content,
                             tachyon::ElementState extraState = tachyon::ElementState::None,
                             std::string* renameBuffer = nullptr,
                             StyleRef itemStyle = {},
                             LayoutOverride&& constraints = {});
    /// As above, without rename.
    inline bool GridViewItem(GUIApplication& app, Context& context, ID id, const GUIContent& content, LayoutOverride&& constraints)
        { return GridViewItem(app, context, id, content, tachyon::ElementState::None, nullptr, {}, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline bool GridViewItem(GUIApplication& app, Context& context, const GUIContent& content, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return GridViewItem(app, context, app.idManager.AllocateDynamicID(site), content, tachyon::ElementState::None, nullptr, {}, std::move(constraints)); }
    /// Without rename, in `style`.
    inline bool GridViewItem(GUIApplication& app, Context& context, ID id, const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {})
        { return GridViewItem(app, context, id, content, tachyon::ElementState::None, nullptr, style, std::move(constraints)); }
    /// Without rename, with the call site as the ID, in `style`.
    inline bool GridViewItem(GUIApplication& app, Context& context, const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return GridViewItem(app, context, app.idManager.AllocateDynamicID(site), content, tachyon::ElementState::None, nullptr, style, std::move(constraints)); }

    /// Whether an inline rename editor (a grid item's, a tree row's) is open; an app that
    /// sorts by name re-sorts once it closes.
    inline bool IsRenaming(const Context& context) { return context.rename.isActive; }

    /// Starts renaming grid item `itemID`, as F2 does: for a "Rename" menu item. False when it
    /// can't be renamed: it has no renameBuffer, or wasn't shown last frame.
    inline bool StartRename(Context& context, ID itemID)
    {
        const auto it = context.gridItemRenameByID.find(itemID);
        if (it == context.gridItemRenameByID.end() || it->second.renameBuf == nullptr)
            return false;
        context.rename.Start(itemID, it->second.renameBuf, it->second.renameSeed);
        return true;
    }
    /// As above, for row `rowID` of the table or tree view `state` belongs to (a TreeCell's).
    inline bool StartRename(Context& context, const TableState& state, ID rowID)
    {
        const TableState::TreeRowInfo* row = state.FindTreeRow(rowID);
        if (row == nullptr || row->renameBuf == nullptr)
            return false;
        context.rename.Start(rowID, row->renameBuf, row->renameSeed);
        return true;
    }

    /// generateItem(index, itemID) must emit exactly one cell, typically GridViewItem(app, context, itemID, ...).
    /// itemID is a stable ranged sub-ID (index = id.value.subRangeParts.index), used for
    /// selection and drag payloads. Cells are cellSize, with a 4px gap between columns.
    void VirtualGridView(GUIApplication& app, Context& context, ID id, GridViewVirtualState& vstate,
                         int itemCount, int2 cellSize,
                         const std::function<void(int index, ID itemID)>& generateItem,
                         int* selectedIndex = nullptr,
                         MultiSelectState* multiSelect = nullptr,
                         ItemDragDropConfig* dragDrop = nullptr,
                         StyleRef scrollStyle = {},
                         StyleRef rowStyle = {},
                         LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline void VirtualGridView(GUIApplication& app, Context& context, GridViewVirtualState& vstate, int itemCount, int2 cellSize,
                                const std::function<void(int index, ID itemID)>& generateItem,
                                int* selectedIndex = nullptr, MultiSelectState* multiSelect = nullptr,
                                ItemDragDropConfig* dragDrop = nullptr, StyleRef scrollStyle = {}, StyleRef rowStyle = {},
                                LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { VirtualGridView(app, context, app.idManager.AllocateDynamicID(site), vstate, itemCount, cellSize, generateItem, selectedIndex, multiSelect, dragDrop, scrollStyle, rowStyle, std::move(constraints)); }

    ///@}

    /// @name Tables
    ///@{

    // ---- Table: row x column data grid ----
    /// Opens a table. Columns are described each frame; widths, selection and sort state
    /// live in the caller's TableState. Rows are BeginRow / EndRow with Cell(text) or
    /// Cell(emit); EndTable builds them as a VirtualTable. `columns` must stay valid until
    /// EndTable.
    bool  BeginTable(GUIApplication& app, Context& context, ID id, VirtualTableColumn* columns, size_t columnCount,
                     TableState& state, StyleRef style,
                     LayoutOverride&& constraints = {});
    /// As above, in the theme's table style.
    inline bool BeginTable(GUIApplication& app, Context& context, ID id, VirtualTableColumn* columns, size_t columnCount,
                           TableState& state, LayoutOverride&& constraints = {})
        { return BeginTable(app, context, id, columns, columnCount, state, GetStyles(app, context).tableStyleRef, std::move(constraints)); }
    /// As above, for a C array of columns.
    template <size_t N>
    inline bool BeginTable(GUIApplication& app, Context& context, ID id, VirtualTableColumn (&columns)[N], TableState& state,
                           StyleRef style, LayoutOverride&& constraints = {})
        { return BeginTable(app, context, id, columns, N, state, style, std::move(constraints)); }
    /// As above, for a C array of columns, in the theme's table style.
    template <size_t N>
    inline bool BeginTable(GUIApplication& app, Context& context, ID id, VirtualTableColumn (&columns)[N], TableState& state,
                           LayoutOverride&& constraints = {})
        { return BeginTable(app, context, id, columns, N, state, GetStyles(app, context).tableStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline bool BeginTable(GUIApplication& app, Context& context, VirtualTableColumn* columns, size_t columnCount, TableState& state, StyleRef style,
                           LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return BeginTable(app, context, app.idManager.AllocateDynamicID(site), columns, columnCount, state, style, std::move(constraints)); }
    /// As above, with the call site as the ID, in the theme's table style.
    inline bool BeginTable(GUIApplication& app, Context& context, VirtualTableColumn* columns, size_t columnCount, TableState& state,
                           LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return BeginTable(app, context, app.idManager.AllocateDynamicID(site), columns, columnCount, state, GetStyles(app, context).tableStyleRef, std::move(constraints)); }
    /// As above, for a C array of columns, with the call site as the ID.
    template <size_t N>
    inline bool BeginTable(GUIApplication& app, Context& context, VirtualTableColumn (&columns)[N], TableState& state, StyleRef style,
                           LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return BeginTable(app, context, app.idManager.AllocateDynamicID(site), columns, N, state, style, std::move(constraints)); }
    /// As above, for a C array of columns, with the call site as the ID, in the theme's table style.
    template <size_t N>
    inline bool BeginTable(GUIApplication& app, Context& context, VirtualTableColumn (&columns)[N], TableState& state,
                           LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return BeginTable(app, context, app.idManager.AllocateDynamicID(site), columns, N, state, GetStyles(app, context).tableStyleRef, std::move(constraints)); }
    /// Builds the recorded rows as a VirtualTable.
    void EndTable(GUIApplication& app, Context& context);

    /// Starts a row; its Cells fill the columns in order.
    bool BeginRow(GUIApplication& app, Context& context);
    /// Ends the row.
    void EndRow(GUIApplication& app, Context& context);

    /// Cells auto-advance to the next column.
    void Cell(GUIApplication& app, Context& context, std::string_view text);

    /// Custom-content cell: `emit` runs inside the cell during EndTable, so its
    /// captures must live until then.
    void Cell(GUIApplication& app, Context& context, std::function<void()> emit);

    /// Tree-style first column: [indent][arrow or spacer][optional icon][text].
    ///
    ///   depth              horizontal indent (pixels = depth * Styles::treeTableIndent).
    ///   isOpen             where the row's open state lives: empty for leaves (no
    ///                      arrow), else a bool of yours or a view's open rows (see
    ///                      TreeViewOpenRef). Clicks toggle it.
    ///   icon               optional leading icon rendered between arrow and text.
    ///   ancestorLineMask   bit d set iff the ancestor at depth d+1 has a next sibling
    ///                      (its guide line passes through this row at column d).
    ///   isLastSibling      true -> own-depth L-tick stops at row center.
    ///   renameBuffer       optional; enables in-place rename (F2 / Ctrl+Shift+Click / slow re-click).
    ///   reserveExpander    false drops the arrow slot for leaves (for flat trees).
    ///
    /// Arrow clicks toggle without selecting; other clicks select the row.
    void TreeCell(GUIApplication& app, Context& context, std::string_view text, int depth, TreeOpenRef isOpen,
                  IconID icon = IconID::Invalid,
                  uint32_t ancestorLineMask = 0,
                  bool isLastSibling = true,
                  std::string* renameBuffer = nullptr,
                  bool reserveExpander = true);
    /// As above, the open state a bool of yours; null for leaves.
    inline void TreeCell(GUIApplication& app, Context& context, std::string_view text, int depth, bool* isOpen,
                         IconID icon = IconID::Invalid,
                         uint32_t ancestorLineMask = 0,
                         bool isLastSibling = true,
                         std::string* renameBuffer = nullptr,
                         bool reserveExpander = true)
        { TreeCell(app, context, text, depth, TreeOpenRef{ .flag = isOpen }, icon, ancestorLineMask, isLastSibling, renameBuffer, reserveExpander); }

    /// Virtual-scrolled table: emits only the visible rows, under one ranged ID.
    /// Frozen columns get their own body section (left / mid / right), scroll-synced.
    ///
    ///   columns       : each carries its own generateCell(rowIndex), so reordering
    ///                   the array reorders headers and cells together. A C array
    ///                   converts to the span.
    ///   rowHeight     : row-height floor; 0 uses the style's natural row height.
    /// Headers, cell style and separators are TableState options.
    void VirtualTable(GUIApplication& app, Context& context, ID id, TableState& state,
                      std::span<VirtualTableColumn> columns,
                      int totalRowCount,
                      CssPx rowHeight = 0,
                      StyleRef style = {},
                      LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline void VirtualTable(GUIApplication& app, Context& context, TableState& state, std::span<VirtualTableColumn> columns, int totalRowCount,
                             CssPx rowHeight = 0, StyleRef style = {}, LayoutOverride&& constraints = {},
                             std::source_location site = std::source_location::current())
        { VirtualTable(app, context, app.idManager.AllocateDynamicID(site), state, columns, totalRowCount, rowHeight, style, std::move(constraints)); }

    ///@}

    /// @name Settings panel
    ///@{

    // ------------------------------------------------------------------
    // Settings panel
    // ------------------------------------------------------------------
    // Two-pane settings panel: a page tree, a sizer, and the selected page's content.
    // Owns only selection and tree width; page state belongs to the application.
    /// What RenderSettingsPanel shows: its pages, the selected one and the tree width.
    struct SettingsPanelState
    {
        /// A page: a stable ID, its name in the tree, and render, which builds its content.
        struct Page
        {
            /// Stable across frames.
            tachyon::ID               id;
            /// Shown in the page tree.
            std::string           name;
            /// Builds the page's content while it is selected.
            std::function<void()> render;
            /// Before its name in the page list; optional.
            IconID                icon = IconID::Invalid;
        };

        /// Added with AddPage.
        std::vector<Page> pages;
        /// Above the page list, as a small caption ("Preferences"); none when empty.
        std::string       header;
        /// The page shown; a click in the tree changes it.
        tachyon::ID           selectedID = tachyon::ID::Invalid();
        /// The page tree's width; its sizer changes it.
        CssPx             treeWidth  = 200;

        /// Tree-view backing state, rebuilt per frame; not part of the API.
        struct Internal
        {
            std::vector<TreeViewRow> rows;
            std::vector<int>         visibleIdx;
            TableState               tableState;
        } internal;

        /// `id` must be stable. The first page added is selected initially.
        tachyon::ID AddPage(tachyon::ID id, std::string_view name,
                        std::function<void()> render)
        {
            return AddPage(id, name, IconID::Invalid, std::move(render));
        }
        /// As above, with an icon before its name in the page list.
        tachyon::ID AddPage(tachyon::ID id, std::string_view name, IconID icon,
                        std::function<void()> render)
        {
            pages.push_back({ id, std::string(name), std::move(render), icon });
            if (selectedID == tachyon::ID::Invalid()) selectedID = id;
            return id;
        }
    };

    /// Renders into the current container; the caller provides the outer panel.
    void RenderSettingsPanel(GUIApplication& app, Context& context, SettingsPanelState& state);

    ///@}

    /// Keeps the table's column widths and order in the app's saved UI state, matching columns
    /// by header (GUIApplication::PersistJson, in its "tables" section).
    void PersistTable(GUIApplication& app, std::string key, TableState& state, std::span<VirtualTableColumn> columns);

    /// The settings page open, by its name, as text for a panel to keep with its layout
    /// (Panel::saveState and Panel::restoreState), and back. False when no page has that name: the one open
    /// stays.
    std::string SaveViewState(const SettingsPanelState& settings);
    bool        RestoreViewState(SettingsPanelState& settings, std::string_view state);

    /// A container's scope: its End runs when the scope leaves (or at End()). True when the
    /// container's content is to be built, as its Begin returned.
    ///
    ///     if (auto list = views::ListView(*this, viewsContext, &selected, count)) { ...items... }
    template<void (*EndFn)(GUIApplication&, Context&)>
    class [[nodiscard]] Scope
    {
    public:
        /// Made by the scope functions below.
        Scope(GUIApplication& app, Context& context, bool open) : m_app(&app), m_context(&context), m_open(open) {}
        Scope(Scope&& other) noexcept : m_app(std::exchange(other.m_app, nullptr)), m_context(other.m_context), m_open(other.m_open) {}
        Scope(const Scope&)            = delete;
        Scope& operator=(const Scope&) = delete;
        Scope& operator=(Scope&&)      = delete;
        ~Scope() { End(); }

        /// Ends the container now instead of when the scope leaves.
        void End()
        {
            if (GUIApplication* app = std::exchange(m_app, nullptr))
                EndFn(*app, *m_context);
        }
        explicit operator bool() const { return m_open; }

    private:
        GUIApplication* m_app;
        Context*        m_context;
        bool            m_open;
    };

    /// @name Container scopes
    /// Scopes for the Begin / End pairs, taking the Begin's arguments.
    ///@{
    template<class... A> auto Table(GUIApplication& app, Context& context, A&&... a)    { return Scope<&EndTable>(app, context, BeginTable(app, context, std::forward<A>(a)...)); }
    template<class... A> auto Row(GUIApplication& app, Context& context, A&&... a)      { return Scope<&EndRow>(app, context, BeginRow(app, context, std::forward<A>(a)...)); }
    template<class... A> auto ListView(GUIApplication& app, Context& context, A&&... a) { return Scope<&EndListView>(app, context, BeginListView(app, context, std::forward<A>(a)...)); }
    template<class... A> auto GridView(GUIApplication& app, Context& context, A&&... a) { return Scope<&EndGridView>(app, context, BeginGridView(app, context, std::forward<A>(a)...)); }
    ///@}

    /// @}
}
