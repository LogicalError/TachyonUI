#pragma once

// Docking: docked and floating panels, documents and layout presets. A library of its own on
// gui_controls, in namespace tachyon::docking: each function takes the application and a
// docking::Context, which the app owns. It works at points of the frame OnGUI doesn't reach,
// so the app installs it once:
//
//     docking::Context dockingContext;   // a member of the app class
//
//     docking::Install(*this, dockingContext);   // after Initialize
//     docking::BeginDockingContainer(*this, dockingContext, dockID, &layout);
//     docking::EndDockingContainer(*this, dockingContext);
//     docking::EmitFloatingDockWindows(*this, dockingContext);
//     docking::Cleanup(*this, dockingContext);   // before GUIApplication::Cleanup

#include <gui_controls/gui_application.h>
#include <gui_controls/subsystems/gui_subsystem_state.h>
#include <gui_docking/gui_docking_types.h>
#include <gui_docking/gui_dock_node.h>
#include <gui_docking/gui_layout_presets.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace tachyon::docking
{
    /// @addtogroup controls_docking
    /// @{

    /// Docking's styles, looked up in the theme after each load.
    struct Styles
    {
        StyleRef dockWindowStyleRef {};   ///< floating dock window - no internal padding
        StyleRef dockWindowLeafStyleRef {};   ///< a torn-off window's root leaf: the title bar over the panel
        StyleRef dockWindowPanelStyleRef {};   ///< the panel inset under a torn-off window's title bar
        StyleRef dockWindowBodyStyleRef {};   ///< a torn-off window's split layout, inset the same
        StyleRef documentsStyleRef {};   ///< the bar and the active document's panels, a column
        StyleRef documentBarStyleRef {};   ///< the bar: its row over the line
        StyleRef documentRowStyleRef {};   ///< the tabs, "+" and the list
        StyleRef documentTabBarStyleRef {};   ///< the tabs and "+"
        StyleRef documentTabStyleRef {};
        StyleRef documentNameStyleRef {};   ///< a tab's icon and name
        StyleRef documentExtensionStyleRef {};   ///< ".level", after the name
        StyleRef documentMarkStyleRef {};   ///< the slot for the close button or the unsaved dot
        StyleRef documentCloseStyleRef {};
        StyleRef documentDirtyStyleRef {};   ///< the unsaved-changes dot
        StyleRef documentLineStyleRef {};   ///< under the bar, in the active document's color
        StyleRef documentNewStyleRef {};   ///< "+"
        StyleRef documentListStyleRef {};   ///< "N open", listing every document
        StyleRef titleBarDocumentsStyleRef {};   ///< a document bar in a title bar (DocumentBar)
        StyleRef dockContainerStyleRef {};   ///< a docking container
        StyleRef dockContainerMainStyleRef {};   ///< a main window's docking area, with a side gutter
        StyleRef dockSplitHorzStyleRef {};   ///< horizontal flex row (split into left / right)
        StyleRef dockSplitVertStyleRef {};   ///< vertical flex column (split into top / bottom)
        StyleRef dockSizerHorzStyleRef {};   ///< vertical bar between left / right panes
        StyleRef dockSizerVertStyleRef {};   ///< horizontal bar between top / bottom panes
        StyleRef dockLeafStyleRef {};   ///< vertical flex: [tab bar][content]
        StyleRef dockContentStyleRef {};   ///< content area holding the selected panel's draw()
        IconID dockIcon {};   ///< returns a torn-off panel to its dock

        /// Looks them all up in `app`'s theme, after it loads.
        void Load(GUIApplication& app);
    };

    /// What docking keeps from frame to frame, the app's to own and pass to each of its
    /// functions. The hooks Install registers hold it by reference, so it stays where it is
    /// (it can't be copied).
    struct Context
    {
        Context() = default;
        Context(const Context&)            = delete;
        Context& operator=(const Context&) = delete;

        Styles   styles;
        uint32_t stylesGeneration = 0;   ///< the app's StylesGeneration the styles were looked up at

        DockTabDragSubsystem tabDrag;   ///< a dock tab being dragged, and the drop zone shown
        /// Each panel's content (its cached scope) by panel ID, for InvalidatePanel and for
        /// the panels an input acted in.
        RecentIDMap<ID> panelContentIDs;
        /// Between BeginDockingContainer and EndDockingContainer only; handlers hold pointers
        /// and never read it.
        DockingConstructionState dockingState;
        std::vector<DockingLayout*> layoutsThisFrame;   ///< built this frame: scroll sync and drops between them
        std::vector<Panel> closedPanels;                ///< closed this frame, kept until the next one starts
        std::vector<std::unique_ptr<FloatingDockWindow>> floatingDockWindows;
        std::vector<DocumentSet*> documentSetsThisFrame;   ///< the document sets built this frame
        DocumentDrag documentDrag;                      ///< the document tab being dragged, if any
        std::vector<IntRect> documentBarRects;          ///< last frame's document bars, screen pixels
        std::optional<DocumentMove> documentMove;       ///< a drop, done at the next frame's start
        /// The layouts kept in the saved UI state, by key (PersistDocking); ForgetDockingLayout
        /// takes one out.
        std::unordered_map<std::string, DockingLayout*> persistedLayouts;
        /// The documents RestoreUIState read, until the app takes them (TakeSavedDocuments).
        std::unordered_map<std::string, std::vector<SavedDocumentWindow>> savedDocuments;
    };

    /// Docking's styles in `app`'s theme, looked up again after each theme load.
    const Styles& GetStyles(GUIApplication& app, Context& context);

    /// Hooks docking into `app`'s frame (GUIApplication::OnFrameStage and the like): before
    /// each frame's construction, after its input, and before a theme reload clears the
    /// styles. Call it once, after Initialize.
    void Install(GUIApplication& app, Context& context);

    /// Closes the panels' floating windows (their panels hidden and destroyed) and lets go
    /// of the panels closed this frame. Call it before GUIApplication::Cleanup.
    void Cleanup(GUIApplication& app, Context& context);

    /// @name Panels and floating windows
    ///@{

    /// Adds a panel to `panels` (usually a DockingLayout's). onPanelGUI builds its content;
    /// onEnable / onDisable run when it becomes visible / hidden. panelType names its kind,
    /// which saved UI state matches panels by (else the title).
    void CreatePanel(GUIApplication& app, Context& context, std::unordered_map<tachyon::ID, tachyon::docking::Panel>& panels, ID id, std::string title, tachyon::IconID icon,
                     std::function<void()> onPanelGUI,
                     std::string panelType = {},
                     std::function<void()> onEnable = {},
                     std::function<void()> onDisable = {});

    /// As above, with a new static ID, which it returns. The ID goes back when the panel is
    /// closed (its tab, its window, its document, or a layout applied without it).
    inline tachyon::ID CreatePanel(GUIApplication& app, Context& context, std::unordered_map<tachyon::ID, tachyon::docking::Panel>& panels, std::string title, tachyon::IconID icon,
                        std::function<void()> onPanelGUI,
                        std::string panelType = {},
                        std::function<void()> onEnable = {},
                        std::function<void()> onDisable = {})
    {
        ID id = app.idManager.CreateStaticID();
        CreatePanel(app, context, panels, id, std::move(title), icon, std::move(onPanelGUI),
                    std::move(panelType), std::move(onEnable), std::move(onDisable));
        panels[id].internal.ownsID = true;
        return id;
    }


    /// Panel lifecycle. A panel is enabled iff it is the selectedTab of a leaf reachable
    /// from layout.root; the docking enables the visible ones each frame.
    /// DisableAllPanels brackets disruptive operations (theme reload, preset swap).
    void DisableAllPanels(GUIApplication& app, Context& context, DockingLayout& layout);


    /// Dock leaf whose tab bar contains screenPos, plus its owning layout (needed by
    /// TransferPanel for cross-layout drops). {nullptr, nullptr} on miss.
    DockLeafResult FindDockLeafAtScreenPos(GUIApplication& app, Context& context, tachyon::int2 screenPos);

    /// The leaf whose content (as last laid out) holds screenPos, the part of it the point
    /// is in (an edge, or Center), and its layout; none off every leaf's content. Tab bars
    /// aren't content: FindDockLeafAtScreenPos finds those.
    DockDropResult FindDockDropTargetAtScreenPos(GUIApplication& app, Context& context, tachyon::int2 screenPos);

    /// Call from OnGUI after the main docking container. Empty windows are closed.
    void EmitFloatingDockWindows(GUIApplication& app, Context& context);
    /// With documents in several main windows: in each, after its Documents, the windows of
    /// the panels torn from its documents. They belong to it, and to the window a document
    /// is moved to.
    void EmitFloatingDockWindows(GUIApplication& app, Context& context, const DocumentSet& documents);
    /// Moves a docked panel into its own window at a screen position, as tearing its tab
    /// off does; the window's Dock button returns it. False if the layout hasn't the panel.
    bool FloatPanel(GUIApplication& app, Context& context, DockingLayout& layout, ID panelID, int2 screenPos);
    /// Before an app destroys `layout`: closes the windows of the panels torn off it (they
    /// would dock back into it) and stops saving it.
    void ForgetDockingLayout(GUIApplication& app, Context& context, DockingLayout& layout);
    /// Closes a layout for good, as ForgetDockingLayout does, and empties it: its panels are
    /// hidden (onDisable) and destroyed, and the IDs CreatePanel made for them and its
    /// tree's go back. Call it before the app destroys a layout it made, or at exit.
    void ReleaseDockingLayout(GUIApplication& app, Context& context, DockingLayout& layout);

    /// Closes the window for good: its panels are disabled and destroyed.
    void CloseFloatingDockWindow(GUIApplication& app, Context& context, size_t index);

    /// Closes the panel at `tabIndex` of a docked leaf, as the tab's Close action does.
    void CloseDockedPanel(GUIApplication& app, Context& context, DockingLayout& layout, DockNode& leaf, int tabIndex);

    /// Closes a panel of `layout` for good, wherever it is: out of its tree (its leaf
    /// closing up when it empties), hidden first (onDisable) if it's shown, its ID back when
    /// CreatePanel made it. Its callbacks, and what they hold, are destroyed when the next
    /// frame starts, so it can be called from an input handler.
    void ClosePanel(GUIApplication& app, Context& context, DockingLayout& layout, ID panelID);

    /// Adds a document at the end of `set`, with new static IDs and an empty layout, which
    /// the caller fills (CreatePanel, MakeLeaf). The first one added becomes the active one.
    Document& CreateDocument(GUIApplication& app, Context& context, DocumentSet& set, std::string name, std::string extension, std::string kind,
                             tachyon::IconID icon);
    /// Closes `set`'s document at `index` for good: its panels are disabled and destroyed,
    /// its torn-off panel windows closed, its IDs released and its layout no longer saved
    /// (PersistDocking). The active document stays
    /// active; when it's the one closed, the next one (else the one before) takes over.
    /// Call from OnGUI, not from an input handler.
    void CloseDocument(GUIApplication& app, Context& context, DocumentSet& set, int index);
    /// Closes every document of `set`, as CloseDocument does each: at exit, say.
    void CloseAllDocuments(GUIApplication& app, Context& context, DocumentSet& set);

    /// Moves a panel from sourceNode/sourceLayout to targetLayout, fixing up selectedTab.
    void TransferPanel(tachyon::ID panelID, tachyon::docking::DockNode* sourceNode,
                              DockingLayout* sourceLayout,
                              DockingLayout* targetLayout);

    ///@}


    /// @name Docking
    ///@{

    // ---- DockingContainer ----
    /// Builds `layout`'s docked panels (each one's onPanelGUI) in a container, enabling the
    /// visible panels first. Then call EmitFloatingDockWindows.
    bool BeginDockingContainer(GUIApplication& app, Context& context, ID id, DockingLayout* layout, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, in the theme's dock style.
    inline bool BeginDockingContainer(GUIApplication& app, Context& context, ID id, DockingLayout* layout, LayoutOverride&& constraints = {})
        { return BeginDockingContainer(app, context, id, layout, GetStyles(app, context).dockContainerStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline bool BeginDockingContainer(GUIApplication& app, Context& context, DockingLayout* layout, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return BeginDockingContainer(app, context, app.idManager.AllocateDynamicID(site), layout, style, std::move(constraints)); }
    /// As above, with the call site as the ID, in the theme's dock style.
    inline bool BeginDockingContainer(GUIApplication& app, Context& context, DockingLayout* layout, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return BeginDockingContainer(app, context, app.idManager.AllocateDynamicID(site), layout, GetStyles(app, context).dockContainerStyleRef, std::move(constraints)); }
    /// Closes BeginDockingContainer.
    void EndDockingContainer(GUIApplication& app, Context& context);

    /// The document bar of `set`, under the title bar, and below it the active document's
    /// panels, filling the rest of the window's column. Each tab is in its document type's
    /// colors; a click shows that document, its close button (or Ctrl+W) asks
    /// DocumentSet::onClose and closes it on the next frame. Then call EmitFloatingDockWindows.
    void Documents(GUIApplication& app, Context& context, ID id, DocumentSet& set, LayoutOverride&& constraints = {});
    /// The document bar of `set` alone: its tabs, "+", "N open" and the line in the active
    /// document's color. With DocumentPanels, the two parts of Documents placed apart (the
    /// bar in the title bar, say); call it first, once a frame. In
    /// GetStyles(app, context).titleBarDocumentsStyleRef, which fits it in a title bar, it leaves its line out:
    /// DocumentLine draws it under the whole title bar.
    void DocumentBar(GUIApplication& app, Context& context, ID id, DocumentSet& set, StyleRef style, LayoutOverride&& constraints = LayoutOverride::Auto());
    /// As above, in the theme's document bar style.
    inline void DocumentBar(GUIApplication& app, Context& context, ID id, DocumentSet& set, LayoutOverride&& constraints = LayoutOverride::Auto()) { DocumentBar(app, context, id, set, GetStyles(app, context).documentBarStyleRef, std::move(constraints)); }
    /// The line under the document bar of `set`, in the active document's color, across
    /// what it's in: after the title bar the bar is in.
    void DocumentLine(GUIApplication& app, Context& context, const DocumentSet& set, LayoutOverride&& constraints = LayoutOverride::Auto());
    /// The active document's panels of `set`, after its DocumentBar.
    void DocumentPanels(GUIApplication& app, Context& context, DocumentSet& set, LayoutOverride&& constraints = LayoutOverride::Auto());

    ///@}


    /// Invalidates a docked panel's cached content by panel id. Safe from event handlers.
    void        InvalidatePanel(GUIApplication& app, Context& context, ID panelId);

    /// @name Saved UI state
    ///@{
    /// Keeps the layout's dock tree in the app's saved UI state (GUIApplication::PersistJson);
    /// panels are matched by type, else by title, and get their own states back.
    void PersistDocking(GUIApplication& app, Context& context, std::string key, DockingLayout& layout);
    /// Keeps the documents of each main window that `windows` lists when the state is saved:
    /// their names, kinds and order, the active one, each one's dock tree, and the window's
    /// position, size and mode. The app makes them again (TakeSavedDocuments).
    void PersistDocuments(GUIApplication& app, Context& context, std::string key, std::function<std::vector<DocumentWindowRef>()> windows);
    /// Keeps the saved layouts and the file types' layouts.
    void PersistLayoutPresets(GUIApplication& app, std::string key, LayoutPresets& presets);
    /// The main windows of documents RestoreUIState read for `key`, in the order they were
    /// listed; empty when none were saved. Taking them clears them. Make each document with
    /// its panels, then RestoreDocumentLayout, and place each window with RestoreWindowPlace.
    std::vector<SavedDocumentWindow> TakeSavedDocuments(Context& context, std::string_view key);
    /// Lays a document's panels out as saved, and gives them their own states back:
    /// - panels by type, else title; with several of one kind, the n-th in the saved tree
    ///   is the n-th the document has
    /// - a panel the saved tree names that the document hasn't (a second of a kind, say)
    ///   is made by `makePanel`, as for ApplyDockLayout; without it, it's left out
    /// - the document's panels the saved tree doesn't have go to its first leaf
    /// False when nothing was saved for it or it can't be read: the document keeps its layout.
    bool RestoreDocumentLayout(GUIApplication& app, Context& context, Document& document, const SavedDocument& saved,
                               const std::function<std::optional<ID>(std::string_view key)>& makePanel = {});
    /// Puts the window where the saved one was, when it's next declared.
    void RestoreWindowPlace(GUIApplication& app, ID windowID, const SavedDocumentWindow& saved);
    /// A layout's dock tree as text, panels by type, else title, as a LayoutPreset keeps
    /// it; empty when it has none. Floating panels aren't in it.
    std::string SaveDockLayout(const DockingLayout& layout);
    /// Lays a layout's panels out as `tree` (SaveDockLayout's text) says:
    /// - a panel it names that the layout hasn't is made by `makePanel`, given the panel's
    ///   type, else title; it creates the panel in layout.panels and returns its ID, or
    ///   nothing to leave that tab out
    /// - with several of one kind in the tree, each is a panel of its own: the layout's
    ///   own first, then ones `makePanel` makes
    /// - panels it doesn't name are closed, as closing their tabs does
    /// - the old tree's node and tab-bar IDs go back
    /// False when the tree can't be read or has no panel left: the layout stays as it was.
    /// Call it outside the layout's Docking, e.g. before it in the frame.
    bool ApplyDockLayout(GUIApplication& app, Context& context, DockingLayout& layout, std::string_view tree,
                         const std::function<std::optional<ID>(std::string_view key)>& makePanel = {});
    ///@}

    /// A docking container's scope: EndDockingContainer runs when it leaves.
    ///
    ///     if (auto dock = docking::DockingContainer(*this, dockingContext, dockID, &layout)) { }
    class [[nodiscard]] ContainerScope
    {
    public:
        ContainerScope(GUIApplication& app, Context& context, bool open) : m_app(&app), m_context(&context), m_open(open) {}
        ContainerScope(ContainerScope&& other) noexcept : m_app(std::exchange(other.m_app, nullptr)), m_context(other.m_context), m_open(other.m_open) {}
        ContainerScope(const ContainerScope&)            = delete;
        ContainerScope& operator=(const ContainerScope&) = delete;
        ContainerScope& operator=(ContainerScope&&)      = delete;
        ~ContainerScope() { End(); }

        /// Ends the container now instead of when the scope leaves.
        void End()
        {
            if (GUIApplication* app = std::exchange(m_app, nullptr))
                EndDockingContainer(*app, *m_context);
        }
        explicit operator bool() const { return m_open; }

    private:
        GUIApplication* m_app;
        Context*        m_context;
        bool            m_open;
    };
    /// The scope for BeginDockingContainer, taking its arguments.
    template<class... A> auto DockingContainer(GUIApplication& app, Context& context, A&&... a)
    { return ContainerScope(app, context, BeginDockingContainer(app, context, std::forward<A>(a)...)); }

    /// @}
}
