#pragma once

#include <gui_core/gui_id.h>
#include <gui_core/gui_base_types.h>
#include <gui_core/style/gui_style_text.h>      // IconID

#include <gui_controls/gui_dock_node.h>          // DockNode, DockDropTarget
#include <gui_core/windows/gui_window_backend.h> // WindowMode

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Docking + panel data model: Panel, DockingLayout (tree + panel registry),
// per-frame construction state, hit-test results and floating windows.

namespace tachyon
{
    /// @addtogroup controls_docking
    /// @{


    // ---- TabBar: reorderable tabs ----
    /// What a tab bar offers besides its tabs.
    struct TabBarOptions {
        std::string_view closeLabel = "Close Panel"; ///< the item of a tab's context menu that closes it
        /// "+N" after the tabs that fit lists the rest. Without it the caller lists them another
        /// way; what it adds after the tabs is left room for (TabBarMemory::trailingWidth).
        bool listHidden = true;
        bool layoutMenu = true;  ///< the context menus offer Collapse Rows / Multiple Rows
        /// An element around the bar (its row, say) that counts as the bar while a tab is
        /// dragged: in it the tab reorders, and only off it is it dragged out. Invalid: the bar.
        tachyon::ID dropArea = tachyon::ID::Invalid();
    };

    /// Construction state of the current tab bar; internal.
    struct TabBarState {
        tachyon::ID barID = tachyon::ID::Invalid();
        int*    selectedIndex = nullptr;
        int     nextTabIndex = 0;
        std::function<void(int)>               onClose;    ///< tab index, when its close button is clicked
        std::function<void(int, tachyon::int2)>    onDragOut;  ///< tab index and mouse release pos
        TabBarLayout* layout = nullptr;         ///< the bar's layout, which its context menu sets
        TabBarOptions options;
        std::vector<bool> shown;                ///< by tab index; empty: every tab is shown
        struct HiddenTab { int index = 0; tachyon::IconID icon = tachyon::IconID::Invalid; std::string text; };
        std::vector<HiddenTab> hidden;          ///< the tabs left out, listed by the overflow button
    };

    /// Construction state of the current tab, between BeginTab and EndTab; internal.
    struct TabState {
        bool        open     = false;  ///< BeginTab built it (it wasn't left out)
        tachyon::ID id       = tachyon::ID::Invalid();
        tachyon::ID bodyID   = tachyon::ID::Invalid();
        int         index    = 0;
        bool        selected = false;
    };

    /// What a tab bar keeps across frames (element data store, by bar ID): its keyboard
    /// navigation, and the sizes it measured, in pixels, that decide which tabs fit.
    struct TabBarMemory {
        int tabCount   = 0;  ///< last frame's
        int focusIndex = -1; ///< the tab that takes focus as it's built, after an arrow key
        TabBarLayout layout = TabBarLayout::OneRow;   ///< for a bar whose caller doesn't keep one

        std::vector<int32_t> widths;        ///< by tab index; a hidden tab keeps its last width
        int32_t              barWidth = 0;  ///< the bar's inner width
        int32_t              overflowWidth = 0; ///< the overflow button's width
        int32_t              trailingWidth = 0; ///< what the caller adds after the tabs, always shown
    };

    // ---- Panel + DockingContainer ----
    // Panel: a unit of UI content, built by onPanelGUI during OnGUI. DockNodes store only
    // panel IDs; the Panels live in the DockingLayout.
    /// A unit of docked UI content: a title, an optional icon, and the callback that builds it.
    struct Panel {
        tachyon::ID               id = tachyon::ID::Invalid();      ///< key in DockingLayout::panels
        std::string           title;                                      ///< tab label
        tachyon::IconID           icon = tachyon::IconID::Invalid;  ///< tab icon

        /// Optional kind tag that presets serialize to pick a factory on load.
        /// Empty for one-off panels.
        std::string           panelType;

        /// Builds the panel's content (inside the panel's area); not called while hidden.
        std::function<void()> onPanelGUI;

        /// Docked panels are cached by default (rebuilt on resize and input inside them).
        ///   - return a value -> also rebuild whenever it changes (data the cache can't observe);
        ///   - return nullopt -> don't cache this frame (e.g. a live profiler).
        std::function<std::optional<uint64_t>()> cacheSignature;

        /// Called when the panel becomes visible (its leaf's selected tab).
        std::function<void()> onEnable;
        /// Called when the panel is hidden. Hidden panels get no onPanelGUI and should release
        /// lazily created resources.
        std::function<void()> onDisable;

        /// Called after a frame in which the user acted in the panel: pressed, released or
        /// dragged the mouse in it, scrolled over it, or typed in it (its focused element). The
        /// handlers have run by then, so what they changed is changed. The pointer only passing
        /// over it doesn't count.
        ///
        /// For panels that show the same data: the others are cached and don't see the change,
        /// so rebuild the ones that need it. What needs it is the app's to say.
        ///
        ///     panel.onChanged = [this, id] {
        ///         for (const ID other : inspectorPanels)
        ///             if (other != id) InvalidatePanel(other);
        ///     };
        std::function<void()> onChanged;

        /// The panel's own view state, kept with its layout in the saved UI state (a pan and
        /// zoom, a camera, the page open), as text in a form of the panel's choosing. saveState
        /// runs as the state is saved; an empty string keeps nothing. restoreState gets that
        /// text back when the layout it was saved with comes back (RestoreUIState for a
        /// PersistDocking layout, RestoreDocumentLayout for a document's), for the panel of
        /// the same key. With several of one key, each gets its own: they're matched by the
        /// order they're in in the dock tree.
        ///
        ///     panel.saveState    = [this] { return nodes::SaveViewState(graph); };   // gui_nodes.h
        ///     panel.restoreState = [this](std::string_view s) { RestoreViewState(graph, s); };
        std::function<std::string()>          saveState;
        std::function<void(std::string_view)> restoreState;

        /// Kept by the docking; not part of the API.
        struct Internal
        {
            /// onEnable fired without a matching onDisable.
            bool enabled = false;
            /// CreatePanel made its ID: it goes back when the panel is closed. One the app gave
            /// is the app's to release.
            bool ownsID = false;
        } internal;  ///< not part of the API

        /// Scroll position, kept here so a hidden tab keeps it (ScrollManagement prunes
        /// handles of elements not in the tree).
        tachyon::int2             scrollOffset { 0, 0 };
    };

    /// A docking area: the split/tab tree and the panels its leaves refer to by ID.
    ///
    ///     const ID scene = CreatePanel(layout.panels, "Scene", IconID::Invalid, [this] { ScenePanel(); });
    ///     const ID log   = CreatePanel(layout.panels, "Log",   IconID::Invalid, [this] { LogPanel(); });
    ///     layout.root = MakeSplit(DockSplitMode::LeftPinned, 220, MakeLeaf({ scene }), MakeLeaf({ log }));
    ///
    ///     // In OnGUI, inside a window:
    ///     BeginDockingContainer(dockID, &layout, LayoutOverride::Auto());
    ///     EndDockingContainer();
    ///     EmitFloatingDockWindows();
    ///
    /// Panels torn off it float in windows that dock back into it: before destroying a layout
    /// while the app runs on, call ForgetDockingLayout (CloseDocument does for a document's).
    struct DockingLayout {
        std::unique_ptr<tachyon::DockNode>     root;    ///< the dock tree; leaves hold panel tabs
        std::unordered_map<tachyon::ID, Panel> panels;  ///< every panel of this layout, by ID

        /// OS window hosting this layout, refreshed each frame. A cross-window tab drop
        /// raises it, since the OS may otherwise focus an arbitrary window when the source closes.
        tachyon::ID hostWindowID = tachyon::ID::Invalid();

        /// A torn-off window's layout: a root leaf puts its tabs in the window's title bar.
        bool                  tabsInTitleBar = false;
        std::function<void()> onDock;   ///< the title bar's Dock button (none when unset)

        /// Builds the items of a tab group's "+" menu, after its last tab: the panels that can
        /// be added there, each adding one with AddPanelToLeaf(layout.root.get(), leafNodeID, id).
        /// No "+" when unset. A torn-off window's layout takes its home layout's.
        std::function<void(DockingLayout& layout, tachyon::ID leafNodeID)> newTabMenu;
    };

    /// Construction state of the current docking container. Valid only between
    /// BeginDockingContainer and EndDockingContainer; handlers must capture pointers instead.
    struct DockingConstructionState {
        tachyon::ID        containerID = tachyon::ID::Invalid();
        DockingLayout* layout      = nullptr;
    };

    /// Result of FindDockLeafAtScreenPos: the leaf and its layout, both null on a miss.
    struct DockLeafResult {
        tachyon::DockNode* leaf   = nullptr;
        DockingLayout* layout = nullptr;
    };

    /// Result of FindDockDropTargetAtScreenPos: the drop target and its layout.
    struct DockDropResult {
        tachyon::DockDropTarget target;
        DockingLayout*      layout = nullptr;
    };

    // ---- Floating dock windows ----
    // A torn-off tab dropped outside every dock area gets its own OS window.
    /// A floating OS window holding torn-off panels in its own layout.
    struct FloatingDockWindow {
        tachyon::ID       windowID    = tachyon::ID::Invalid();  ///< static, persists across frames
        DockingLayout layout;                                     ///< the window's own dock tree and panels
        tachyon::int2     spawnPosition {};                   ///< screen pixels, used on the first frame only
        bool          positioned = false;                 ///< once true, the OS manages the position
        DockingLayout*  home       = nullptr;                ///< layout Dock returns the panels to
        tachyon::ID  homeLeafID = tachyon::ID::Invalid(); ///< leaf the panels were torn from
        bool            dockRequested = false;                ///< Dock clicked; done next frame
    };

    // ---- Documents ----
    // The level above panels: each document owns a whole panel layout, and the document bar
    // swaps the workspace below it.
    /// A document: a level, prefab, material graph, ... with its own panels.
    struct Document {
        tachyon::ID     id   = tachyon::ID::Invalid();   ///< its tab's; CreateDocument makes a static one
        std::string     name;                            ///< "Forest"
        std::string     extension;                       ///< ".level", after the name, muted
        /// The type, which picks its colors: the classes .document-tab-<kind>,
        /// .document-name-<kind> and .document-line-<kind>, or the plain .document-tab,
        /// .document-name and .document-line when the theme has none for it.
        std::string     kind;
        tachyon::IconID icon  = tachyon::IconID::Invalid;
        bool            dirty = false;                   ///< unsaved changes: a dot on its tab
        DockingLayout   layout;                          ///< its panels

        /// Kept by the documents; not part of the API.
        struct Internal
        {
            tachyon::ID dockID       = tachyon::ID::Invalid(); ///< its docking container
            bool        closeAsked   = false;  ///< its tab asked to close it; done at the next Documents
        } internal;  ///< not part of the API
    };

    /// The documents one main window shows, in tab order, and which one is active.
    ///
    ///     Document& forest = CreateDocument(documents, "Forest", ".level", "level", levelIcon);
    ///     CreatePanel(forest.layout.panels, ...);   forest.layout.root = MakeLeaf({ ... });
    ///
    ///     // In OnGUI, under the title bar:
    ///     Documents(documentsID, documents);
    struct DocumentSet {
        /// Boxed, so a document's layout keeps its address (torn-off panels refer to it).
        std::vector<std::unique_ptr<Document>> documents;
        int active = 0;   ///< index of the shown document

        /// The "+" after the last tab; none when unset.
        std::function<void()> onNew;
        /// Every document's tab groups' "+" menu (DockingLayout::newTabMenu); none when unset.
        std::function<void(DockingLayout& layout, tachyon::ID leafNodeID)> newTabMenu;
        /// Asked before a document is closed from its tab: false keeps it open (to ask about
        /// unsaved changes first, then CloseDocument). Unset: it closes.
        std::function<bool(Document&)> onClose;
        /// A tab dropped outside every document bar: the document, taken out of the set, for a
        /// new main window (its own DocumentSet) at the screen position the tab was dropped
        /// at. Unset: the tab goes back.
        std::function<void(std::unique_ptr<Document>, tachyon::int2)> onTearOff;

        /// The shown document; null when there are none.
        Document*       Active()       { return active >= 0 && active < int(documents.size()) ? documents[size_t(active)].get() : nullptr; }
        const Document* Active() const { return active >= 0 && active < int(documents.size()) ? documents[size_t(active)].get() : nullptr; }

        /// Kept by the documents; not part of the API.
        struct Internal
        {
            tachyon::ID barID    = tachyon::ID::Invalid();  ///< the bar, a drop target for documents
            tachyon::ID tabBarID = tachyon::ID::Invalid();
            tachyon::ID hostWindowID = tachyon::ID::Invalid();  ///< the OS window it's in
            tachyon::IntRect barRect {};          ///< last frame's, in screen pixels
            std::vector<tachyon::IntRect> tabRects;   ///< by document; empty for one left out
        } internal;  ///< not part of the API
    };

    /// A main window of documents, for PersistDocuments: its OS window and its documents.
    struct DocumentWindowRef {
        tachyon::ID        windowID  = tachyon::ID::Invalid();
        const DocumentSet* documents = nullptr;
    };

    /// A document as SaveUIState kept it: which one it was, and how its panels were laid out.
    struct SavedDocument {
        std::string name;
        std::string extension;
        std::string kind;
        std::string layout;   ///< its dock tree (SerializeDockTree), panels by type, else title
        /// Its panels' own view states (Panel::saveState), by panel key; several of one key in
        /// the order they're in the tree.
        std::vector<std::pair<std::string, std::string>> panelStates;
    };

    /// A main window of documents as SaveUIState kept it (TakeSavedDocuments).
    struct SavedDocumentWindow {
        std::vector<SavedDocument> documents;   ///< in tab order
        int              active = 0;            ///< the one shown
        tachyon::IntRect rect {};               ///< where it was, screen pixels; empty when not known
        WindowMode       mode = WindowMode::Normal;
        tachyon::IntRect monitor {};            ///< the monitor it was on; empty when not known
    };

    /// A document tab being dragged, for the document bars it passes over; internal.
    struct DocumentDrag {
        Document*    document = nullptr;
        DocumentSet* source   = nullptr;
        int32_t      tabWidth = 0;   ///< pixels
        int32_t      grabOffset = 0; ///< from the tab's left edge to where it was pressed, pixels
    };

    /// A document dropped on another bar or torn off, done at the start of the next frame;
    /// internal.
    struct DocumentMove {
        Document*     document = nullptr;
        DocumentSet*  source   = nullptr;
        DocumentSet*  target   = nullptr;   ///< null: torn off
        int           index    = 0;         ///< where in the target
        tachyon::int2 screenPos {};
    };

    /// @}
}
