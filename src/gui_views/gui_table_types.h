#pragma once

#include <gui_core/gui_id.h>
#include <gui_core/input/gui_gesture.h>
#include <gui_core/input/gui_command_manager.h>          // CommandMode
#include <gui_core/gui_units.h>
#include <gui_core/gui_base_types.h>
#include <gui_core/style/gui_style.h>
#include <gui_core/layout/gui_layout_grid.h>
#include <gui_core/layout/gui_constraints.h>
#include <gui_core/elements/gui_element.h>
#include <gui_core/input/gui_input_handler_func.h>
#include <gui_core/input/gui_input_enums.h>

#include <gui_controls/gui_widget_state_types.h>   // MultiSelectState, ItemDragDropConfig, DoubleClickTracker, TreeDropPosition

#include <array>
#include <cassert>
#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Table widget data model: column descriptors, the user-owned persistent
// TableState, drag/drop state and the per-emit TableEmit.

namespace tachyon::views
{
    /// @addtogroup controls_data
    /// @{

    // ---- Table widget: row x column data grid ----
    //
    // TableColumn describes a column; callers pass an array each frame.
    // TableState is user-owned and persists widths and selection/sort state;
    // its `internal` member is not part of the API.
    //
    /// How a column's track is sized and whether it has a sizer at its right edge.
    enum class ColumnSizing : uint8_t {
        /// Fixed track at columnWidths[c], resizable via its sizer.
        Resizable,
        /// Fixed track at initialWidth; a 1px separator instead of a sizer.
        Fixed,
        /// 1fr track with initialWidth as the floor; a 1px separator. The last
        /// column is always Stretch.
        Stretch,
    };

    /// How a section sizes itself in the bodies row; read from the section's first column.
    enum class SectionSizing : uint8_t {
        /// Shares leftover width with its siblings and scrolls horizontally on overflow.
        /// Its last column is implicitly Stretch.
        Scrollable,
        /// Exactly the sum of its column widths (Stretch acts as Fixed); no H-scrollbar.
        FitContent,
    };

    /// A table column; callers pass an array of them each frame.
    struct TableColumn {
        std::string_view header;                 ///< header text
        CssPx   initialWidth = 120;              ///< starting width
        CssPx   minWidth     = 40;               ///< resize lower limit
        CssPx   maxWidth     = 2000;             ///< resize upper limit
        bool    sortable     = false;            ///< clicking the header sorts by this column
        /// Can't be dragged, and other columns can't be dragged past it.
        bool    locked       = false;
        ColumnSizing sizing  = ColumnSizing::Resizable;
        /// Keeps cells hittable in row mode (where cells are NoInput so a click selects
        /// the row), for columns with their own widgets such as a visibility toggle.
        bool    interactiveContent = false;
        /// Optional background strip spanning the whole body height, behind the cells and
        /// above the row backdrops. Fixed-width columns only.
        StyleRef columnBackground = StyleRef::Invalid();
        /// Optional style for this column's Cell(text) cells in place of the table's, for
        /// example right-aligned numbers. Keep its height equal to the table's cell style.
        StyleRef cellStyle = StyleRef::Invalid();
    };

    /// A VirtualTable column: the TableColumn plus cell generator, sort order and section.
    /// Reorder columns by reordering the array.
    ///
    ///     std::vector<VirtualTableColumn> columns = {
    ///         { .column = { .header = "Name", .initialWidth = 160 },
    ///           .generateCell  = [this](int row) { views::Cell(*this, viewsContext, rows[row].name); },
    ///           .sortAscending = [this](int a, int b) { return rows[a].name < rows[b].name; } },
    ///     };
    ///     views::VirtualTable(*this, viewsContext, tableID, tableState, columns, int(rows.size()), 0,
    ///                         views::GetStyles(*this, viewsContext).tableFillStyleRef,
    ///                         LayoutOverride::Auto().FlexGrow(1).MinHeight(0));
    struct VirtualTableColumn {
        TableColumn                       column;
        /// Emits the cell of dataset row `rowIndex`; null in the BeginTable/Cell flow.
        std::function<void(int rowIndex)> generateCell;

        /// Ascending strict-weak ordering on dataset row indices; VirtualTable sorts with it.
        /// Providing it makes the column sortable.
        std::function<bool(int rowA, int rowB)> sortAscending;

        /// Consecutive columns with the same sectionId form a section, side by side and
        /// scrolling independently. Reorder and implicit stretch stay within a section.
        int              sectionId        = 0;
        /// Read from the section's first column only.
        SectionSizing    sectionSizing    = SectionSizing::Scrollable;

        /// Written by the table each frame (end-of-frame handlers read it); not part of the API.
        struct Internal
        {
            /// Widest cell content seen (text + tree prefix), for double-click-to-fit.
            int32_t                maxContentWidth = 0;
            tachyon::ID         bodyID          = tachyon::ID::Invalid();
            /// Shared by the header and body copies of the boundary after this column, so their
            /// hover state syncs. Unused for the last column.
            tachyon::ID         sizerID         = tachyon::ID::Invalid();
            /// Ranged, so it doesn't change when the dragged column is emitted last.
            tachyon::ID         headerCellID    = tachyon::ID::Invalid();
            tachyon::ElementRef headerRef       = tachyon::ElementRef::Invalid();
            /// Applied to every element of this column during a reorder drag.
            int16_t                dragOffsetX     = 0;
            /// Resolved once per frame.
            GridTrack              columnTrack{};
        } internal;  ///< Written by the table; not part of the API.
    };

    /// Whether clicks, hover and keyboard navigation work on rows or on cells.
    enum class TableSelectionMode : uint8_t
    {
        /// A click selects the row; Up/Down/Home/End move by row; hover highlights the whole row.
        Row,
        /// A click selects one cell; arrows/Home/End move by cell; hover highlights the cell.
        Cell,
    };

    /// Deferred row click for the drag-drop path: MouseDown presses it on the row (keeping the
    /// modifiers held then), it becomes a drag once the row's drag starts, and MouseUp applies
    /// the selection only when it ends as a click. Internal.
    using PendingRowClick = Gesture<tachyon::KeyModifier>;

    /// Where a tree row's open state lives: a bool of the caller's (`flag`), or the rows a view
    /// has open (`set`, the row's `key` in it, as TableState::openRows keeps them). Neither:
    /// a leaf, which can't open. Event handlers keep it, so both must outlive the frame.
    struct TreeOpenRef
    {
        bool*                            flag = nullptr;
        std::unordered_set<tachyon::ID>* set  = nullptr;
        tachyon::ID                      key  = tachyon::ID::Invalid();

        explicit operator bool() const { return flag != nullptr || set != nullptr; }
        bool IsOpen() const { return flag ? *flag : set != nullptr && set->contains(key); }
        void SetOpen(bool open) const
        {
            if (flag)      *flag = open;
            else if (!set) return;
            else if (open) set->insert(key);
            else           set->erase(key);
        }
        void Toggle() const { SetOpen(!IsOpen()); }
    };

    /// User-owned, persistent state of one table: column widths, selection, sort, options.
    /// Keep it alive across frames; its `internal` member is not part of the API.
    struct TableState
    {
        /// Per-row metadata from TreeCell().
        struct TreeRowInfo
        {
            TreeOpenRef  isOpen;                         ///< empty for leaves
            int          depth       = 0;                ///< nesting level, 0 = root
            std::string* renameBuf   = nullptr;          ///< null when not renameable
            std::string  renameSeed;                     ///< original label, seeds rename Start()
            bool         hasChildren = false;            ///< drives drag-drop zone shape (thirds vs halves)
            tachyon::ElementRef cellRef{};               ///< this frame's tree cell: the drop line starts at its items
            tachyon::ID         cellID = tachyon::ID::Invalid();   ///< cellRef's element ID, to tell a stale ref
            bool                expanderColumn = false;  ///< the cell reserves the arrow column before the icon
        };
        using TreeRowMap = std::unordered_map<tachyon::ID, TreeRowInfo>;  ///< row ID -> tree info

        /// Cell-mode click dispatch: cell-element ID -> (rowID, columnIdx).
        /// Populated only when selectionMode == Cell.
        struct CellLookupEntry { tachyon::ID rowID; int columnIdx; };
        using CellLookupMap = std::unordered_map<tachyon::ID, CellLookupEntry>;

        /// Moves column `fromCol` to `toCol` in the caller's column array.
        using ReorderColumnsFn = std::function<void(int fromCol, int toCol)>;

        /// A ReorderColumnsFn that costs one pointer when unset; assign it like a std::function:
        /// `state.onReorderColumns = [&](int from, int to) { ... };`
        class LazyReorderFn
        {
        public:
            LazyReorderFn() = default;
            LazyReorderFn(std::nullptr_t) noexcept {}

            template <typename F,
                      typename = std::enable_if_t<!std::is_same_v<std::decay_t<F>, LazyReorderFn>>>
            LazyReorderFn& operator=(F&& f)
            {
                if (!_fn) _fn = std::make_unique<ReorderColumnsFn>();
                *_fn = std::forward<F>(f);
                return *this;
            }
            LazyReorderFn& operator=(std::nullptr_t) noexcept { _fn.reset(); return *this; }

            explicit operator bool() const noexcept { return _fn && static_cast<bool>(*_fn); }
            void operator()(int from, int to) const { (*_fn)(from, to); }
            ReorderColumnsFn*       get()       noexcept { return _fn.get(); }
            const ReorderColumnsFn* get() const noexcept { return _fn.get(); }
            void reset() noexcept { _fn.reset(); }

        private:
            std::unique_ptr<ReorderColumnsFn> _fn;
        };

        static constexpr int kMaxTableSections = 8;  ///< max sections (see VirtualTableColumn::sectionId)

        // ---- HOT: read every frame ----------------------------------
        /// Per-column widths in CSS px, persisted; they follow column reorders.
        std::vector<int32_t>  columnWidths;
        /// When set, Ctrl/Shift-click selects multiple rows into it.
        MultiSelectState*     multiSelect      = nullptr;
        /// When set with a non-zero payloadType, rows become drag sources and drop targets.
        ItemDragDropConfig*   rowDragDrop      = nullptr;
        /// The selected (cursor) row; keyboard navigation moves it.
        tachyon::ID               selectedRowID    = tachyon::ID::Invalid();
        /// Stick to the bottom: start at (and select) the last row, and follow new rows while
        /// at the bottom. Scrolling up detaches; scrolling back down re-attaches.
        bool                  followTail       = false;
        int                   selectedColumn   = 0;               ///< cell-mode only, ignored in row mode
        /// -1 = unset; VirtualTable snaps an unset or unsortable value to the first sortable column.
        int                   sortColumn       = -1;
        TableSelectionMode    selectionMode    = TableSelectionMode::Row;
        bool                  sortDescending   = false;           ///< sort direction of sortColumn
        /// Row mode: an accent bar on a selected row's left.
        bool                  selectionBar     = false;
        /// Every row's backdrop, in place of the striped .table-row pair.
        StyleRef              rowStyle         = StyleRef::Invalid();
        /// Every body cell, in place of .table-cell; the row height follows it.
        StyleRef              cellStyle        = StyleRef::Invalid();
        /// False omits the header row (and with it reorder, resize and sort).
        bool                  showHeaders      = true;
        /// 1px lines between the columns: all of them in a headerless table; with headers,
        /// the ones after columns that can't be resized (a resizable column keeps its sizer).
        bool                  columnSeparators = true;

        LazyReorderFn                  onReorderColumns;           ///< headers become drag-to-reorder when set
        /// Replaces the default double-click branch toggle (the chevron still toggles).
        std::function<void(tachyon::ID rowID)> onRowDoubleClick;
        /// Builds the items of the table's context menu, opened by a right-click (or the Menu
        /// key) on a row, `row` its dataset index, or on the space below the rows, `row` -1.
        /// No menu when unset.
        std::function<void(int row)> contextMenu;
        /// The command manager's mode while the focus is in the table, for its own shortcuts
        /// (Delete for the selected rows, say); Default: none of its own.
        CommandMode                  commandMode = CommandMode::Default;
        /// VirtualTreeView and WalkTreeViewVisibility: the rows open in this view, by
        /// TreeViewRowKey. Each view of the same rows opens and closes them on its own.
        std::unordered_set<tachyon::ID> openRows;

        /// Written by the table each frame; not part of the API.
        struct Internal
        {
            tachyon::ID bodyID          = tachyon::ID::Invalid();   ///< canonical scroll-Y
            tachyon::ID horzScrollbarID = tachyon::ID::Invalid();
            tachyon::ID vertScrollbarID = tachyon::ID::Invalid();
            int32_t        lastViewportH   = 0;               ///< sampled by render-time draw
            int32_t        lastViewportW   = 0;
            /// Written by VirtualTable each frame, so keyboard navigation can address and
            /// scroll to rows outside the virtualized window.
            tachyon::ID rowsRangeID     = tachyon::ID::Invalid();
            int            totalRowCount   = 0;
            int32_t        actualRowHeight = 0;
            /// Set at render time when any section overflows; next frame emits a scrollbar only
            /// for an overflowing axis (a hidden bar would still eat clicks). anyHorzOverflow
            /// also adds a bottom pad so the H bar doesn't cover the last row.
            bool           anyHorzOverflow = false;
            bool           anyVertOverflow = false;
            /// VirtualTable's showHeaders, for keyboard scroll-into-view.
            bool           hasHeaders      = true;
            // followTail bookkeeping
            bool           followInit         = false;
            bool           followPinned       = true;
            int            prevFollowRowCount = 0;

            // Mode-specific, allocated on first use
            std::unique_ptr<TreeRowMap>    treeRowInfo;               ///< populated by TreeCell()
            /// VirtualTreeView: last frame's visible -> flat rows.
            std::vector<int>               treeVisibleIdx;
            /// VirtualTreeView: last frame's visible rows' own IDs (TreeViewRow::id), which the
            /// selection follows when rows are inserted, removed or moved.
            std::vector<tachyon::ID>       treeVisibleRowIDs;
            std::unique_ptr<CellLookupMap> cellLookup;                ///< populated in cell mode

            // Per-table gesture state, so tables don't share click detection
            DoubleClickTracker rowClickTracker;
            DoubleClickTracker treeCellClickTracker;
            PendingRowClick    pendingRowClick;

            /// Visual -> dataset row permutation while sorted, else null. Rebuilt only when the
            /// sort state or row count changes (or rowOrderDirty).
            std::unique_ptr<std::vector<int>> rowOrder;
            int                               sortedColumn     = -2;     ///< -2 = unbuilt; -1 = built-as-identity
            bool                              sortedDescending = false;
            int                               sortedRowCount   = -1;
            /// Set via InvalidateRowOrder().
            bool                              rowOrderDirty    = false;

            /// Section 0's body ID; sections 1 and up live in extraSectionBodyIDs.
            tachyon::ID                                                     firstSectionBodyID = tachyon::ID::Invalid();
            std::unique_ptr<std::array<tachyon::ID, kMaxTableSections - 1>> extraSectionBodyIDs;
            int8_t                                                             sectionCount = 0;
            /// Header cell refs of the current frame, by column. Column-reorder handlers read these
            /// when they run, after the caller's column array may be gone.
            std::vector<tachyon::ElementRef>                                headerRefs;
            /// Each column's widest content of the current frame, for the sizers' double-click
            /// fit, which also runs after the caller's column array may be gone.
            std::vector<int32_t>                                            maxContentWidths;
        } internal;

        // ---- Accessors ----------------------------------------------
        /// Body element ID of section `i` (its scroll container); Invalid when out of range.
        tachyon::ID SectionBodyID(int i) const noexcept
        {
            if (i == 0) return internal.firstSectionBodyID;
            if (i < 1 || i >= kMaxTableSections || !internal.extraSectionBodyIDs) return tachyon::ID::Invalid();
            return (*internal.extraSectionBodyIDs)[size_t(i - 1)];
        }
        /// Used by the table.
        void SetSectionBodyID(int i, tachyon::ID id)
        {
            assert(i >= 0 && i < kMaxTableSections);
            if (i == 0) { internal.firstSectionBodyID = id; return; }
            if (!internal.extraSectionBodyIDs)
                internal.extraSectionBodyIDs = std::make_unique<std::array<tachyon::ID, kMaxTableSections - 1>>();
            (*internal.extraSectionBodyIDs)[size_t(i - 1)] = id;
        }

        /// The tree-row map, allocated on first use; read it with FindTreeRow().
        TreeRowMap&    EnsureTreeRowInfo()
        {
            if (!internal.treeRowInfo) internal.treeRowInfo = std::make_unique<TreeRowMap>();
            return *internal.treeRowInfo;
        }
        /// The cell lookup map, allocated on first use; read it with FindCell().
        CellLookupMap& EnsureCellLookup()
        {
            if (!internal.cellLookup) internal.cellLookup = std::make_unique<CellLookupMap>();
            return *internal.cellLookup;
        }

        /// A row's sub-range ID, usable outside a frame (unlike IDManager::GetSubID).
        /// Invalid when out of range.
        tachyon::ID RowIDForIndex(int rowIdx) const noexcept
        {
            if (rowIdx >= internal.totalRowCount) return tachyon::ID::Invalid();
            return RowIDInRange(rowIdx);
        }

        /// As RowIDForIndex, without the bound on last frame's row count.
        tachyon::ID RowIDInRange(int rowIdx) const noexcept
        {
            if (internal.rowsRangeID == tachyon::ID::Invalid() || rowIdx < 0) return tachyon::ID::Invalid();
            tachyon::ID id{};
            id.value.subRangeParts.mode = tachyon::IDMode::SubRange;
            id.value.subRangeParts.index = static_cast<uint64_t>(rowIdx);
            id.value.subRangeParts.parentHashValue = internal.rowsRangeID.value.rangedParts.hashValue;
            return id;
        }

        /// Maps a visual (sorted) row index to its dataset index; identity when not sorted.
        int VisualToDataset(int visualIdx) const noexcept
        {
            if (!internal.rowOrder || visualIdx < 0 || visualIdx >= int(internal.rowOrder->size()))
                return visualIdx;
            return (*internal.rowOrder)[visualIdx];
        }

        /// Maps a dataset row index to its visual index, or -1 when absent; O(N) when sorted.
        int DatasetToVisual(int datasetIdx) const noexcept
        {
            if (!internal.rowOrder) return datasetIdx;
            const auto& v = *internal.rowOrder;
            for (size_t i = 0; i < v.size(); ++i)
                if (v[i] == datasetIdx) return int(i);
            return -1;
        }

        /// Rebuilds the sort permutation next frame; call after changing sorted data.
        void InvalidateRowOrder() noexcept { internal.rowOrderDirty = true; }

        /// With followTail: scrolls to (and selects) the last row next frame, as on first show.
        void RestartFollowTail() noexcept
        {
            internal.followInit         = false;
            internal.followPinned       = true;
            internal.prevFollowRowCount = 0;
        }

        /// Tree metadata of row `id` from TreeCell(); nullptr when not found.
        const TreeRowInfo* FindTreeRow(tachyon::ID id) const noexcept
        {
            if (!internal.treeRowInfo) return nullptr;
            auto it = internal.treeRowInfo->find(id);
            return (it == internal.treeRowInfo->end()) ? nullptr : &it->second;
        }
        /// Cell-mode: the row and column of a cell element; nullptr when not found.
        const CellLookupEntry* FindCell(tachyon::ID id) const noexcept
        {
            if (!internal.cellLookup) return nullptr;
            auto it = internal.cellLookup->find(id);
            return (it == internal.cellLookup->end()) ? nullptr : &it->second;
        }
    };

    // ---- Column-reorder drag state (survives across frames) ----
    //
    // Cells use explicit grid placement, so instead of reordering elements the dragged
    // column gets a Relative() offset. On drop, onReorderColumns fires.
    /// Column-reorder drag in progress; internal, owned by the application.
    struct ColumnDragState {
        /// The header's press, a drag once it moves the drag distance; keeps the section's
        /// scroll-X at the press, to correct the cursor for mid-drag scrolling.
        tachyon::Gesture<int32_t>     press;
        tachyon::ID                   tableID   = tachyon::ID::Invalid();
        int                       fromCol   = -1;
        int                       toCol     = -1;
        int32_t                   offsetX   = 0;       ///< pointer travel since the press, layout space
        /// Header rects at drag start (layout space), for edge-crossing.
        std::vector<tachyon::IntRect> headerRects;
        /// Inclusive target range, bounded by locked columns.
        int                       minTarget = 0;
        int                       maxTarget = 0;
        /// Body of the section being dragged in; drags never leave their section.
        tachyon::ID                   sectionBodyID = tachyon::ID::Invalid();

        /// The press has moved the drag distance: a column move, not a sort click.
        bool IsDragging() const { return press.Phase() == tachyon::GesturePhase::Dragging; }
    };

    // ---- Persistent tree reorder drop state (survives across frames) ----
    // Drives the drop indicator line; targetDepth indents it so After and Inside differ visibly.
    /// Tree reorder drop target under the cursor; internal, owned by the application.
    struct TreeDropState {
        tachyon::ID           targetRowID  = tachyon::ID::Invalid();
        TreeDropPosition  position     = TreeDropPosition::None;
        int               targetDepth  = 0;
    };

    // ---- Table: row x column data grid ----
    //
    // Transient state of one VirtualTable call. Event handlers run at end of frame and
    // must never read it; they capture TableState pointers instead.
    /// Transient state of one table emit; internal.
    struct TableEmit
    {
        // Inputs
        VirtualTableColumn*  columns     = nullptr;       ///< user-owned
        size_t               columnCount = 0;
        TableState*          userState   = nullptr;

        // Per-table derived values, filled by VirtualTable's prologue
        bool    dragActive            = false;
        bool    cellMode              = false;
        int32_t lastColDragFixedWidth = 0;
        /// Reorder-dragged column, or -1; emitted last so it paints on top.
        int     draggedCol            = -1;
        /// Copied from TableState::internal.anyHorzOverflow / anyVertOverflow (last frame).
        bool    anyHorzOverflow      = false;
        bool    anyVertOverflow      = false;
        bool    showHeaders          = true;
        /// Copied from TableState::columnSeparators.
        bool    columnSeparators     = true;

        /// Body text cell style; invalid falls back to theme.tableCellStyleRef.
        StyleRef cellStyleRef        = {};

        tachyon::EventHandler            sharedRowHandler;
        tachyon::EventHandler            sharedCellHandler;

        // Current position, read by Cell()/TreeCell()
        int               currentCol     = 0;
        tachyon::ID           currentRowID   = tachyon::ID::Invalid();
        tachyon::EventHandler currentRowHandler;
        int               directGridRow  = 0;
        int               directColStart = 0;

        /// Recording mode (BeginTable/Cell flow): cells are stored in columnCells[column][row]
        /// and replayed by EndTable. An empty slot means the row skipped that column.
        bool                isRecording = false;
        tachyon::ID             containerID = tachyon::ID::Invalid();
        StyleRef            style       = {};
        LayoutOverride      constraints = {};
        int                 rowCount    = 0;
        std::vector<std::vector<std::function<void()>>> columnCells;
    };

    /// @}
}
