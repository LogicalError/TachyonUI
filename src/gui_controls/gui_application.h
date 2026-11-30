#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>
#include <cassert>
#include <source_location>
#include <span>
#include <functional>
#include <initializer_list>
#include <string>
#include <thread>
#include <utility>

#include <gui_core/frame/gui_frame_clock.h>
#include <gui_core/graphics/gui_graphics_context.h>
#include <gui_core/graphics/gui_renderer.h>

#include <gui_core/text/gui_clipboard.h>
#include <gui_core/text/gui_text_system.h>
#include <gui_core/text/gui_text_atlas_manager.h>

#include <gui_core/windows/gui_os_window_manager.h>
#include <gui_core/windows/gui_window_registry.h>
#include <gui_core/windows/gui_window_backend.h>
#include <gui_core/windows/gui_image_window_backend.h>

#include <gui_core/style/gui_style.h>
#include <gui_core/style/gui_gradient_manager.h>
#include <gui_core/style/gui_style_manager.h>

#include <gui_core/input/gui_input_state.h>
#include <gui_core/input/gui_navigation.h>
#include <gui_core/input/gui_input_manager.h>
#include <gui_core/input/gui_command_manager.h>
#include <gui_core/input/gui_input_handler_func.h>

#include <gui_core/layout/gui_layout_engine.h>

#include <gui_core/elements/gui_element_storage.h>
#include <gui_core/gui_recent_id_map.h>

#include <gui_core/graphics/gui_custom_draw_context.h>

#include <gui_core/state/gui_state_manager.h>
#include <gui_core/state/gui_tab_chain_manager.h>

#include <gui_core/frame/gui_frame_pipeline.h>

#include <gui_core/gui_id_manager.h>

#include <gui_controls/gui_transition_manager.h>
#include <gui_core/frame/gui_redraw.h>
#include <gui_controls/gui_type_dimensions.h>
#include <gui_controls/gui_default_handlers.h>
#include <gui_controls/gui_tooltip_manager.h>
#include <gui_controls/gui_menu_manager.h>
#include <gui_controls/gui_dock_node.h>
#include <gui_controls/gui_theme.h>
#include <gui_controls/gui_content.h>
#include <gui_controls/gui_progress_types.h>
#include <gui_controls/gui_curve_types.h>
#include <gui_controls/gui_plot_types.h>
#include <gui_controls/gui_viewport_types.h>
#include <gui_controls/gui_timeline_types.h>
#include <gui_controls/controls_toolbar_dock.h>
#include <gui_core/gui_result.h>

#include <gui_controls/gui_widget_state_types.h>
#include <gui_controls/gui_node_view_types.h>
#include <gui_controls/gui_table_types.h>
#include <gui_controls/gui_tree_grid_types.h>
#include <gui_controls/gui_docking_types.h>
#include <gui_controls/gui_layout_presets.h>
#include <gui_controls/gui_notification_types.h>

#include <gui_controls/subsystems/gui_subsystem_state.h>
#include <gui_controls/subsystems/gui_label_group_subsystem.h>
#include <gui_controls/subsystems/gui_button_group_subsystem.h>
#include <gui_controls/subsystems/gui_color_picker_subsystem.h>
#include <gui_controls/subsystems/gui_gradient_editor_subsystem.h>
#include <gui_controls/subsystems/gui_reorderable_subsystem.h>
#include <gui_controls/subsystems/gui_ui_cache_subsystem.h>

namespace tachyon
{
    /// @addtogroup app
    /// @{

    /// Checks the result of an element-storage call (e.g. elementStorage.Add): a failure is
    /// reported as API misuse and the caller carries on.
    void VERIFY(ElementStorageResult result);
    /// As above, for windowRegistry calls.
    void VERIFY(RegistryResult result);

    /// WindowUserClosed is accepted too: it's the expected outcome when a window can't be reopened.
    void VERIFY(AddWindowResult result);
    /// Checks the result of closing a window: misuse (outside a frame, already closed) is
    /// reported; other failures assert.
    void VERIFY(RequestCloseResult result);


    // ---- MessageDialog: a modal question (GUIApplication::MessageDialog) ----
    /// The icon beside a MessageDialog's text.
    enum class MessageIcon : uint8_t { Warning, Quit, Question, Info, Error };
    /// How a MessageButton is styled: Primary for the main choice, Danger for a destructive one.
    enum class MessageButtonKind : uint8_t { Secondary, Primary, Danger };

    /// A button of a MessageDialog.
    struct MessageButton
    {
        /// A verb that says what happens ("Quit", "Keep mine"), never Yes / No. Its first
        /// letter is the Alt mnemonic.
        std::string_view  label;
        MessageButtonKind kind      = MessageButtonKind::Secondary;   ///< its look; see MessageButtonKind
        bool              alignLeft = false;   ///< the alternative to the main choice ("Don't save")
    };

    /// An affected item, listed in a well: a name, an optional color dot and note, and a
    /// checkbox when `checked` is set.
    struct MessageDialogItem
    {
        std::string_view name;             ///< e.g. a file name
        std::string_view meta;             ///< e.g. "12 edits"
        color4f          color {};         ///< alpha 0: no dot
        bool*            checked = nullptr;   ///< shows a checkbox bound to it when set
    };

    /// What a MessageDialog shows.
    struct MessageDialogDesc
    {
        MessageIcon                        icon = MessageIcon::Question;   ///< beside the text
        std::string_view                   title;      ///< a question: "Quit Test?"
        std::string_view                   message;    ///< one or two sentences on what happens
        std::span<const MessageButton>     buttons;    ///< MessageDialog returns an index into these
        int                                defaultButton = 0;    ///< focused at first; Enter
        int                                cancelButton  = -1;   ///< Esc and the close button; -1: the default one
        std::span<const MessageDialogItem> items;      ///< affected items, listed in a well
        bool*                              dontAskAgain = nullptr;   ///< shows "Don't ask again" when set
        std::string_view                   details;    ///< collapsible technical details (mono)
        /// Shows a text field editing it, under the message, with the keyboard in it at
        /// first; Enter in it chooses the default button. For a name to give, say.
        std::string*                       input = nullptr;
    };

    // Outside GUIApplication: GCC can't use a nested struct's member initializers in a
    // default argument of the class being defined.
    /// What GUIApplication::Initialize sets up besides the core systems. All on by default;
    /// a host that does one itself turns it off.
    struct GUIApplicationInitializeOptions
    {
        bool loadStyles             = true;  ///< load the theme (InitializeStyles)
        bool commandShortcuts       = true;  ///< route keys to commandManager's shortcuts
        bool repaintWhileResizing   = true;  ///< onGui = OnFrame, unless onGui is already set
        bool closeMenusOnWindowMove = true;  ///< open menus close when a window moves or resizes
        /// The optional fallback fonts (Noto: other scripts, emoji, symbols), relative to
        /// the resource root, e.g. "fonts/Noto-otf". Empty: only the built-in fonts.
        std::string_view fallbackFonts {};
        /// How many images can be registered at once, fonts, icons and gradients included.
        /// 0: the backend's default (Vulkan: 4096). The device may hold fewer;
        /// graphicsContext->GetImageSlotCount() says how many there are.
        uint32_t imageSlots = 0;
        /// Which GPU to render with, when there's more than one: "integrated", "discrete", the
        /// GPU's number in the log's list, or part of its name (GraphicsContext::SetGpuPreference).
        /// Empty: the backend's choice, a discrete GPU first. TACHYON_GPU takes its place when set.
        std::string_view gpu {};
        /// The graphics API to render with. Empty: the default (Metal on macOS, else Vulkan).
        /// GraphicsAPI::None: no GPU, the null backend. An API that isn't registered (its
        /// backend library not linked, see RegisterGraphicsBackend) fails Initialize; one whose
        /// device can't start (Direct3D 12 without its runtime) falls back to the default,
        /// with a warning. A backend set with SetGraphicsBackend takes its place.
        std::optional<GraphicsAPI> graphicsAPI {};
    };

    /// The application: owns the windows, the systems and the frame loop. Subclass it, build
    /// the UI in OnGUI, and call Initialize, then Run (or the frame calls), then Cleanup.
    ///
    ///     class HelloApp : public tachyon::GUIApplication
    ///     {
    ///     public:
    ///         tachyon::Result<void> Initialize(const InitializeOptions& options = {}) override
    ///         {
    ///             if (tachyon::Result<void> result = GUIApplication::Initialize(options); !result)
    ///                 return result;
    ///             windowID = idManager.CreateStaticID();   // windows need stable IDs
    ///             return {};
    ///         }
    ///
    ///         void OnGUI() override   // every frame: describe the whole UI
    ///         {
    ///             if (BeginWindow(windowID, "Hello", tachyon::LayoutOverride{}.Size(360, 160)))
    ///                 Button("Greet", [this] { ++greetings; });
    ///             EndWindow();   // always, whatever BeginWindow returned
    ///         }
    ///
    ///     private:
    ///         tachyon::ID windowID = tachyon::ID::Invalid();
    ///         int         greetings = 0;
    ///     };
    ///
    /// Every control is a member function, grouped below by family.
    class GUIApplication
    {
    public:
        /// Routes input events to the elements; also holds global handlers. Created by Initialize.
        std::unique_ptr<InputManager>     inputManager;
        /// Lays out the elements each frame. Created by Initialize.
        std::unique_ptr<LayoutEngine>     layoutEngine;
        /// The OS windows and their render contexts. Created by Initialize.
        std::unique_ptr<OSWindowManager>  windowManager;
        /// The glyph atlas. Created by Initialize.
        std::unique_ptr<TextAtlasManager> textAtlasManager;
        /// Text and images to copy and paste (Get / Set, GetImage / SetImage); from SetClipboard.
        std::unique_ptr<IClipboard>       clipboard;

        /// Shapes, measures and edits text. Created by Initialize.
        ITextSystem*        textSystem      { nullptr };
        IWindowBackend*     windowBackend   { nullptr };   ///< SetWindowBackend's windows plus render-to-image windows
        GraphicsContext*    graphicsContext { nullptr };   ///< the backend from SetGraphicsBackend
        /// The graphics backend's renderer.
        GUIRenderer*        guiRenderer     { nullptr };

        /// Element IDs: static ones (CreateStaticID), call-site ones (AllocateDynamicID) and
        /// parent scopes (PushParent / PopParent).
        IDManager           idManager{};
        /// Per-element interaction state (hover, focus, clicks) and the construction stacks
        /// (disabled, selected).
        GUIStateManager     guiStateManager{};
        /// In-progress visual state transitions, per element.
        TransitionManager   transitionManager{};
        /// The Tab-key focus order, rebuilt each frame.
        TabChainManager     tabChainManager{};

        /// The open menus and the menu bar's triggers.
        MenuManager         menuManager{};
        /// When a tooltip shows (delaySeconds) and for which element.
        TooltipManager      tooltipManager{};

    private:
        /// Per-frame stage pipeline. Declared before the subsystems, which register
        /// callbacks in it, so they are destroyed first.
        FramePipeline       m_frame{};

        std::unique_ptr<SliderFieldTrackSubsystem> m_sliderFieldTrack;
        std::unique_ptr<MenuRectsSubsystem>        m_menuRects;
        std::unique_ptr<LabelGroupSubsystem>       m_labelGroup;
        std::unique_ptr<ButtonGroupSubsystem>      m_buttonGroup;
        std::unique_ptr<ColorPickerSubsystem>      m_colorPickerSub;
        std::unique_ptr<GradientEditorSubsystem>   m_gradientEditorSub;
        std::unique_ptr<RenameSubsystem>           m_renameSub;
        std::unique_ptr<ReorderableSubsystem>      m_reorderable;
        std::unique_ptr<DockTabDragSubsystem>      m_dockTabDragSub;
        ToolbarWindowDragSubsystem                 m_toolbarWindowDrag{};
        std::unique_ptr<UICacheManager>            m_uiCache;

    public:
        /// @name State
        ///@{

        /// GPU pages for the gradients styles use.
        GradientManager     gradientManager{};
        /// The registered styles; Px converts CSS pixels to pixels at the UI scale.
        StyleManager        styleManager { gradientManager };

        /// This frame's element tree.
        ElementStorage      elementStorage { styleManager, &guiStateManager.GetElementDataStore() };
        /// The elements of each window, filled as the windows are built.
        WindowRegistry      windowRegistry {};

        /// Commands, their shortcuts and the undo history.
        CommandManager      commandManager {};

        /// Runs a frame from inside the OS's modal resize loop, so windows repaint while resized.
        /// Initialize sets it unless repaintWhileResizing is off or it is already set.
        OnGuiFunc           onGui           {};

        /// The loaded theme: the style refs, icons and metrics the controls use; theme.GetStyle
        /// finds a CSS class.
        GUITheme theme{};


        /// Set to true to end Run (UpdateFrame then returns false).
        bool applicationQuit = false;
        /// Internal: when the current frame started (set by UpdateFrame).
        std::chrono::steady_clock::time_point m_frameStart{};
        /// The last frame's duration in seconds, including any vsync wait or Run's pace wait.
        float frameTime = 0.0f;
        /// CPU work per frame, excluding the vsync stall in present.
        float frameBuildTime = 0.0f;

        /// Rolling per-frame timing history in ms, recorded only while profiling is enabled.
        struct FrameTimingSample { float buildMs = 0.0f; float totalMs = 0.0f; };
        static constexpr int kFrameHistoryCount = 240;   ///< ~4s @ 60fps

        /// Copies the ring chronologically (oldest first) into out.
        void GetFrameTimingHistory(std::span<FrameTimingSample> out) const;

        ///@}


        /// @name Panels and floating windows
        ///@{

        /// Adds a panel to `panels` (usually a DockingLayout's). onPanelGUI builds its content;
        /// onEnable / onDisable run when it becomes visible / hidden. panelType names its kind,
        /// which saved UI state matches panels by (else the title).
        void CreatePanel(std::unordered_map<tachyon::ID, tachyon::Panel>& panels, ID id, std::string title, tachyon::IconID icon,
                         std::function<void()> onPanelGUI,
                         std::string panelType = {},
                         std::function<void()> onEnable = {},
                         std::function<void()> onDisable = {});

        /// As above, with a new static ID, which it returns. The ID goes back when the panel is
        /// closed (its tab, its window, its document, or a layout applied without it).
        tachyon::ID CreatePanel(std::unordered_map<tachyon::ID, tachyon::Panel>& panels, std::string title, tachyon::IconID icon,
                            std::function<void()> onPanelGUI,
                            std::string panelType = {},
                            std::function<void()> onEnable = {},
                            std::function<void()> onDisable = {})
        {
            ID id = idManager.CreateStaticID();
            CreatePanel(panels, id, std::move(title), icon, std::move(onPanelGUI),
                        std::move(panelType), std::move(onEnable), std::move(onDisable));
            panels[id].internal.ownsID = true;
            return id;
        }


        /// Panel lifecycle. A panel is enabled iff it is the selectedTab of a leaf reachable
        /// from layout.root; the docking enables the visible ones each frame.
        /// DisableAllPanels brackets disruptive operations (theme reload, preset swap).
        void DisableAllPanels(DockingLayout& layout);

        /// One OS window per floating toolbar. Closed windows are erased and their IDs released.
        void EmitFloatingToolbarWindows(std::vector<struct FloatingToolbarItem>& floatingItems,
                                        const struct FloatingToolbarOptions* options = nullptr);

        /// Dock leaf whose tab bar contains screenPos, plus its owning layout (needed by
        /// TransferPanel for cross-layout drops). {nullptr, nullptr} on miss.
        DockLeafResult FindDockLeafAtScreenPos(tachyon::int2 screenPos);

        /// The leaf whose content (as last laid out) holds screenPos, the part of it the point
        /// is in (an edge, or Center), and its layout; none off every leaf's content. Tab bars
        /// aren't content: FindDockLeafAtScreenPos finds those.
        DockDropResult FindDockDropTargetAtScreenPos(tachyon::int2 screenPos);

        /// Call from OnGUI after the main docking container. Empty windows are closed.
        void EmitFloatingDockWindows();
        /// With documents in several main windows: in each, after its Documents, the windows of
        /// the panels torn from its documents. They belong to it, and to the window a document
        /// is moved to.
        void EmitFloatingDockWindows(const DocumentSet& documents);
        /// Moves a docked panel into its own window at a screen position, as tearing its tab
        /// off does; the window's Dock button returns it. False if the layout hasn't the panel.
        bool FloatPanel(DockingLayout& layout, ID panelID, int2 screenPos);
        /// Before an app destroys `layout`: closes the windows of the panels torn off it (they
        /// would dock back into it) and stops saving it.
        void ForgetDockingLayout(DockingLayout& layout);
        /// Closes a layout for good, as ForgetDockingLayout does, and empties it: its panels are
        /// hidden (onDisable) and destroyed, and the IDs CreatePanel made for them and its
        /// tree's go back. Call it before the app destroys a layout it made, or at exit.
        void ReleaseDockingLayout(DockingLayout& layout);

        /// Closes the window for good: its panels are disabled and destroyed.
        void CloseFloatingDockWindow(size_t index);

        /// Closes the panel at `tabIndex` of a docked leaf, as the tab's Close action does.
        void CloseDockedPanel(DockingLayout& layout, DockNode& leaf, int tabIndex);
        /// For a control with shortcuts of its own (CommandManager::RegisterMode): while the
        /// focus is within `owner`, the command mode is `mode`; once it's within none, Default
        /// again. Call it as the control is built, every frame it is. The mode is set once a
        /// frame, before input is handled, from where the focus is, so two controls of one mode
        /// (two panels of a kind) don't undo each other. Default claims nothing.
        void ClaimCommandMode(ID owner, CommandMode mode);

        /// Closes a panel of `layout` for good, wherever it is: out of its tree (its leaf
        /// closing up when it empties), hidden first (onDisable) if it's shown, its ID back when
        /// CreatePanel made it. Its callbacks, and what they hold, are destroyed when the next
        /// frame starts, so it can be called from an input handler.
        void ClosePanel(DockingLayout& layout, ID panelID);

        /// Adds a document at the end of `set`, with new static IDs and an empty layout, which
        /// the caller fills (CreatePanel, MakeLeaf). The first one added becomes the active one.
        Document& CreateDocument(DocumentSet& set, std::string name, std::string extension, std::string kind,
                                 tachyon::IconID icon);
        /// Closes `set`'s document at `index` for good: its panels are disabled and destroyed,
        /// its torn-off panel windows closed, its IDs released and its layout no longer saved
        /// (PersistDocking). The active document stays
        /// active; when it's the one closed, the next one (else the one before) takes over.
        /// Call from OnGUI, not from an input handler.
        void CloseDocument(DocumentSet& set, int index);
        /// Closes every document of `set`, as CloseDocument does each: at exit, say.
        void CloseAllDocuments(DocumentSet& set);

        /// Moves a panel from sourceNode/sourceLayout to targetLayout, fixing up selectedTab.
        static void TransferPanel(tachyon::ID panelID, tachyon::DockNode* sourceNode,
                                  DockingLayout* sourceLayout,
                                  DockingLayout* targetLayout);

        ///@}

        /// @name Setup and resources
        ///@{

        /// Cleans up when Cleanup wasn't called (an early return, a failed test), so the
        /// device, windows and contexts don't outlive the application.
        virtual ~GUIApplication();

        /// See GUIApplicationInitializeOptions.
        using InitializeOptions = GUIApplicationInitializeOptions;

        /// Creates the backends not set before, the window manager, the text system and the
        /// subsystems, and loads the theme. An error when the graphics or text setup fails.
        virtual Result<void> Initialize(const InitializeOptions& options = {});
        /// Releases what Initialize created, including the backends set before it. Safe without
        /// Initialize.
        virtual void Cleanup();

        /// Loads the current theme at the current font scale; an error when it can't be opened.
        Result<void> InitializeStyles();

        /// Called after every successful theme/font reload (and by subclasses at startup) to
        /// re-register styles/icons the reload wiped. Reset any bookkeeping of stale StyleRefs.
        virtual void OnStylesReloaded() {}

        /// Deferred to the start of the next frame; safe from event handlers.
        /// fontScale multiplies every CSS font-size.
        void RequestReloadTheme(std::string_view themePath, float fontScale);
        /// How the last reload went; on an error the previous theme stays.
        const Result<void>& ThemeReloadResult() const { return m_themeReload; }
        const std::string& GetThemePath() const { return m_themePath; }

        /// Replaces the palette's accent with `accent` (its dark color in a dark palette, its
        /// light one in a light palette), and the colors derived from it along with it; none
        /// goes back to the palette's own. Applied, like RequestReloadTheme, at the start of
        /// the next frame, and kept through theme changes. kAccentPresets has the design's.
        ///     SetAccent(kAccentPresets[1].colors);   // teal
        void SetAccent(std::optional<AccentColors> accent);
        /// SetAccent's accent; none while the palette's own is used.
        const std::optional<AccentColors>& GetAccent() const { return m_accent; }

        /// Sets a theme variable ("--bg-panel") to a CSS value ("#202020", "6px",
        /// "0 4px 12px rgba(0, 0, 0, 0.4)") for the theme loaded, in place of what its palette
        /// and the style files set, and of the accent. Each theme keeps its own: switch to
        /// another and back, and they're back. A color shows on the next frame, anything else
        /// as the theme loads again at the start of it. theme.GetVariables() lists the
        /// variables a theme editor can offer; PersistThemeVariables keeps them.
        ///     SetThemeVariable("--radius-md", "6px");
        void SetThemeVariable(std::string_view name, std::string_view value);
        /// Back to the theme's own value for `name`.
        void ClearThemeVariable(std::string_view name);
        /// Back to the theme's own values for all of them, for the theme loaded.
        void ClearThemeVariables();
        /// The variables set with SetThemeVariable for the theme loaded.
        const ThemeVariableOverrides& GetThemeVariables() const;

        /// The folder the resources load from: compiled shaders, default fonts and
        /// relative theme paths. Empty (the default) is the working directory; a
        /// package user passes TACHYON_RESOURCE_DIR, which the package defines.
        /// Call before Initialize.
        void SetResourceRoot(std::string_view root) { m_resourceRoot = std::string(root); }
        const std::string& GetResourceRoot() const { return m_resourceRoot; }

        ///@}

        /// @name Input for render-to-image windows
        ///@{

        /// Input for render-to-image windows (WindowFlags::RenderToImage), which get
        /// none from the OS. Positions are in the window's pixels. The window is under
        /// the pointer from a mouse event until InjectMouseLeave, and has keyboard
        /// focus from any injected input until InjectFocus(windowID, false). A window
        /// opened from it as an image (WindowImagePopups) takes the focus as an OS popup
        /// does, and keeps it until a press in the window that opened it.
        void InjectMouseMove(ID windowID, int2 pos, KeyModifier mods = KeyModifier::None);
        /// A button press (down) or release at pos.
        void InjectMouseButton(ID windowID, int2 pos, MouseButtons button, bool down, KeyModifier mods = KeyModifier::None);
        /// A wheel scroll by offset at pos.
        void InjectMouseScroll(ID windowID, int2 pos, float2 offset, KeyModifier mods = KeyModifier::None);
        /// The pointer left the window.
        void InjectMouseLeave(ID windowID);
        /// The pen, before the pointer events it goes with; a default PenState is the mouse.
        void InjectPen(ID windowID, const PenState& pen);
        /// A trackpad pinch by `scale` where the pointer is.
        void InjectPinch(ID windowID, float scale, KeyModifier mods = KeyModifier::None);
        /// Gives the window keyboard focus, or takes it away.
        void InjectFocus(ID windowID, bool focused);
        /// A key event; typed text goes through InjectText.
        void InjectKey(ID windowID, KeyCode key, KeyAction action, KeyModifier mods = KeyModifier::None);
        /// Typed text, one character event per codepoint.
        void InjectText(ID windowID, std::string_view utf8);

        /// The last rendered frame of a render-to-image window: BGRA8, tightly packed
        /// rows, bgra holding width x height x 4 bytes of its pixel size.
        Result<void> ReadWindowPixels(ID windowID, std::span<uint8_t> bgra);

        ///@}

        /// @name Backends, styles and scale
        ///@{

        /// The graphics backend Initialize uses; without one it uses the API in
        /// InitializeOptions, else CreateDefaultGraphicsContext (with
        /// TachyonUI::gui_backend_default linked: Metal on macOS, else Vulkan). Set it up
        /// through its own API first, for example SetExternalDevice to render on the host's
        /// device. Owned until Cleanup. Call before Initialize.
        void SetGraphicsBackend(std::unique_ptr<GraphicsContext> backend) { m_graphicsBackend = std::move(backend); }

        /// The OS windows and their input; Initialize wraps it to add render-to-image
        /// windows. Without one it uses CreateDefaultWindowBackend (SDLWindowBackend with
        /// TachyonUI::gui_backend_default linked), and fails when none is registered.
        /// Owned until Cleanup. Call before Initialize.
        void SetWindowBackend(std::unique_ptr<IWindowBackend> backend) { m_osWindowBackend = std::move(backend); }
        /// Copy and paste for text fields, and of images. Defaults to CreateDefaultClipboard:
        /// SDL's clipboard with TachyonUI::gui_backend_default linked, else a LocalClipboard.
        /// Owned until Cleanup. Call before Initialize.
        void SetClipboard(std::unique_ptr<IClipboard> clipboardImpl) { clipboard = std::move(clipboardImpl); }

        /// Host memory functions for what can be routed: Vulkan objects, VMA,
        /// vk-bootstrap and SDL (only when the GUI starts SDL). See AllocationHooks
        /// for how long they must live. Call before Initialize.
        void SetAllocationHooks(const AllocationHooks& hooks) { m_allocationHooks = hooks; }

        /// The CSS rule files loaded after the palette, in order; relative paths are
        /// next to the palette file. Defaults to the library's "styles.css". An app
        /// appends its own and finds their classes with theme.GetStyle. Call before
        /// Initialize, or follow with RequestReloadTheme.
        void SetStyleFiles(std::span<const std::string_view> files);
        float GetGlobalFontScale() const { return m_globalFontScale; }

        /// Extra UI zoom on top of the main window's display scale (1 follows the OS). Styles
        /// are registered at display scale x zoom. May be called before Initialize.
        void  SetUIScale(float scale);
        float GetUIScale() const { return m_uiScale; }

        /// Reduced motion: changes of state show at once instead of blending. By default it
        /// follows the OS (on Windows, "Animation effects" turned off); true or false sets it,
        /// nullopt follows the OS again.
        void SetReducedMotion(std::optional<bool> reduced);
        /// True while a theme switch is crossfading (the old look fading out over the new).
        bool IsThemeCrossfading() const { return !m_crossfades.empty(); }
        /// Whether changes of state show at once now.
        bool IsReducedMotion() const { return transitionManager.IsReducedMotion(); }

        /// What the wheel and a trackpad's two-finger scroll do over the canvases that pan and
        /// zoom (node view, curve and timeline editors, plots): zoom, or scroll the view. A pinch
        /// zooms, and the middle button (or Alt + left) drags the view, either way. By default
        /// DefaultWheelMode(): Pan on macOS, Zoom elsewhere.
        void      SetWheelMode(WheelMode mode) { m_wheelMode = mode; }
        WheelMode GetWheelMode() const { return m_wheelMode; }

        ///@}

        /// @name The frame
        ///@{

        /// Builds the UI; called each frame.
        virtual void OnGUI() = 0;

        /// Loops over the frame calls below until the app quits; an error when the GPU device
        /// was lost and couldn't be made again (a host's device).
        Result<void> Run();

        /// One frame, for a host with its own main loop:
        ///
        ///     while (app.UpdateFrame()) { app.RecordFrame(); /* the host's own work */ app.PresentFrame(); }
        ///
        /// UpdateFrame pumps OS events and input (false once the app quits). RecordFrame builds
        /// the UI and records and submits every window; render-to-image windows are done then.
        /// A lost GPU device is made again first; an error when it can't be (a host's device).
        /// PresentFrame presents the OS windows and may wait for vsync. Run also keeps frames
        /// to the display's refresh rate when presenting doesn't wait (a mailbox swapchain, a
        /// window the compositor draws); a host's loop paces its own frames.
        bool         UpdateFrame();
        /// See UpdateFrame.
        Result<void> RecordFrame();
        /// See UpdateFrame.
        void         PresentFrame();

        /// How often Run draws a frame; RedrawMode::WhenNeeded by default, which sleeps while
        /// nothing changes. Switch it any time: Always for an app that animates all the time,
        /// WhenChanged to build every frame but draw only the windows that changed.
        void       SetRedrawMode(RedrawMode mode) { m_redrawMode = mode; RequestRedraw(); }
        RedrawMode GetRedrawMode() const { return m_redrawMode; }
        /// Asks for a frame, for a change the UI can't see by itself: data from another thread,
        /// a value the app animates. Safe from any thread; wakes a sleeping Run.
        void  RequestRedraw();
        /// Asks for a frame `seconds` from now (a clock's next tick). Safe from any thread.
        void  RequestRedrawIn(float seconds);
        /// Whether a frame is needed now. Always true except in WhenNeeded, where it's true
        /// after input, while something animates or the last frame's draws changed, and when a
        /// redraw asked for is due. A host's loop can skip RecordFrame and PresentFrame, or
        /// sleep, while it's false:
        ///
        ///     while (app.UpdateFrame()) { if (app.NeedsFrame()) { app.RecordFrame(); app.PresentFrame(); } else Sleep(app.SecondsUntilFrame()); }
        bool  NeedsFrame() const;
        /// Seconds until a frame is needed: 0 when NeedsFrame is true, INFINITY when nothing is
        /// due (only input or a request will need one).
        float SecondsUntilFrame() const;

        ///@}

        /// @name Event handlers and control building blocks
        ///@{

        // ---- Event handler factories ----
        //
        // Event handlers run at END OF FRAME (input dispatch), not during OnGUI. Captures must
        // outlive the frame: user-owned pointers, GUIApplication members and copies are fine;
        // transient construction state (m_treeState, ...) and OnGUI stack locals are not.
        //
        /// A handler that flips `toggle` on click.
        tachyon::EventHandler MakeToggleHandler(bool& toggle);
        /// A handler that calls onClick on click. The callable is kept in the handler as it is,
        /// so a small one doesn't make the handler allocate.
        template <class OnClick>
        tachyon::EventHandler MakeButtonHandler(OnClick&& onClick) { return tachyon::MakeButtonHandler(guiStateManager, std::forward<OnClick>(onClick)); }
        /// A label's handler: a click focuses the control the label belongs to.
        tachyon::EventHandler MakeLabelHandler();

        /// Adds an element, with its interaction state, to the current window; for custom elements.
        tachyon::ElementRef RegisterElement(tachyon::Element&& element, LayoutOverride&& constraints);
        /// As above, with `text` registered as its text.
        tachyon::ElementRef RegisterElement(tachyon::Element&& element, std::string_view text, LayoutOverride&& constraints);


        /// While building a popup's trigger: true, and the key taken, when Escape was pressed
        /// this frame with the keyboard in the popup's window or on the trigger.
        bool TakeEscapeFor(ID popupWindowID, ID triggerID);

        /// As RegisterElement, for a control: it joins the Tab order and needs a valid ID.
        tachyon::ElementRef RegisterControl(tachyon::Element&& element, LayoutOverride&& constraints);
        /// The element just registered drawn as valid inside a BeginInvalid scope: the part of a
        /// control that shows it invalid is another one (a check box's box, not its row).
        void DrawnValid(tachyon::ElementRef ref);
        /// As above, with `text` registered as its text.
        tachyon::ElementRef RegisterControl(tachyon::Element&& element, std::string_view text, LayoutOverride&& constraints);
        /// As above; createTextID registers the text, given the element with its current state.
        tachyon::ElementRef RegisterControl(tachyon::Element&& element, std::function<TextID(tachyon::Element& element)> createTextID, LayoutOverride&& constraints);

        /// A menu row: an icon slot, the label and a trailing text (a shortcut or a submenu
        /// arrow). The row takes the input and the highlight. `reserveIcon` keeps the icon
        /// slot without an icon, so labels line up in a menu that mixes both. `lit` shows it
        /// hovered whatever the pointer does: a submenu's row while its submenu is open.
        tachyon::ElementRef MenuItemRow(ID id, tachyon::EventHandler handler, StyleRef rowStyle,
                                    bool reserveIcon, IconID icon, std::string_view text,
                                    std::string_view trailing, StyleRef trailingStyle,
                                    LayoutOverride&& constraints, bool destructive = false, bool lit = false);
        /// SearchField, also giving the ID of its text field (to focus it).
        /// Internal: the body of MenuItem and DestructiveMenuItem.
        bool MenuItemImpl(ID id, const GUIContent& content, std::string_view shortcut,
                          std::function<void()> onClick, StyleRef style, bool destructive, LayoutOverride&& constraints);
        /// The content's tooltip, if it has one, on the control `id`.
        void ShowContentTooltip(ID id, const GUIContent& content) { if (!content.tooltip.empty()) SetTooltip(id, content.tooltip); }

        /// Value fields emitted in between show a dash for mixed values (e.g. across a selection)
        /// and can't be edited.
        bool BeginIndeterminate() { guiStateManager.Construction().PushIndeterminate(); return true; }
        /// Closes BeginIndeterminate.
        void EndIndeterminate()   { guiStateManager.Construction().PopIndeterminate(); }

        ///@}

        /// @name Buttons and toggles
        ///@{

        /// Controls take (id, icon, text, ..., style, constraints), each part optional. A
        /// change is reported twice: input is handled after the frame it arrives in, where the
        /// callback runs; the return value is true in the next frame. Without an id, the
        /// control's ID comes from its call site.
        bool        Button(ID id, const GUIContent& content, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's button style.
        inline bool Button(ID id, const GUIContent& content, std::function<void()> onClick,                 LayoutOverride&& constraints = {}) { return Button(id,  content, std::move(onClick), theme.controls->button, std::move(constraints)); }
        /// A command's shortcut as keycaps, one per key ("Ctrl" "C"); a chord's two steps apart
        /// by a comma. Without one, `unassigned` in a muted color. A flat button: onClick runs
        /// on a click anywhere on it (to rebind the shortcut, say).
        bool        ShortcutButton(ID id, const CommandManager::Command& command, std::function<void()> onClick,
                                   std::string_view unassigned = "Unassigned", LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline bool Button(       const GUIContent& content, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Button(idManager.AllocateDynamicID(site), content, std::move(onClick), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's button style.
        inline bool Button(       const GUIContent& content, std::function<void()> onClick,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Button(idManager.AllocateDynamicID(site), content, std::move(onClick), theme.controls->button, std::move(constraints)); }

        /// Icon button for a command; the tooltip shows its name, and its shortcut in a chip
        /// after it ("Undo" then "Ctrl Z").
        bool        CommandButton(CommandID command, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's button style.
        inline bool CommandButton(CommandID command, LayoutOverride&& constraints = {}) { return CommandButton(command, theme.controls->button, std::move(constraints)); }

        /// A checkbox (a box, checked with a tick) and its label; a click calls onToggle with the new value.
        bool        Checkbox(ID id, bool value, std::string_view text, std::function<void(bool)> onToggle, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's checkbox style.
        inline bool Checkbox(ID id, bool value, std::string_view text, std::function<void(bool)> onToggle,                 LayoutOverride&& constraints = {}) { return Checkbox(id, value, text, std::move(onToggle), theme.checkboxStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Checkbox(       bool value, std::string_view text, std::function<void(bool)> onToggle, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Checkbox(idManager.AllocateDynamicID(site), value, text, std::move(onToggle), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's checkbox style.
        inline bool Checkbox(       bool value, std::string_view text, std::function<void(bool)> onToggle,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Checkbox(idManager.AllocateDynamicID(site), value, text, std::move(onToggle), theme.checkboxStyleRef, std::move(constraints)); }
        /// Checks and unchecks `value` itself.
        inline bool Checkbox(ID id, bool& value, std::string_view text, StyleRef style, LayoutOverride&& constraints = {}) { return Checkbox(id, value, text, [&value](bool newValue){ value = newValue; }, style, std::move(constraints)); }
        /// As above, in the theme's checkbox style.
        inline bool Checkbox(ID id, bool& value, std::string_view text = {},           LayoutOverride&& constraints = {}) { return Checkbox(id, value, text, [&value](bool newValue){ value = newValue; }, theme.checkboxStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Checkbox(       bool& value, std::string_view text, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Checkbox(idManager.AllocateDynamicID(site), value, text, [&value](bool newValue){ value = newValue; }, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's checkbox style.
        inline bool Checkbox(       bool& value, std::string_view text = {},           LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Checkbox(idManager.AllocateDynamicID(site), value, text, [&value](bool newValue){ value = newValue; }, theme.checkboxStyleRef, std::move(constraints)); }

        /// An on/off switch (track and knob) with an optional label after it, e.g. "On".
        bool        Switch(ID id, bool value, std::string_view text, std::function<void(bool)> onToggle, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's switch style.
        inline bool Switch(ID id, bool value, std::string_view text, std::function<void(bool)> onToggle,                 LayoutOverride&& constraints = {}) { return Switch(id, value, text, std::move(onToggle), theme.switchStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Switch(       bool value, std::string_view text, std::function<void(bool)> onToggle, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Switch(idManager.AllocateDynamicID(site), value, text, std::move(onToggle), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's switch style.
        inline bool Switch(       bool value, std::string_view text, std::function<void(bool)> onToggle,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Switch(idManager.AllocateDynamicID(site), value, text, std::move(onToggle), theme.switchStyleRef, std::move(constraints)); }
        /// Switches `value` itself.
        inline bool Switch(ID id, bool& value, std::string_view text, StyleRef style, LayoutOverride&& constraints = {}) { return Switch(id, value, text, [&value](bool newValue){ value = newValue; }, style, std::move(constraints)); }
        /// As above, in the theme's switch style.
        inline bool Switch(ID id, bool& value, std::string_view text = {},           LayoutOverride&& constraints = {}) { return Switch(id,                            value, text, [&value](bool newValue){ value = newValue; }, theme.switchStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Switch(       bool& value, std::string_view text, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Switch(idManager.AllocateDynamicID(site), value, text, [&value](bool newValue){ value = newValue; }, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's switch style.
        inline bool Switch(       bool& value, std::string_view text = {},           LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Switch(idManager.AllocateDynamicID(site), value, text, [&value](bool newValue){ value = newValue; }, theme.switchStyleRef, std::move(constraints)); }

        /// A button that shows pressed while `value` is on; a click calls onToggle with the new value.
        bool        Toggle(ID id, bool value, const GUIContent& content, std::function<void(bool)> onToggle, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's toggle style.
        inline bool Toggle(ID id, bool value, const GUIContent& content, std::function<void(bool)> onToggle,                 LayoutOverride&& constraints = {}) { return Toggle(id,  value, content, std::move(onToggle), theme.controls->toggle, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Toggle(       bool value, const GUIContent& content, std::function<void(bool)> onToggle, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Toggle(idManager.AllocateDynamicID(site), value, content, std::move(onToggle), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's toggle style.
        inline bool Toggle(       bool value, const GUIContent& content, std::function<void(bool)> onToggle,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Toggle(idManager.AllocateDynamicID(site), value, content, std::move(onToggle), theme.controls->toggle, std::move(constraints)); }
        /// Toggles `value` itself.
        inline bool Toggle(ID id, bool& value, const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {}) { return Toggle(id,  value, content, [&value](bool newValue){ value = newValue; }, style, std::move(constraints)); }
        /// As above, in the theme's toggle style.
        inline bool Toggle(ID id, bool& value, const GUIContent& content,                 LayoutOverride&& constraints = {}) { return Toggle(id,  value, content, [&value](bool newValue){ value = newValue; }, theme.controls->toggle, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Toggle(       bool& value, const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Toggle(idManager.AllocateDynamicID(site), value, content, [&value](bool newValue){ value = newValue; }, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's toggle style.
        inline bool Toggle(       bool& value, const GUIContent& content,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Toggle(idManager.AllocateDynamicID(site), value, content, [&value](bool newValue){ value = newValue; }, theme.controls->toggle, std::move(constraints)); }

        /// A button at work: a spinner in place of its icon and `busyText` ("Saving...") in
        /// place of its text, as wide as it was before, and clicks ignored. While `busy` is
        /// false it's an ordinary Button; empty `busyText` keeps the text.
        bool        BusyButton(ID id, const GUIContent& content, bool busy, std::string_view busyText,
                               std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's button style.
        inline bool BusyButton(ID id, const GUIContent& content, bool busy, std::string_view busyText,
                               std::function<void()> onClick, LayoutOverride&& constraints = {}) { return BusyButton(id, content, busy, busyText, std::move(onClick), theme.controls->button, std::move(constraints)); }

        ///@}

        /// @name Progress and loading
        /// Spinners, the sliding segment and the skeleton's shine move every frame; a
        /// BeginCached scope holding one is rebuilt every frame (ElementFlags::Animated).
        ///@{

        /// A bar `value` (0 to 1, clamped) of the way full; `failed` fills it in the error
        /// color, for work that stopped. The theme's bar is 6px high; progressBarSmallStyleRef's
        /// is 4px, for lists and the status bar.
        void        ProgressBar(ID id, float value, bool failed, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, not failed, in the theme's bar style.
        inline void ProgressBar(ID id, float value, LayoutOverride&& constraints = {}) { ProgressBar(id, value, false, theme.progressBarStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void ProgressBar(       float value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { ProgressBar(idManager.AllocateDynamicID(site), value, false, theme.progressBarStyleRef, std::move(constraints)); }

        /// A bar for work of unknown length: a segment with soft ends slides along it, from
        /// start to end every 1.2 s.
        void        IndeterminateProgressBar(ID id, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's bar style.
        inline void IndeterminateProgressBar(ID id, LayoutOverride&& constraints = {}) { IndeterminateProgressBar(id, theme.progressBarStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void IndeterminateProgressBar(LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { IndeterminateProgressBar(idManager.AllocateDynamicID(site), theme.progressBarStyleRef, std::move(constraints)); }

        /// A ring with an arc going round it, a turn every 0.8 s, in the theme's track and
        /// accent colors: work under way. 12, 16 or 18px across unless `constraints` say.
        void        Spinner(ID id, SpinnerSize size = SpinnerSize::Medium, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline void Spinner(SpinnerSize size = SpinnerSize::Medium, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Spinner(idManager.AllocateDynamicID(site), size, std::move(constraints)); }

        /// A ring filled `value` (0 to 1, clamped) of the way round, clockwise from the top,
        /// the percentage in its middle. The theme's is 36px across.
        void        CircularProgress(ID id, float value, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's style.
        inline void CircularProgress(ID id, float value, LayoutOverride&& constraints = {}) { CircularProgress(id, value, theme.circularProgressStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void CircularProgress(       float value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { CircularProgress(idManager.AllocateDynamicID(site), value, theme.circularProgressStyleRef, std::move(constraints)); }

        /// A placeholder bar where content is still loading, sized as the content it stands
        /// for (give it a width), with a shine sweeping across it every 1.5 s; still with
        /// reduced motion.
        void        Skeleton(ID id, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's style.
        inline void Skeleton(ID id, LayoutOverride&& constraints = {}) { Skeleton(id, theme.skeletonStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void Skeleton(LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Skeleton(idManager.AllocateDynamicID(site), theme.skeletonStyleRef, std::move(constraints)); }

        /// A piece of work in full: its name and percent (or `note`) over its bar, a cancel
        /// button when `onCancel` is set, and `detail` under it. Failed: the error icon, the bar
        /// in the error color, the reason in error text and a Retry button when `onRetry` is
        /// set, with a turning arrow. Done: a check, the name and `note` (how long it took) on one line.
        void        TaskProgress(ID id, const ProgressTask& task, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline void TaskProgress(       const ProgressTask& task, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { TaskProgress(idManager.AllocateDynamicID(site), task, std::move(constraints)); }

        /// The steps of a longer job, one a row: a glyph for its state (a check once done, a
        /// spinner while running, a dashed ring while pending, a cross and "failed" once failed),
        /// its name, and its `note` (or percent) at the end of the line; under the running one, a
        /// small bar and its `detail`, in line with the names.
        void        ProgressSteps(ID id, std::span<const ProgressTask> steps, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline void ProgressSteps(       std::span<const ProgressTask> steps, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { ProgressSteps(idManager.AllocateDynamicID(site), steps, std::move(constraints)); }

        /// A piece of work in a status bar: a small spinner, its name, a 120px bar and its
        /// `note` ("1,240 / 3,800") or percent.
        void        StatusProgress(ID id, const ProgressTask& task, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline void StatusProgress(       const ProgressTask& task, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { StatusProgress(idManager.AllocateDynamicID(site), task, std::move(constraints)); }

        /// A "3 tasks" pill with a chevron, for a status bar, that opens a popover listing `tasks`: each with its
        /// name, a small bar, its percent or state and a cancel button when `onCancel` is set.
        /// Shows nothing while `tasks` is empty. Returns whether the popover is open.
        bool        BackgroundTasks(ID id, std::span<const ProgressTask> tasks, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline bool BackgroundTasks(       std::span<const ProgressTask> tasks, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BackgroundTasks(idManager.AllocateDynamicID(site), tasks, std::move(constraints)); }

        ///@}

        /// @name Timeline
        ///@{

        /// Playback on one row: go to the start, step back a frame, play or pause, step on a
        /// frame, go to the end and loop; the time and frame; and a scrubber with ticks (every
        /// second when there's room), the `progress` fill, a line per marker and the playhead.
        /// A press or drag on the scrubber moves the playhead there, onto a frame. Keys on the
        /// focused scrubber: Space plays or pauses, Left / Right step a frame, Page Down /
        /// Page Up go to the previous / next marker, Home / End to the ends; Escape during a
        /// drag puts the playhead back. A step is a frame, or a hundredth of the length
        /// without frames; stepping pauses.
        /// Edits `state`; the app moves it on while it plays (AdvanceTimeline). Returns true
        /// on the frame the user changed it.
        bool        Timeline(ID id, TimelineState& state, const TimelineOptions& options, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline bool Timeline(       TimelineState& state, const TimelineOptions& options, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Timeline(idManager.AllocateDynamicID(site), state, options, std::move(constraints)); }

        /// A timeline editor over `view`: a toolbar (the transport, with the previous and next
        /// key in place of the frame steps; the time; the frame rate; Snap; zoom), the track
        /// list beside the ruler and the lanes, and a scroll bar under them.
        /// - The track list: groups (a chevron, a color chip, eye and lock), properties (a
        ///   button to key them at the playhead), audio (mute, solo) and events; a filter and
        ///   an add button (`onAddTrack`) over it; a right click opens `onTrackContextMenu`.
        /// - The ruler: a press or drag moves the playhead; Shift + drag sets the loop range,
        ///   its ends drag, Ctrl + click clears it.
        /// - The lanes: keys (a group's summed up), audio clips with their waveform, events.
        ///   A click selects a key (Shift adds, Ctrl toggles), a drag on the empty lanes
        ///   selects those in a box, and a drag on a selected key moves them all, onto frames
        ///   while Snap is on; Escape puts them back.
        /// - Over the ruler and the lanes, the wheel zooms round the pointer and Shift + the
        ///   wheel pans; a drag with the right button pans along the time and scrolls the
        ///   rows.
        /// - Keys on the focused lanes: Delete removes the selected keys, Left / Right move
        ///   them a frame, Ctrl+A selects them all, K keys the selected track at the playhead,
        ///   Space plays or pauses, Home / End go to the ends, Escape clears the selection.
        /// Every change to the tracks or the loop range is a TimelineEdit, handed to the data's
        /// `onEdit` for undo; the playhead and selection change directly. `view` is a
        /// TimelineView, or `{ data, state }` for one of several editors of the same tracks.
        void        TimelineEditor(ID id, TimelineViewRef view, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline void TimelineEditor(       TimelineViewRef view, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { TimelineEditor(idManager.AllocateDynamicID(site), view, std::move(constraints)); }

        ///@}

        /// @name Curves
        ///@{

        /// A curve in a box, over the curves' range: a click opens the curve editor (CurveEditor)
        /// in a window under it. Every change comes to the curves' `onEdit`, already applied.
        /// True on the frame after a change made in it, as a field's is. `view` is a CurveView,
        /// or `{ data, state }` for one of several views of the same curves.
        ///     CurveView falloff;   // a member: one channel, keys over 0 to 1
        ///     Label("Falloff");
        ///     CurveField(idManager.AllocateDynamicID("falloff"), falloff);
        bool        CurveField(ID id, CurveViewRef view, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline bool CurveField(       CurveViewRef view, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return CurveField(idManager.AllocateDynamicID(site), view, std::move(constraints)); }

        /// The curve editor a CurveField opens, as a control of its own: the channels and the
        /// selected key's time and value over the plot; the keys, their tangent handles and the
        /// grid on it; the presets and the wrap modes under it.
        void        CurveEditor(ID id, CurveViewRef view, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline void CurveEditor(       CurveViewRef view, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { CurveEditor(idManager.AllocateDynamicID(site), view, std::move(constraints)); }

        /// Series of values as lines, bars or areas over the x range (a histogram's channels),
        /// with a chip per series to show one on its own, the values under the pointer, and
        /// handles dragged along x under the plot. True on the frame after a handle moved in
        /// it. `view` is a PlotView, or `{ data, state }` for one of several views of a plot.
        ///
        ///     PlotView levels;   // a member
        ///     levels.series  = { PlotSeries{ .name = "Luma", .values = HistogramBins(lumas, 256) } };
        ///     levels.handles = { { "Black", 0.0f }, { "White", 1.0f } };
        ///     if (Plot(idManager.AllocateDynamicID("levels"), levels))
        ///         ApplyLevels(levels.handles[0].x, levels.handles[1].x);
        bool        Plot(ID id, PlotViewRef view, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline bool Plot(       PlotViewRef view, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Plot(idManager.AllocateDynamicID(site), view, std::move(constraints)); }

        /// A 3D view: the app's scene, drawn by `view.onRender` into an image the library keeps
        /// at the view's size, a camera the mouse moves round it, the move, rotate and scale
        /// gizmos over the selection, the tools down the left and the axes at the top right.
        /// True on the frame after a gizmo's drag changed the selection.
        ///
        ///     ViewportView scene;   // a member
        ///     scene.onRender = [this](const ViewportRenderContext& ctx) { DrawScene(ctx); };
        ///     scene.onClick  = [this](const Ray& ray, KeyModifier) { Pick(ray); };
        ///     if (Viewport(idManager.AllocateDynamicID("scene"), scene, LayoutOverride{}.FlexGrow(1)))
        ///         MoveSelected(scene.selection);
        bool        Viewport(ID id, ViewportView& view, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline bool Viewport(       ViewportView& view, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Viewport(idManager.AllocateDynamicID(site), view, std::move(constraints)); }

        ///@}

        /// @name Menus and message dialogs
        ///@{

        /// A menu: a trigger button (in a menu bar or on its own), or a submenu item inside
        /// another menu. True while it is open: emit its items then. EndMenu is called either way.
        /// `content` is the trigger's text with an optional icon before it.
        bool        BeginMenu(ID id, const GUIContent& content, StyleRef buttonStyle, StyleRef menuStyle, StyleRef itemStyle, LayoutOverride&& constraints = {});
        /// As above, in the theme's menu styles.
        inline bool BeginMenu(ID id, const GUIContent& content, LayoutOverride&& constraints = {}) { return BeginMenu(id, content, theme.controls->menuTrigger, theme.menuStyleRef, theme.menuItemRowStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginMenu(       const GUIContent& content, StyleRef buttonStyle, StyleRef menuStyle, StyleRef itemStyle, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginMenu(idManager.AllocateDynamicID(site), content, buttonStyle, menuStyle, itemStyle, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's menu styles.
        inline bool BeginMenu(       const GUIContent& content, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginMenu(idManager.AllocateDynamicID(site), content, theme.controls->menuTrigger, theme.menuStyleRef, theme.menuItemRowStyleRef, std::move(constraints)); }
        /// A menu opened from a dropdown: as BeginMenu, with an arrow after its text also in a
        /// menu bar or title bar, where it isn't one of the bar's menus (Left and Right don't
        /// go to it). For a picker with actions of its own, beside the bar's menus.
        bool        BeginDropdownMenu(ID id, const GUIContent& content, StyleRef buttonStyle, StyleRef menuStyle, StyleRef itemStyle, LayoutOverride&& constraints = {});
        /// As above, in the theme's menu-bar dropdown style (menu-bar-dropdown) and menu styles.
        inline bool BeginDropdownMenu(ID id, const GUIContent& content, LayoutOverride&& constraints = {}) { return BeginDropdownMenu(id, content, theme.menuBarDropdownStyleRef, theme.menuStyleRef, theme.menuItemRowStyleRef, std::move(constraints)); }
        /// A dropdown: a field showing options[selected] that opens the list of options under
        /// itself. Picking one (click, or arrows and Enter) sets `selected` and returns true on
        /// that frame; Escape or a click elsewhere closes the list unchanged. The open list
        /// starts on the current option. An out-of-range `selected` shows an empty field.
        bool        Dropdown(ID id, int& selected, std::span<const std::string_view> options, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's dropdown style.
        inline bool Dropdown(ID id, int& selected, std::span<const std::string_view> options, LayoutOverride&& constraints = {}) { return Dropdown(id, selected, options, theme.controls->menuTrigger, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Dropdown(       int& selected, std::span<const std::string_view> options, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Dropdown(idManager.AllocateDynamicID(site), selected, options, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's dropdown style.
        inline bool Dropdown(       int& selected, std::span<const std::string_view> options, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Dropdown(idManager.AllocateDynamicID(site), selected, options, theme.controls->menuTrigger, std::move(constraints)); }
        /// With the options written in place: Dropdown(quality, { "Low", "Medium", "High" }).
        inline bool Dropdown(ID id, int& selected, std::initializer_list<std::string_view> options, LayoutOverride&& constraints = {}) { return Dropdown(id, selected, std::span<const std::string_view>(options.begin(), options.size()), theme.controls->menuTrigger, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Dropdown(       int& selected, std::initializer_list<std::string_view> options, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Dropdown(idManager.AllocateDynamicID(site), selected, std::span<const std::string_view>(options.begin(), options.size()), theme.controls->menuTrigger, std::move(constraints)); }
        /// As above, in `style`.
        inline bool Dropdown(ID id, int& selected, std::initializer_list<std::string_view> options, StyleRef style, LayoutOverride&& constraints = {}) { return Dropdown(id, selected, std::span<const std::string_view>(options.begin(), options.size()), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in `style`.
        inline bool Dropdown(       int& selected, std::initializer_list<std::string_view> options, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Dropdown(idManager.AllocateDynamicID(site), selected, std::span<const std::string_view>(options.begin(), options.size()), style, std::move(constraints)); }
        /// A section's name between items, e.g. "View", lined up with the labels.
        void        MenuHeader(std::string_view text);
        /// A modal question with verb buttons, centered. Call it every frame while asking; it
        /// returns the index of the button chosen (once, on the frame after), else -1. Esc and
        /// the close button choose desc.cancelButton; Alt + a button's first letter chooses it.
        int         MessageDialog(ID id, const MessageDialogDesc& desc, StyleRef style);
        /// As above, in the theme's message box style.
        inline int  MessageDialog(ID id, const MessageDialogDesc& desc) { return MessageDialog(id, desc, theme.messageBoxStyleRef); }
        /// As above, with the call site as the ID.
        inline int  MessageDialog(       const MessageDialogDesc& desc, StyleRef style, std::source_location site = std::source_location::current()) { return MessageDialog(idManager.AllocateDynamicID(site), desc, style); }
        /// As above, with the call site as the ID, in the theme's message box style.
        inline int  MessageDialog(       const MessageDialogDesc& desc, std::source_location site = std::source_location::current()) { return MessageDialog(idManager.AllocateDynamicID(site), desc, theme.messageBoxStyleRef); }

        /// Shows a toast in the corner of the window that builds Toasts. Errors stay until
        /// dismissed; the rest go after about 6 s (not while the pointer is over the toasts, nor
        /// while a progress bar is short of 1).
        ToastID     ShowToast(ToastDesc desc);
        /// A shown toast's description, to change (its progress, its body); null once it's gone.
        /// A change outside a frame shows at the next one: call RequestRedraw after it.
        ToastDesc*  FindToast(ToastID toast);
        /// Takes a toast away, as its close button does.
        void        DismissToast(ToastID toast);
        /// The toasts, in the current window's bottom-right corner over what's built before;
        /// call it last in the window. The newest is nearest the corner; ones past the fourth
        /// fold into a "+N earlier" pill, which shows them all.
        void        Toasts();
        /// A banner across the top of a panel: the message (`message.icon`, else the
        /// severity's) on the severity's tint, then `actions`, right-aligned.
        void        Banner(ID id, Severity severity, const GUIContent& message, std::span<const BannerAction> actions = {},
                           LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline void Banner(Severity severity, const GUIContent& message, std::span<const BannerAction> actions = {},
                           LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
            { Banner(idManager.AllocateDynamicID(site), severity, message, actions, std::move(constraints)); }
        /// Whether the user asked to close a window flagged WindowConfirmClose (its close
        /// button, Alt+F4, the OS quitting) since last asked. The window stays until the app
        /// closes it, e.g. after asking with a MessageDialog.
        bool        CloseRequested(ID windowID);

        /// A filter field for a big menu, first in it: it takes the keyboard when the menu
        /// opens, and while it holds text the items (and headers and separators) that
        /// don't contain it are left out.
        void        MenuFilter();

        /// Optional icon, label, optional shortcut. The icon column is reserved if any sibling has an icon.
        bool        MenuItem(ID id, const GUIContent& content, std::string_view shortcut, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, without a shortcut, in the theme's item style.
        inline bool MenuItem(ID id, const GUIContent& content, std::function<void()> onClick = nullptr, LayoutOverride&& constraints = {}) { return MenuItem(id, content, std::string_view{}, std::move(onClick), theme.menuItemRowStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool MenuItem(       const GUIContent& content, std::function<void()> onClick = nullptr, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return MenuItem(idManager.AllocateDynamicID(site), content, std::string_view{}, std::move(onClick), theme.menuItemRowStyleRef, std::move(constraints)); }
        /// With a shortcut; onClick is required so MenuItem(text, nullptr) stays unambiguous.
        inline bool MenuItem(ID id, const GUIContent& content, std::string_view shortcut, std::function<void()> onClick, LayoutOverride&& constraints = {}) { return MenuItem(id, content, shortcut, std::move(onClick), theme.menuItemRowStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool MenuItem(       const GUIContent& content, std::string_view shortcut, std::function<void()> onClick, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return MenuItem(idManager.AllocateDynamicID(site), content, shortcut, std::move(onClick), theme.menuItemRowStyleRef, std::move(constraints)); }
        /// With a shortcut, the call site as the ID and `style`.
        inline bool MenuItem(       const GUIContent& content, std::string_view shortcut, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return MenuItem(idManager.AllocateDynamicID(site), content, shortcut, std::move(onClick), style, std::move(constraints)); }
        /// Without a shortcut, in `style`.
        inline bool MenuItem(ID id, const GUIContent& content, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {}) { return MenuItem(id, content, std::string_view{}, std::move(onClick), style, std::move(constraints)); }
        /// Without a shortcut, with the call site as the ID, in `style`.
        inline bool MenuItem(       const GUIContent& content, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return MenuItem(idManager.AllocateDynamicID(site), content, std::string_view{}, std::move(onClick), style, std::move(constraints)); }

        /// Menu item for a command: icon, label, shortcut and callback come from the command.
        bool MenuItem(CommandID command);
        /// An item that destroys something (Delete, Discard), in the error color.
        bool        DestructiveMenuItem(ID id, const GUIContent& content, std::string_view shortcut, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's item style.
        inline bool DestructiveMenuItem(ID id, const GUIContent& content, std::string_view shortcut, std::function<void()> onClick, LayoutOverride&& constraints = {}) { return DestructiveMenuItem(id, content, shortcut, std::move(onClick), theme.menuItemRowStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool DestructiveMenuItem(       const GUIContent& content, std::string_view shortcut, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return DestructiveMenuItem(idManager.AllocateDynamicID(site), content, shortcut, std::move(onClick), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's item style.
        inline bool DestructiveMenuItem(       const GUIContent& content, std::string_view shortcut, std::function<void()> onClick, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return DestructiveMenuItem(idManager.AllocateDynamicID(site), content, shortcut, std::move(onClick), theme.menuItemRowStyleRef, std::move(constraints)); }
        /// Without a shortcut, in `style`.
        inline bool DestructiveMenuItem(ID id, const GUIContent& content, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {}) { return DestructiveMenuItem(id, content, std::string_view{}, std::move(onClick), style, std::move(constraints)); }
        /// Without a shortcut, in the theme's item style.
        inline bool DestructiveMenuItem(ID id, const GUIContent& content, std::function<void()> onClick, LayoutOverride&& constraints = {}) { return DestructiveMenuItem(id, content, std::string_view{}, std::move(onClick), theme.menuItemRowStyleRef, std::move(constraints)); }
        /// Without a shortcut, with the call site as the ID, in `style`.
        inline bool DestructiveMenuItem(       const GUIContent& content, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return DestructiveMenuItem(idManager.AllocateDynamicID(site), content, std::string_view{}, std::move(onClick), style, std::move(constraints)); }
        /// Without a shortcut, with the call site as the ID, in the theme's item style.
        inline bool DestructiveMenuItem(       const GUIContent& content, std::function<void()> onClick, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return DestructiveMenuItem(idManager.AllocateDynamicID(site), content, std::string_view{}, std::move(onClick), theme.menuItemRowStyleRef, std::move(constraints)); }
        /// Closes BeginMenu; called whether or not it returned true.
        void EndMenu();

        /// Menu bar: place BeginMenu triggers inside. Left/Right move between triggers,
        /// Down enters the dropdown, Up at its first item returns to the trigger.
        bool        BeginMenuBar(ID id, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's menu bar style.
        inline bool BeginMenuBar(ID id, LayoutOverride&& constraints = {}) { return BeginMenuBar(id, theme.menuBarStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginMenuBar(       LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginMenuBar(idManager.AllocateDynamicID(site), theme.menuBarStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID, in `style`.
        inline bool BeginMenuBar(       StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginMenuBar(idManager.AllocateDynamicID(site), style, std::move(constraints)); }
        /// Closes BeginMenuBar.
        void EndMenuBar();

        ///@}

        /// @name Title bar, tooltips and context menus
        ///@{

        // ---- Title bar: a menu bar the window is dragged by ----
        // Whatever in it isn't a control is the caption: dragging it moves the window and a
        // double-click maximizes it. In a window with ElementFlags::WindowCustomTitleBar,
        // EndTitleBar adds the minimize, maximize / restore and close buttons.
        /// A menu bar the window is dragged by: what in it isn't a control is the caption
        /// (drag to move, double-click to maximize). In a window with
        /// ElementFlags::WindowCustomTitleBar, EndTitleBar adds the window buttons.
        bool        BeginTitleBar(ID id, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's title bar style.
        inline bool BeginTitleBar(ID id, LayoutOverride&& constraints = {}) { return BeginTitleBar(id, theme.titleBarStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginTitleBar(       LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginTitleBar(idManager.AllocateDynamicID(site), theme.titleBarStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID, in `style`.
        inline bool BeginTitleBar(       StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginTitleBar(idManager.AllocateDynamicID(site), style, std::move(constraints)); }
        /// Closes BeginTitleBar, adding the window buttons in a custom-title-bar window.
        void        EndTitleBar();

        /// What the OS should do with a screen point of a window with a custom title bar.
        WindowHitArea TitleBarHitTest(ID windowID, int2 screenPos) const;

        /// Divider inside a menu or context menu.
        void MenuSeparator();

        /// A text tooltip on targetID, shown when the pointer rests on it.
        void SetTooltip(ID targetID, std::string_view text);
        /// As above, with an icon before the text.
        void SetTooltip(ID targetID, IconID icon, std::string_view text);
        /// As above, on the control just drawn (its outer element, shown over all its parts).
        inline void SetTooltip(std::string_view text) { SetTooltip(elementStorage.GetLastItemID(), text); }
        /// As above, with an icon, on the control just drawn.
        inline void SetTooltip(IconID icon, std::string_view text) { SetTooltip(elementStorage.GetLastItemID(), icon, text); }
        /// As above, with the keyboard shortcut that does the same in a chip after the text.
        void SetTooltip(ID targetID, std::string_view text, std::string_view shortcut);
        /// As above, with an icon.
        void SetTooltip(ID targetID, IconID icon, std::string_view text, std::string_view shortcut);
        /// As above, for the last control.
        inline void SetTooltip(std::string_view text, std::string_view shortcut) { SetTooltip(elementStorage.GetLastItemID(), text, shortcut); }
        /// A property's help on targetID, in a larger tooltip: its title, description and footer.
        /// A label given help (Label, DragLabel) is underlined, dotted.
        void SetTooltip(ID targetID, const PropertyHelp& help);
        /// As above, for the last control.
        inline void SetTooltip(const PropertyHelp& help) { SetTooltip(elementStorage.GetLastItemID(), help); }
        /// Why a value isn't accepted, in a tooltip on the popup surface with an error border
        /// (and arrow). Goes with BeginInvalid, which gives the control its error border and halo.
        void SetErrorTooltip(ID targetID, std::string_view message);
        /// As above, for the last control.
        inline void SetErrorTooltip(std::string_view message) { SetErrorTooltip(elementStorage.GetLastItemID(), message); }
        /// A text tooltip that, while targetID is disabled, also says why, on a second, muted
        /// line. A disabled control shows its tooltip, though it takes no input.
        void SetDisabledTooltip(ID targetID, std::string_view text, std::string_view reason);
        /// As above, for the last control.
        inline void SetDisabledTooltip(std::string_view text, std::string_view reason) { SetDisabledTooltip(elementStorage.GetLastItemID(), text, reason); }

        /// A tooltip with any content on targetID: build it while this returns true.
        /// EndTooltip is called either way.
        bool BeginTooltip(ID targetID);
        /// As above, on the control just drawn.
        inline bool BeginTooltip() { return BeginTooltip(elementStorage.GetLastItemID()); }
        /// Closes BeginTooltip; called whether or not it returned true.
        void EndTooltip();

        /// Context menu: opens at the pointer on a right-click on the target element, or
        /// below it on Shift+F10 or the Menu key while it has the focus. A target that takes its parts'
        /// states (PropagatesDescendantState) opens for them too; when several targets match,
        /// the first BeginContextMenu of the frame wins.
        bool BeginContextMenu(ID targetID);
        /// As above, on the control just drawn.
        inline bool BeginContextMenu() { return BeginContextMenu(elementStorage.GetLastItemID()); }
        /// Closes BeginContextMenu; called whether or not it returned true.
        void EndContextMenu();
        /// Opens `targetID`'s context menu at a screen point, e.g. for something that isn't an
        /// element; BeginContextMenu(targetID) then builds it.
        void OpenContextMenu(ID targetID, int2 screenPos);
        /// Counts the context menus opened, a right click on a target whose menu is already
        /// open included. A control that builds its menu from what was under the pointer keeps
        /// the count it built it for, and works it out again when the count moves on.
        uint32_t    ContextMenuOpenings() const { return m_contextMenuOpenings; }

        ///@}

        /// @name Label, button and toggle groups
        ///@{

        /// Label group: Labels/DragLabels inside share one width, resizable by dragging
        /// any label's right edge. Widths in CSS pixels.
        bool        BeginLabelGroup(ID id, CssPx defaultWidth = 120, CssPx minWidth = 40, CssPx maxWidth = 500, bool resizable = true);
        /// As above, with the call site as the ID.
        inline bool BeginLabelGroup(CssPx defaultWidth = 120, CssPx minWidth = 40, CssPx maxWidth = 500, bool resizable = true, std::source_location site = std::source_location::current()) { return BeginLabelGroup(idManager.AllocateDynamicID(site), defaultWidth, minWidth, maxWidth, resizable); }
        /// Closes BeginLabelGroup.
        void        EndLabelGroup();

        /// Button / toggle group: Buttons / Field(bool) inside are restyled with
        /// .first-/.mid-/.last-* so they share borders. A single item keeps its plain style.
        bool        BeginButtonGroup(LayoutOverride&& constraints = {});
        /// As above, with the group's own ID.
        bool        BeginButtonGroup(ID id, LayoutOverride&& constraints = {});
        /// Closes BeginButtonGroup.
        void        EndButtonGroup();
        /// The same for Toggles and Field(bool).
        bool        BeginToggleGroup(LayoutOverride&& constraints = {});
        /// Closes BeginToggleGroup.
        void        EndToggleGroup();

        /// One of a few choices side by side, as a button group with the chosen segment
        /// selected: `selected` is its index in `options`. A click on another segment writes
        /// its index to `selected` (stable storage of the caller's). True on the frame after.
        bool        Segmented(ID id, int& selected, std::span<const std::string_view> options, LayoutOverride&& constraints = {});
        /// As above, for an enum whose values are the segments' indices.
        template<typename E> requires std::is_enum_v<E>
        bool        Segmented(ID id, E& selected, std::span<const std::string_view> options, LayoutOverride&& constraints = {})
        {
            return SegmentedImpl(id, int(selected), options, [&selected](int index) { selected = E(index); }, std::move(constraints));
        }
        /// As above, with the call site as the ID.
        template<typename T> requires (std::is_enum_v<T> || std::is_same_v<T, int>)
        bool        Segmented(T& selected, std::span<const std::string_view> options, LayoutOverride&& constraints = {},
                              std::source_location site = std::source_location::current())
        {
            return Segmented(idManager.AllocateDynamicID(site), selected, options, std::move(constraints));
        }

        ///@}
        /// @name Areas, caching and layout containers
        ///@{

        /// A container drawn in `style`, for grouping content; it scrolls when bounded and
        /// its style has overflow: auto.
        bool        BeginArea(ID id, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's area style.
        inline bool BeginArea(ID id,                 LayoutOverride&& constraints = {}) { return BeginArea(id, theme.collectionStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginArea(       StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginArea(idManager.AllocateDynamicID(site), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's area style.
        inline bool BeginArea(                       LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginArea(idManager.AllocateDynamicID(site), theme.collectionStyleRef, std::move(constraints)); }
        /// Closes BeginArea.
        void EndArea();

        /// A container (like BeginArea) whose drawing is kept: while nothing changed it
        /// returns false, skipping the content, and the kept drawing is shown. EndCached is
        /// called either way. `id` must be the same every frame (for example a static ID). The content
        /// is rebuilt when its size changes, when input reaches it, when `signature`
        /// changes, or after Invalidate(id); change `signature` when it shows data the
        /// cache can't see change.
        bool        BeginCached(ID id, StyleRef style, uint64_t signature = 0, LayoutOverride&& constraints = {});
        /// As above, in the theme's area style.
        inline bool BeginCached(ID id, uint64_t signature = 0, LayoutOverride&& constraints = {}) { return BeginCached(id, theme.collectionStyleRef, signature, std::move(constraints)); }
        /// Closes BeginCached; called whether or not it returned true.
        void        EndCached();
        /// Rebuilds id's cached scope, and those around it, next frame. Safe from event handlers.
        void        Invalidate(ID id);

        /// Enables the retained-render cache (on by default). When off, every scope rebuilds.
        void        SetDrawCacheEnabled(bool enabled) { if (m_uiCache) m_uiCache->SetDrawCacheEnabled(enabled); }

        /// Invalidates a docked panel's cached content by panel id. Safe from event handlers.
        void        InvalidatePanel(ID panelId);

        /// Undecorated flex containers; the Wrap variants wrap onto further lines/columns.
        bool        BeginHorizontal(ID id, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's plain style.
        inline bool BeginHorizontal(ID id,                 LayoutOverride&& constraints = {}) { return BeginHorizontal(id, theme.emptyHorzStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginHorizontal(       StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginHorizontal(idManager.AllocateDynamicID(site), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's plain style.
        inline bool BeginHorizontal(                       LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginHorizontal(idManager.AllocateDynamicID(site), theme.emptyHorzStyleRef, std::move(constraints)); }
        /// Closes BeginHorizontal.
        void EndHorizontal();

        /// A horizontal container whose children wrap onto further lines.
        bool        BeginHorizontalWrap(ID id, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's plain style.
        inline bool BeginHorizontalWrap(ID id,                 LayoutOverride&& constraints = {}) { return BeginHorizontalWrap(id, theme.emptyHorzWrapStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginHorizontalWrap(       StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginHorizontalWrap(idManager.AllocateDynamicID(site), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's plain style.
        inline bool BeginHorizontalWrap(                       LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginHorizontalWrap(idManager.AllocateDynamicID(site), theme.emptyHorzWrapStyleRef, std::move(constraints)); }
        /// Closes BeginHorizontalWrap.
        void EndHorizontalWrap();

        /// A vertical container.
        bool        BeginVertical(ID id, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's plain style.
        inline bool BeginVertical(ID id,                 LayoutOverride&& constraints = {}) { return BeginVertical(id, theme.emptyVertStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginVertical(       StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginVertical(idManager.AllocateDynamicID(site), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's plain style.
        inline bool BeginVertical(                       LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginVertical(idManager.AllocateDynamicID(site), theme.emptyVertStyleRef, std::move(constraints)); }
        /// Closes BeginVertical.
        void EndVertical();

        /// A vertical container whose children wrap onto further columns.
        bool        BeginVerticalWrap(ID id, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's plain style.
        inline bool BeginVerticalWrap(ID id,                 LayoutOverride&& constraints = {}) { return BeginVerticalWrap(id, theme.emptyVertWrapStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginVerticalWrap(       StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginVerticalWrap(idManager.AllocateDynamicID(site), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's plain style.
        inline bool BeginVerticalWrap(                       LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginVerticalWrap(idManager.AllocateDynamicID(site), theme.emptyVertWrapStyleRef, std::move(constraints)); }
        /// Closes BeginVerticalWrap.
        void EndVerticalWrap();

        /// Toolbar scope: a wrap container that swaps theme.controls to the toolbar styles,
        /// so default-style widgets inside use their toolbar variants.
        bool BeginToolbar(bool horizontal = true);
        /// Closes BeginToolbar.
        void EndToolbar();

        ///@}

        /// @name Scrollbars
        ///@{

        // ---- Scrollbars ----
        // Call from INSIDE the scrollable container `containerID`: the bar overlays
        // its border box, unaffected by its scroll offset. Paints nothing without
        // overflow, so it can always be emitted.
        /// A vertical scrollbar for containerID, called from inside it: it overlays the
        /// container's border box and draws nothing without overflow.
        void VerticalScrollbar  (ID scrollBarID, ID containerID);
        /// As above, with an ID derived from the container's.
        void VerticalScrollbar  (ID containerID) { (void)idManager.PushParent(containerID); const ID barID = idManager.AllocateDynamicID("vertical_scrollbar"); (void)idManager.PopParent(); VerticalScrollbar(barID, containerID); }
        /// As VerticalScrollbar, horizontal.
        void HorizontalScrollbar(ID scrollBarID, ID containerID);
        /// As above, with an ID derived from the container's.
        void HorizontalScrollbar(ID containerID) { (void)idManager.PushParent(containerID); const ID barID = idManager.AllocateDynamicID("horizontal_scrollbar"); (void)idManager.PopParent(); HorizontalScrollbar(barID, containerID); }

        /// Both bars plus a corner cap; each hides itself without overflow. `lastInnerSize`
        /// (the container's last-frame inner size) trims the bars around the cap.
        void ScrollbarOverlay(ID containerID,
                              int2 lastInnerSize = int2{0, 0},
                              ID vertScrollBarID = ID::Invalid(),
                              ID horzScrollBarID = ID::Invalid(),
                              bool emitVert = true,
                              bool emitHorz = true);

        ///@}

        /// @name Reorderable groups
        ///@{

        // ---- Reorderable Group: drag-to-reorder container ----
        // onReorder(fromIndex, toIndex) fires on drop. isWrapped allows multi-line layout.
        // onDragOut(index, screenPos): an item was released outside the group.
        // dragVisualizer(index, screenPos): each frame while dragging outside the group,
        // typically to draw a ghost window; suppresses the in-place cross-axis offset.
        /// A container of BeginReorderableItem scopes the user reorders by dragging.
        /// onReorder(from, to) runs on drop; isWrapped lets items wrap onto more lines.
        bool        BeginReorderableGroup(ID id, ReorderDirection direction, bool isWrapped, std::function<void(int fromIndex, int toIndex)> onReorder, StyleRef style, LayoutOverride&& constraints = {}, std::function<void(int, tachyon::int2)> onDragOut = nullptr, std::function<void(int, tachyon::int2)> dragVisualizer = nullptr);
        /// As above, not wrapped.
        inline bool BeginReorderableGroup(ID id, ReorderDirection direction, std::function<void(int fromIndex, int toIndex)> onReorder, StyleRef style, LayoutOverride&& constraints = {})
        { return BeginReorderableGroup(id, direction, false, std::move(onReorder), style, std::move(constraints)); }
        /// As above, not wrapped, in the theme's style for the direction.
        inline bool BeginReorderableGroup(ID id, ReorderDirection direction, std::function<void(int fromIndex, int toIndex)> onReorder, LayoutOverride&& constraints = {})
        { return BeginReorderableGroup(id, direction, false, std::move(onReorder), ReorderableGroupStyle(direction, false), std::move(constraints)); }
        /// As above, in the theme's style for the direction and wrapping.
        inline bool BeginReorderableGroup(ID id, ReorderDirection direction, bool isWrapped, std::function<void(int fromIndex, int toIndex)> onReorder, LayoutOverride&& constraints = {})
        { return BeginReorderableGroup(id, direction, isWrapped, std::move(onReorder), ReorderableGroupStyle(direction, isWrapped), std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginReorderableGroup(ReorderDirection direction, bool isWrapped, std::function<void(int fromIndex, int toIndex)> onReorder, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return BeginReorderableGroup(idManager.AllocateDynamicID(site), direction, isWrapped, std::move(onReorder), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's style for the direction and wrapping.
        inline bool BeginReorderableGroup(ReorderDirection direction, bool isWrapped, std::function<void(int fromIndex, int toIndex)> onReorder, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return BeginReorderableGroup(idManager.AllocateDynamicID(site), direction, isWrapped, std::move(onReorder), ReorderableGroupStyle(direction, isWrapped), std::move(constraints)); }
        /// As above, not wrapped, with the call site as the ID.
        inline bool BeginReorderableGroup(ReorderDirection direction, std::function<void(int fromIndex, int toIndex)> onReorder, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return BeginReorderableGroup(idManager.AllocateDynamicID(site), direction, false, std::move(onReorder), style, std::move(constraints)); }
        /// As above, not wrapped, with the call site as the ID, in the theme's style for the direction.
        inline bool BeginReorderableGroup(ReorderDirection direction, std::function<void(int fromIndex, int toIndex)> onReorder, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { return BeginReorderableGroup(idManager.AllocateDynamicID(site), direction, false, std::move(onReorder), ReorderableGroupStyle(direction, false), std::move(constraints)); }
        /// The theme's reorderable group style for a direction and wrapping.
        StyleRef ReorderableGroupStyle(ReorderDirection direction, bool isWrapped) const
        {
            if (isWrapped)
                return direction == ReorderDirection::Horizontal ? theme.horzReorderableGroupWrapStyleRef : theme.vertReorderableGroupWrapStyleRef;
            return direction == ReorderDirection::Horizontal ? theme.horzReorderableGroupStyleRef : theme.vertReorderableGroupStyleRef;
        }
        /// Closes BeginReorderableGroup.
        void EndReorderableGroup();

        /// One draggable item of a reorderable group; any content goes inside.
        bool        BeginReorderableItem(ID id, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's item style.
        inline bool BeginReorderableItem(ID id, LayoutOverride&& constraints = {}) { return BeginReorderableItem(id, theme.reorderableItemStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginReorderableItem(StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginReorderableItem(idManager.AllocateDynamicID(site), style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's item style.
        inline bool BeginReorderableItem(LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginReorderableItem(idManager.AllocateDynamicID(site), theme.reorderableItemStyleRef, std::move(constraints)); }
        /// Closes BeginReorderableItem.
        void EndReorderableItem();

        /// Non-interactive drag handle for use inside BeginReorderableItem; clicks reach the item.
        void EmitDragHandle();

        ///@}

        /// @name List and tree views
        ///@{

        // ---- ListView: scrollable list with selectable items ----
        /// Opens a list view of ListItems. selectedIndex (optional) holds the selection, which a
        /// click or Up / Down changes; itemCount bounds the keys. dragDrop (optional) lets items be dragged.
        bool        BeginListView(ID id, int* selectedIndex, int itemCount, ItemDragDropConfig* dragDrop, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, without drag and drop.
        inline bool BeginListView(ID id, int* selectedIndex, int itemCount, StyleRef style, LayoutOverride&& constraints = {}) { return BeginListView(id, selectedIndex, itemCount, nullptr, style, std::move(constraints)); }
        /// As above, without drag and drop, in the theme's list style.
        inline bool BeginListView(ID id, int* selectedIndex, int itemCount, LayoutOverride&& constraints = {}) { return BeginListView(id, selectedIndex, itemCount, nullptr, theme.listViewStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginListView(       int* selectedIndex, int itemCount, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginListView(idManager.AllocateDynamicID(site), selectedIndex, itemCount, nullptr, theme.listViewStyleRef, std::move(constraints)); }
        /// As above, with drag and drop, in the theme's list style.
        inline bool BeginListView(ID id, int* selectedIndex, int itemCount, ItemDragDropConfig* dragDrop, LayoutOverride&& constraints = {}) { return BeginListView(id, selectedIndex, itemCount, dragDrop, theme.listViewStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginListView(       int* selectedIndex, int itemCount, ItemDragDropConfig* dragDrop, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginListView(idManager.AllocateDynamicID(site), selectedIndex, itemCount, dragDrop, theme.listViewStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID, in `style`.
        inline bool BeginListView(       int* selectedIndex, int itemCount, ItemDragDropConfig* dragDrop, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginListView(idManager.AllocateDynamicID(site), selectedIndex, itemCount, dragDrop, style, std::move(constraints)); }
        /// As above, without drag and drop, with the call site as the ID, in `style`.
        inline bool BeginListView(       int* selectedIndex, int itemCount, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginListView(idManager.AllocateDynamicID(site), selectedIndex, itemCount, nullptr, style, std::move(constraints)); }
        /// Closes BeginListView.
        void EndListView();

        /// A list item's index by ID, for end-of-frame handlers; -1 if unknown. Filled only for
        /// lists with drag and drop.
        int FindListItemIndex(tachyon::ID id) const;

        /// One item of a list view, drawn selected when it is the selected index. True when clicked.
        bool        ListItem(ID id, const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's item style.
        inline bool ListItem(ID id, const GUIContent& content, LayoutOverride&& constraints = {}) { return ListItem(id, content, theme.listItemStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool ListItem(       const GUIContent& content, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return ListItem(idManager.AllocateDynamicID(site), content, theme.listItemStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID, in `style`.
        inline bool ListItem(       const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return ListItem(idManager.AllocateDynamicID(site), content, style, std::move(constraints)); }


        /// Recomputes skipCount / ancestorLineMask / isLastSibling from row depths.
        /// Call after any structural change. O(n^2) worst case.
        static void RebuildTreeViewIndex(std::vector<TreeViewRow>& rows);

        /// Writes the flat indices of the rows shown to visibleIdx: those under no closed
        /// branch, the open ones being in `openRows` (by TreeViewRowKey).
        static void WalkTreeViewVisibility(const std::vector<TreeViewRow>& rows,
                                           const std::unordered_set<ID>& openRows,
                                           std::vector<int>& visibleIdx);
        /// As above, for a tree drawn by a table with `state`, open as its openRows says: when
        /// rows were opened or closed, its selection stays on the same rows (row IDs are
        /// visible positions). For a tree built on VirtualTable directly; VirtualTreeView does
        /// this itself.
        static void WalkTreeViewVisibility(const std::vector<TreeViewRow>& rows,
                                           std::vector<int>& visibleIdx, TableState& state);
        /// The TreeCell open state of flat row `flat` in the view with `state`: its key in
        /// state.openRows, or nothing for a row without children.
        static TreeOpenRef TreeViewOpenRef(const std::vector<TreeViewRow>& rows, size_t flat, TableState& state)
        {
            const TreeViewRow& row = rows[flat];
            return row.HasChildren() ? TreeOpenRef{ .set = &state.openRows, .key = TreeViewRowKey(row, flat) } : TreeOpenRef{};
        }

        /// Single-column virtualized tree view (a VirtualTable with one TreeCell column).
        /// A non-empty header shows the header row.
        void VirtualTreeView(ID id,
                             std::vector<TreeViewRow>& rows,
                             std::vector<int>& visibleIdx,
                             TableState& state,
                             StyleRef style = {},
                             LayoutOverride&& constraints = {},
                             std::string_view header = {});
        /// As above, with the call site as the ID.
        inline void VirtualTreeView(std::vector<TreeViewRow>& rows, std::vector<int>& visibleIdx, TableState& state,
                                    StyleRef style = {}, LayoutOverride&& constraints = {}, std::string_view header = {},
                                    std::source_location site = std::source_location::current())
            { VirtualTreeView(idManager.AllocateDynamicID(site), rows, visibleIdx, state, style, std::move(constraints), header); }

        /// The tree row a drag is over (drives the drop indicator), or Invalid.
        ID TreeDropTargetRow() const { return m_treeDropState.targetRowID; }

        /// Whether files or text from another application are dragged over one of the app's
        /// windows. What's dragged is known only once it's dropped.
        bool IsFileDragging() const { return inputManager && inputManager->GetFileDrag() != nullptr; }
        /// The element that takes that drag where it is now: the first from the one under the
        /// pointer up whose handler returned true to EventType::FileDragOver. Invalid when none does.
        /// Draw it as the drop target.
        ID FileDragTargetID() const { return m_fileDragTargetID; }
        /// Gets the drops no element took (none returned true to EventType::FileDrop): the
        /// application's own, such as opening the files.
        void SetFileDropHandler(std::function<void(const FileDrop&)> handler) { m_fileDropHandler = std::move(handler); }

        /// The element that takes the drag under the pointer, wherever the drag came from: files
        /// from another application (FileDragTargetID), else a drag started in this one (the
        /// element whose handler returned true to EventType::DragEnter). Invalid when none does.
        /// A control that takes both draws itself as the drop target while this is its ID.
        ID DropTargetID() const
        {
            return m_fileDragTargetID != ID::Invalid() ? m_fileDragTargetID : guiStateManager.Drag().GetTakerID();
        }
        /// The window a drag's ghost goes in, by the pointer (see BeginCursorGhostWindow). One
        /// drag at a time, so every kind of drag shares it.
        ID DragGhostWindowID() const { return tabDragGhostWindowID; }
        /// A ghost for a drag of a picture: `image` fitted into 64 x 64 CSS px by the pointer,
        /// keeping its shape. For MakeDragSourceHandler's `ghost`.
        DragVisualizer ImageDragGhost(ImageIndex image, uint2 size);

        /// Items emitted in between render as selected.
        bool BeginSelected() { guiStateManager.Construction().PushSelected(); return true; }
        /// Closes BeginSelected.
        void EndSelected()   { guiStateManager.Construction().PopSelected(); }
        /// Controls emitted in between are disabled: drawn dimmed, and they take no input.
        bool BeginDisabled() { guiStateManager.Construction().PushDisabled(); return true; }
        /// Closes BeginDisabled.
        void EndDisabled()   { guiStateManager.Construction().PopDisabled(); }
        /// Controls emitted in between show that their value isn't accepted: the theme's error
        /// border (--error) and halo (--invalid-halo) over whatever state they're in. The halo
        /// grows in over 150 ms.
        bool BeginInvalid() { guiStateManager.Construction().PushInvalid(); return true; }
        /// Closes BeginInvalid.
        void EndInvalid()   { guiStateManager.Construction().PopInvalid(); }
        /// The controls until EndShownState look hovered, pressed (Active) or focused as
        /// `states` say, whatever the pointer and keyboard do: a control's states side by
        /// side, for a preview or a screenshot. A focus ring also needs the focus visible.
        bool BeginShownState(ElementState states) { guiStateManager.Construction().PushShownState(states); return true; }
        /// Closes BeginShownState.
        void EndShownState() { guiStateManager.Construction().PopShownState(); }
        /// Whether `element` draws its focus ring (:focus-visible): it's focused and focus came
        /// from the keyboard, or it's shown focused (BeginShownState).
        bool ShowsFocusRing(const tachyon::Element& element) const
        {
            if ((element.state & ElementState::Focused) == ElementState::None)
                return false;
            return (element.flags & ElementFlags::ShownFocused) != ElementFlags::None
                || guiStateManager.Interaction().IsFocusVisible();
        }

        ///@}

        /// @name Grid views
        ///@{

        // ---- GridView: 2D icon grid (like file explorer) ----
        /// Opens a grid view of GridViewItems. selectedIndex (optional) holds a single selection,
        /// multiSelect (optional) a multi-selection; dragDrop (optional) lets items be dragged.
        /// Arrow keys move the selection.
        bool        BeginGridView(ID id, int* selectedIndex, StyleRef style, MultiSelectState* multiSelect = nullptr, ItemDragDropConfig* dragDrop = nullptr, LayoutOverride&& constraints = {});
        /// As above, in the theme's grid style.
        inline bool BeginGridView(ID id, int* selectedIndex = nullptr, MultiSelectState* multiSelect = nullptr, ItemDragDropConfig* dragDrop = nullptr, LayoutOverride&& constraints = {}) { return BeginGridView(id, selectedIndex, theme.gridViewStyleRef, multiSelect, dragDrop, std::move(constraints)); }
        /// As above, with the call site as the ID, in `style`.
        inline bool BeginGridView(int* selectedIndex, StyleRef style, MultiSelectState* multiSelect = nullptr, ItemDragDropConfig* dragDrop = nullptr, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginGridView(idManager.AllocateDynamicID(site), selectedIndex, style, multiSelect, dragDrop, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's grid style.
        inline bool BeginGridView(int* selectedIndex, MultiSelectState* multiSelect = nullptr, ItemDragDropConfig* dragDrop = nullptr, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginGridView(idManager.AllocateDynamicID(site), selectedIndex, theme.gridViewStyleRef, multiSelect, dragDrop, std::move(constraints)); }
        /// Closes BeginGridView.
        void EndGridView();

        /// renameBuffer (optional) enables in-place rename: F2, Ctrl+Shift+Click or a slow
        /// re-click opens an editor. Enter commits; Escape or focus loss cancels.
        bool        GridViewItem(ID id, const GUIContent& content,
                                 tachyon::ElementState extraState = tachyon::ElementState::None,
                                 std::string* renameBuffer = nullptr,
                                 StyleRef itemStyle = {},
                                 LayoutOverride&& constraints = {});
        /// As above, without rename.
        inline bool GridViewItem(ID id, const GUIContent& content, LayoutOverride&& constraints)
            { return GridViewItem(id, content, tachyon::ElementState::None, nullptr, {}, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool GridViewItem(const GUIContent& content, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
            { return GridViewItem(idManager.AllocateDynamicID(site), content, tachyon::ElementState::None, nullptr, {}, std::move(constraints)); }
        /// Without rename, in `style`.
        inline bool GridViewItem(ID id, const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {})
            { return GridViewItem(id, content, tachyon::ElementState::None, nullptr, style, std::move(constraints)); }
        /// Without rename, with the call site as the ID, in `style`.
        inline bool GridViewItem(const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
            { return GridViewItem(idManager.AllocateDynamicID(site), content, tachyon::ElementState::None, nullptr, style, std::move(constraints)); }

        /// Whether an inline rename editor (a grid item's, a tree row's) is open; an app that
        /// sorts by name re-sorts once it closes.
        bool IsRenaming() const { return m_renameSub && m_renameSub->isActive; }


        /// generateItem(index, itemID) must emit exactly one cell, typically GridViewItem(itemID, ...).
        /// itemID is a stable ranged sub-ID (index = id.value.subRangeParts.index), used for
        /// selection and drag payloads. Cells are cellSize, with a 4px gap between columns.
        void VirtualGridView(ID id, GridViewVirtualState& vstate,
                             int itemCount, int2 cellSize,
                             const std::function<void(int index, ID itemID)>& generateItem,
                             int* selectedIndex = nullptr,
                             MultiSelectState* multiSelect = nullptr,
                             ItemDragDropConfig* dragDrop = nullptr,
                             StyleRef scrollStyle = {},
                             StyleRef rowStyle = {},
                             LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline void VirtualGridView(GridViewVirtualState& vstate, int itemCount, int2 cellSize,
                                    const std::function<void(int index, ID itemID)>& generateItem,
                                    int* selectedIndex = nullptr, MultiSelectState* multiSelect = nullptr,
                                    ItemDragDropConfig* dragDrop = nullptr, StyleRef scrollStyle = {}, StyleRef rowStyle = {},
                                    LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
            { VirtualGridView(idManager.AllocateDynamicID(site), vstate, itemCount, cellSize, generateItem, selectedIndex, multiSelect, dragDrop, scrollStyle, rowStyle, std::move(constraints)); }

        ///@}

        /// @name Tables
        ///@{

        // ---- Table: row x column data grid ----
        /// Opens a table. Columns are described each frame; widths, selection and sort state
        /// live in the caller's TableState. Rows are BeginRow / EndRow with Cell(text) or
        /// Cell(emit); EndTable builds them as a VirtualTable. `columns` must stay valid until
        /// EndTable.
        bool  BeginTable(ID id, VirtualTableColumn* columns, size_t columnCount,
                         TableState& state, StyleRef style,
                         LayoutOverride&& constraints = {});
        /// As above, in the theme's table style.
        inline bool BeginTable(ID id, VirtualTableColumn* columns, size_t columnCount,
                               TableState& state, LayoutOverride&& constraints = {})
            { return BeginTable(id, columns, columnCount, state, theme.tableStyleRef, std::move(constraints)); }
        /// As above, for a C array of columns.
        template <size_t N>
        inline bool BeginTable(ID id, VirtualTableColumn (&columns)[N], TableState& state,
                               StyleRef style, LayoutOverride&& constraints = {})
            { return BeginTable(id, columns, N, state, style, std::move(constraints)); }
        /// As above, for a C array of columns, in the theme's table style.
        template <size_t N>
        inline bool BeginTable(ID id, VirtualTableColumn (&columns)[N], TableState& state,
                               LayoutOverride&& constraints = {})
            { return BeginTable(id, columns, N, state, theme.tableStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginTable(VirtualTableColumn* columns, size_t columnCount, TableState& state, StyleRef style,
                               LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
            { return BeginTable(idManager.AllocateDynamicID(site), columns, columnCount, state, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's table style.
        inline bool BeginTable(VirtualTableColumn* columns, size_t columnCount, TableState& state,
                               LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
            { return BeginTable(idManager.AllocateDynamicID(site), columns, columnCount, state, theme.tableStyleRef, std::move(constraints)); }
        /// As above, for a C array of columns, with the call site as the ID.
        template <size_t N>
        inline bool BeginTable(VirtualTableColumn (&columns)[N], TableState& state, StyleRef style,
                               LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
            { return BeginTable(idManager.AllocateDynamicID(site), columns, N, state, style, std::move(constraints)); }
        /// As above, for a C array of columns, with the call site as the ID, in the theme's table style.
        template <size_t N>
        inline bool BeginTable(VirtualTableColumn (&columns)[N], TableState& state,
                               LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
            { return BeginTable(idManager.AllocateDynamicID(site), columns, N, state, theme.tableStyleRef, std::move(constraints)); }
        /// Builds the recorded rows as a VirtualTable.
        void EndTable();

        /// Starts a row; its Cells fill the columns in order.
        bool BeginRow();
        /// Ends the row.
        void EndRow();

        /// Cells auto-advance to the next column.
        void Cell(std::string_view text);

        /// Custom-content cell: `emit` runs inside the cell during EndTable, so its
        /// captures must live until then.
        void Cell(std::function<void()> emit);

        /// Tree-style first column: [indent][arrow or spacer][optional icon][text].
        ///
        ///   depth              horizontal indent (pixels = depth * theme.treeTableIndent).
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
        void TreeCell(std::string_view text, int depth, TreeOpenRef isOpen,
                      IconID icon = IconID::Invalid,
                      uint32_t ancestorLineMask = 0,
                      bool isLastSibling = true,
                      std::string* renameBuffer = nullptr,
                      bool reserveExpander = true);
        /// As above, the open state a bool of yours; null for leaves.
        inline void TreeCell(std::string_view text, int depth, bool* isOpen,
                             IconID icon = IconID::Invalid,
                             uint32_t ancestorLineMask = 0,
                             bool isLastSibling = true,
                             std::string* renameBuffer = nullptr,
                             bool reserveExpander = true)
            { TreeCell(text, depth, TreeOpenRef{ .flag = isOpen }, icon, ancestorLineMask, isLastSibling, renameBuffer, reserveExpander); }

        /// Virtual-scrolled table: emits only the visible rows, under one ranged ID.
        /// Frozen columns get their own body section (left / mid / right), scroll-synced.
        ///
        ///   columns       : each carries its own generateCell(rowIndex), so reordering
        ///                   the array reorders headers and cells together. A C array
        ///                   converts to the span.
        ///   rowHeight     : row-height floor; 0 uses the style's natural row height.
        /// Headers, cell style and separators are TableState options.
        void VirtualTable(ID id, TableState& state,
                          std::span<VirtualTableColumn> columns,
                          int totalRowCount,
                          CssPx rowHeight = 0,
                          StyleRef style = {},
                          LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline void VirtualTable(TableState& state, std::span<VirtualTableColumn> columns, int totalRowCount,
                                 CssPx rowHeight = 0, StyleRef style = {}, LayoutOverride&& constraints = {},
                                 std::source_location site = std::source_location::current())
            { VirtualTable(idManager.AllocateDynamicID(site), state, columns, totalRowCount, rowHeight, style, std::move(constraints)); }

        ///@}

        /// @name Breadcrumb
        ///@{

        // ---- Breadcrumb ----
        /// A path such as Graphs > Terrain material: segments separated by chevrons, the last
        /// one current. Clicking another segment calls onSelect(index) and returns true.
        bool        Breadcrumb(ID id, std::span<const std::string> segments, std::function<void(int)> onSelect, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's breadcrumb style.
        inline bool Breadcrumb(ID id, std::span<const std::string> segments, std::function<void(int)> onSelect, LayoutOverride&& constraints = {}) { return Breadcrumb(id, segments, std::move(onSelect), theme.breadcrumbStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Breadcrumb(       std::span<const std::string> segments, std::function<void(int)> onSelect, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Breadcrumb(idManager.AllocateDynamicID(site), segments, std::move(onSelect), theme.breadcrumbStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID, in `style`.
        inline bool Breadcrumb(       std::span<const std::string> segments, std::function<void(int)> onSelect, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Breadcrumb(idManager.AllocateDynamicID(site), segments, std::move(onSelect), style, std::move(constraints)); }

        ///@}

        /// @name Status bar
        ///@{

        // ---- Status bar ----
        /// A strip of short status texts, usually along a window's bottom edge. Give one
        /// StatusText FlexGrow(1) to push the texts after it to the right.
        bool        BeginStatusBar(ID id, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's status bar style.
        inline bool BeginStatusBar(ID id, LayoutOverride&& constraints = {}) { return BeginStatusBar(id, theme.statusBarStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginStatusBar(       LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginStatusBar(idManager.AllocateDynamicID(site), theme.statusBarStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID, in `style`.
        inline bool BeginStatusBar(       StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return BeginStatusBar(idManager.AllocateDynamicID(site), style, std::move(constraints)); }
        /// Closes BeginStatusBar.
        void        EndStatusBar();
        /// A text in the status bar.
        void        StatusText(ID id, std::string_view text, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's status text style.
        inline void StatusText(ID id, std::string_view text, LayoutOverride&& constraints = {}) { StatusText(id, text, theme.statusTextStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void StatusText(       std::string_view text, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { StatusText(idManager.AllocateDynamicID(site), text, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's status text style.
        inline void StatusText(       std::string_view text, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { StatusText(idManager.AllocateDynamicID(site), text, theme.statusTextStyleRef, std::move(constraints)); }

        ///@}

        /// @name Command search
        ///@{

        // ---- Command search ----
        /// Finds and runs commandManager's commands: focused, it lists those whose description
        /// contains the query; Up / Down move through them, Enter or a click runs one, Escape
        /// leaves. `state` must outlive the frame. True when a command ran since the last call.
        bool        CommandSearch(ID id, CommandSearchState& state, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's command search style.
        inline bool CommandSearch(ID id, CommandSearchState& state, LayoutOverride&& constraints = {}) { return CommandSearch(id, state, theme.commandSearchStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool CommandSearch(       CommandSearchState& state, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return CommandSearch(idManager.AllocateDynamicID(site), state, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's command search style.
        inline bool CommandSearch(       CommandSearchState& state, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return CommandSearch(idManager.AllocateDynamicID(site), state, theme.commandSearchStyleRef, std::move(constraints)); }
        /// Puts the keyboard in the search next frame; bind it to a command such as Ctrl+K.
        static void FocusCommandSearch(CommandSearchState& state) { state.focusRequested = true; }

        ///@}

        /// @name Node view
        ///@{

        // ---- Node view: self-contained graph editor ----
        // All state lives in the graph and its view state, so several views can coexist,
        // of one graph too (a NodeViewState each).
        /// Builds `view` (canvas, nodes, wires and overlays) in the current container: a NodeView,
        /// or `{ graph, state }` for one of several views of a graph.
        void RenderNodeView(NodeViewRef view);

        /// Text property body aligned by the row's sockets: left => left, right => right,
        /// both => centre. Call inside NodeProperty::renderBody.
        void NodeText(std::string_view text);

        ///@}

        /// @name Tabs
        ///@{

        // ---- TabBar: reorderable tabs ----
        /// Opens a tab bar of Tabs. selectedIndex holds the selected tab; onReorder(from, to)
        /// runs on a drop, onClose(index) closes a tab (none when null); onDragOut and
        /// dragVisualizer as for BeginReorderableGroup. `layout` says what happens to tabs that
        /// don't fit on one row (TabBarLayout); the bar's context menu changes it. Null keeps it
        /// with the bar, by its ID. `options`: the close item's label, the "+N" list, the
        /// layout menu.
        bool BeginTabBar(ID id, int* selectedIndex,
                         std::function<void(int, int)> onReorder,
                         std::function<void(int)> onClose = nullptr,
                         std::function<void(int, tachyon::int2)> onDragOut = nullptr,
                         std::function<void(int, tachyon::int2)> dragVisualizer = nullptr,
                         StyleRef style = {},
                         LayoutOverride&& constraints = {},
                         TabBarLayout* layout = nullptr,
                         const TabBarOptions& options = {});
        /// As above, with the call site as the ID.
        inline bool BeginTabBar(int* selectedIndex,
                                std::function<void(int, int)> onReorder,
                                std::function<void(int)> onClose = nullptr,
                                std::function<void(int, tachyon::int2)> onDragOut = nullptr,
                                std::function<void(int, tachyon::int2)> dragVisualizer = nullptr,
                                StyleRef style = {},
                                LayoutOverride&& constraints = {}, TabBarLayout* layout = nullptr,
                                std::source_location site = std::source_location::current())
            { return BeginTabBar(idManager.AllocateDynamicID(site), selectedIndex, std::move(onReorder), std::move(onClose), std::move(onDragOut), std::move(dragVisualizer), style, std::move(constraints), layout); }
        /// Closes BeginTabBar.
        void EndTabBar();

        /// One tab of the tab bar; a click selects it. True when clicked.
        bool        Tab(ID id, const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {});
        /// A tab with more in it: its icon and text in `contentStyle` (the theme's when invalid),
        /// then whatever is added up to EndTab, which every BeginTab needs. False when the tab
        /// doesn't fit the bar (it's listed by "+N"): add nothing to it then.
        bool BeginTab(ID id, const GUIContent& content, StyleRef style, StyleRef contentStyle,
                      LayoutOverride&& constraints = {});
        /// Closes BeginTab.
        void EndTab();
        /// As above, in the theme's tab style.
        inline bool Tab(ID id, const GUIContent& content, LayoutOverride&& constraints = {}) { return Tab(id, content, theme.tabStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Tab(       const GUIContent& content, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Tab(idManager.AllocateDynamicID(site), content, theme.tabStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID, in `style`.
        inline bool Tab(       const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Tab(idManager.AllocateDynamicID(site), content, style, std::move(constraints)); }

        ///@}

        /// @name Docking
        ///@{

        // ---- DockingContainer ----
        /// Builds `layout`'s docked panels (each one's onPanelGUI) in a container, enabling the
        /// visible panels first. Then call EmitFloatingDockWindows.
        bool BeginDockingContainer(ID id, DockingLayout* layout, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's dock style.
        inline bool BeginDockingContainer(ID id, DockingLayout* layout, LayoutOverride&& constraints = {})
            { return BeginDockingContainer(id, layout, theme.dockContainerStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool BeginDockingContainer(DockingLayout* layout, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
            { return BeginDockingContainer(idManager.AllocateDynamicID(site), layout, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's dock style.
        inline bool BeginDockingContainer(DockingLayout* layout, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
            { return BeginDockingContainer(idManager.AllocateDynamicID(site), layout, theme.dockContainerStyleRef, std::move(constraints)); }
        /// Closes BeginDockingContainer.
        void EndDockingContainer();

        /// The document bar of `set`, under the title bar, and below it the active document's
        /// panels, filling the rest of the window's column. Each tab is in its document type's
        /// colors; a click shows that document, its close button (or Ctrl+W) asks
        /// DocumentSet::onClose and closes it on the next frame. Then call EmitFloatingDockWindows.
        void Documents(ID id, DocumentSet& set, LayoutOverride&& constraints = {});
        /// The document bar of `set` alone: its tabs, "+", "N open" and the line in the active
        /// document's color. With DocumentPanels, the two parts of Documents placed apart (the
        /// bar in the title bar, say); call it first, once a frame. In
        /// theme.titleBarDocumentsStyleRef, which fits it in a title bar, it leaves its line out:
        /// DocumentLine draws it under the whole title bar.
        void DocumentBar(ID id, DocumentSet& set, StyleRef style, LayoutOverride&& constraints = LayoutOverride::Auto());
        /// As above, in the theme's document bar style.
        inline void DocumentBar(ID id, DocumentSet& set, LayoutOverride&& constraints = LayoutOverride::Auto()) { DocumentBar(id, set, theme.documentBarStyleRef, std::move(constraints)); }
        /// The line under the document bar of `set`, in the active document's color, across
        /// what it's in: after the title bar the bar is in.
        void DocumentLine(const DocumentSet& set, LayoutOverride&& constraints = LayoutOverride::Auto());
        /// The active document's panels of `set`, after its DocumentBar.
        void DocumentPanels(DocumentSet& set, LayoutOverride&& constraints = LayoutOverride::Auto());

        ///@}

        /// @name Fields
        ///@{

        /// A bool as a Toggle labelled `text`.
        bool        Field(ID id, bool& value, std::string_view text, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline bool Field(       bool& value, std::string_view text, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field(idManager.AllocateDynamicID(site), value, text, style, std::move(constraints)); }
        /// As above, in the theme's toggle style.
        inline bool Field(ID id, bool& value, std::string_view text,                 LayoutOverride&& constraints = {}) { return Field(id,                            value, text, theme.controls->toggle, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's toggle style.
        inline bool Field(       bool& value, std::string_view text,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field(idManager.AllocateDynamicID(site), value, text, theme.controls->toggle, std::move(constraints)); }

        /// A text field editing `value`; true when it changed. With ContinuousUpdate the value
        /// changes on every keystroke, else when the edit is committed.
        bool        Field(ID id, std::string& value, TextEditBehavior textEditBehavior, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, with the call site as the ID.
        inline bool Field(       std::string& value, TextEditBehavior textEditBehavior, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field(idManager.AllocateDynamicID(site), value, textEditBehavior, style, std::move(constraints)); }
        /// As above, updating continuously.
        inline bool Field(ID id, std::string& value, StyleRef style, LayoutOverride&& constraints = {}) { return Field(id, value, TextEditBehavior::ContinuousUpdate, style, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Field(       std::string& value, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field(idManager.AllocateDynamicID(site), value, TextEditBehavior::ContinuousUpdate, style, std::move(constraints)); }
        /// As the first, in the theme's text box style.
        inline bool Field(ID id, std::string& value, TextEditBehavior textEditBehavior, LayoutOverride&& constraints = {}) { return Field(id,                            value, textEditBehavior, theme.controls->textbox, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Field(       std::string& value, TextEditBehavior textEditBehavior, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field(idManager.AllocateDynamicID(site), value, textEditBehavior, theme.controls->textbox, std::move(constraints)); }
        /// As the first, updating continuously, in the theme's text box style.
        inline bool Field(ID id, std::string& value, LayoutOverride&& constraints = {}) { return Field(id,                            value, TextEditBehavior::ContinuousUpdate, theme.controls->textbox, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool Field(       std::string& value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field(idManager.AllocateDynamicID(site), value, TextEditBehavior::ContinuousUpdate, theme.controls->textbox, std::move(constraints)); }

        /// A Field with a leading icon inside its border; `style` is the border's. `content`'s
        /// icon leads, and its text is the placeholder shown while the field is empty
        /// ({ searchIcon, "Filter objects" }); an icon alone converts to it.
        inline bool SearchField(ID id, std::string& value, const GUIContent& content, TextEditBehavior textEditBehavior, StyleRef style, LayoutOverride&& constraints = {}) { return SearchField(id, value, content, textEditBehavior, style, std::move(constraints), nullptr); }
        /// As above, in the theme's search style.
        inline bool SearchField(ID id, std::string& value, const GUIContent& content, TextEditBehavior textEditBehavior = TextEditBehavior::ContinuousUpdate, LayoutOverride&& constraints = {}) { return SearchField(id, value, content, textEditBehavior, theme.searchTextboxStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool SearchField(       std::string& value, const GUIContent& content, TextEditBehavior textEditBehavior, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return SearchField(idManager.AllocateDynamicID(site), value, content, textEditBehavior, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's search style.
        inline bool SearchField(       std::string& value, const GUIContent& content, TextEditBehavior textEditBehavior = TextEditBehavior::ContinuousUpdate, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return SearchField(idManager.AllocateDynamicID(site), value, content, textEditBehavior, theme.searchTextboxStyleRef, std::move(constraints)); }

        /// A text field that lists, under itself while it has the keyboard and holds text, the
        /// suggestions that contain that text (ignoring case), at most 12. Up / Down highlight one,
        /// Enter or a click puts it into `value`; nothing is highlighted until Down, so Enter
        /// keeps what was typed. Escape, a pick or a click elsewhere closes the list; typing
        /// opens it again. True when `value` changed: typed, or a suggestion picked.
        bool        AutocompleteField(ID id, std::string& value, std::span<const std::string_view> suggestions, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's textbox style.
        inline bool AutocompleteField(ID id, std::string& value, std::span<const std::string_view> suggestions, LayoutOverride&& constraints = {}) { return AutocompleteField(id, value, suggestions, theme.controls->textbox, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool AutocompleteField(       std::string& value, std::span<const std::string_view> suggestions, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return AutocompleteField(idManager.AllocateDynamicID(site), value, suggestions, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's textbox style.
        inline bool AutocompleteField(       std::string& value, std::span<const std::string_view> suggestions, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return AutocompleteField(idManager.AllocateDynamicID(site), value, suggestions, theme.controls->textbox, std::move(constraints)); }




        /// A number field; for a vector type (TypeDimensions), a field per component, each after
        /// a colored axis label that drags it. config sets the drag step and the range. True when
        /// the value changed.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(ID id, T& value, TextEditBehavior textEditBehavior, StyleRef style, NumericFieldConfig<ComponentT> config = {}, LayoutOverride&& constraints = {})
        {
            if (guiStateManager.Construction().IsIndeterminate())
            {
                RegisterControl(tachyon::Element { .id = id, .styleRef = style, .flags = ElementFlags::DoNotMeasureText },
                    [this](tachyon::Element& element) { return textSystem->RegisterText(element.id, "\xe2\x80\x94", element.styleRef, element.state); },
                    std::move(constraints));
                guiStateManager.SetModified(false);
                return false;
            }

			if constexpr (TypeDimensions<T>::dimensions == 1)
            {
                // Inside a node row, fill the body after the label so the node stays grid-aligned.
                if (nodeRowFieldMinWidth > 0 && !constraints.HasFixedWidth())
                    constraints.FlexGrow(1).MinWidth(Pixels{ nodeRowFieldMinWidth });
                bool modified = false;
                RegisterControl(tachyon::Element { .id = id, .eventHandler = ReportingChanges(guiStateManager, &value, MakeNumericalBoxHandler(guiStateManager, value, config)),
                                                   .styleRef = style, .flags = ElementFlags::DoNotMeasureText },
                                [this, &modified, &value, textEditBehavior, config](tachyon::Element& element) {
                                    const TextID textID = textSystem->RegisterEditableNumber(element.id, value, textEditBehavior, element.styleRef, element.state, modified, config);
                                    if constexpr (std::is_floating_point_v<T>)
                                        if (std::isnan(value))
                                            textSystem->SetTextColor(textID, theme.nanTextColor);   // NaN reads as a warning
                                    return textID;
                                },
                                std::move(constraints));
                // A label drag writes the value from the handler: reported the frame after.
                modified = modified || guiStateManager.Interaction().HasBeenClicked(id);
                guiStateManager.SetModified(modified);
                return modified;
            } else
            {
                bool modified = false;
                // Width 0 + flex-grow: the group fills remaining space after the label.
                constraints.Width(0);
                // Takes its components' states, so a tooltip or context menu on it covers them.
                RegisterElement(tachyon::Element{ .id = id, .eventHandler = ReportingChanges(guiStateManager, &value, MakeMultiDimDragHandler<T>(guiStateManager, value, config)),
                                                  .styleRef = theme.fieldElementGroupStyleRef,
                                                  .flags = ElementFlags::PropagatesDescendantState }, std::move(constraints));
                VERIFY(elementStorage.BeginChildren());
                {
					// Each component: a colored axis label (drag it to change the value) attached
                    // to the component's field. A caller's own style replaces the attached field.
                    const StyleRef componentStyle = (style == theme.controls->number || style == theme.controls->textbox) ? theme.vectorComponentStyleRef : style;
                    for (int i = 0; i < TypeDimensions<T>::dimensions; i++)
                    {
                        DragLabel(TypeDimensions<T>::names[i], theme.axisLabelStyleRefs[i % 4],
                            LayoutOverride::FixedWidth(Pixels{ theme.axisLabelWidth }).KeepWithNext());   // wraps with its field
                        modified = Field(TypeDimensions<T>::GetComponent(value, i), textEditBehavior, componentStyle, config, LayoutOverride::Auto()
                            .MinWidth(40)) || modified;
                    }
                }
                VERIFY(elementStorage.EndChildren());
                modified = modified || guiStateManager.Interaction().HasBeenClicked(id);
                guiStateManager.SetModified(modified);
                return modified;
            }
        }
        /// As above, in the theme's number style.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(ID id, T& value, TextEditBehavior textEditBehavior, NumericFieldConfig<ComponentT> config, LayoutOverride&& constraints = {}) { return Field<T>(id, value, textEditBehavior, theme.controls->number, config, std::move(constraints)); }
        /// As above, with the default config.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(ID id, T& value, TextEditBehavior textEditBehavior, LayoutOverride&& constraints = {}) { return Field<T>(id, value, textEditBehavior, theme.controls->number, {}, std::move(constraints)); }
        /// As above, updating continuously.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(ID id, T& value, LayoutOverride&& constraints = {}) { return Field<T>(id, value, TextEditBehavior::ContinuousUpdate, theme.controls->number, {}, std::move(constraints)); }
        /// As the first, updating continuously.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(ID id, T& value, StyleRef style, NumericFieldConfig<ComponentT> config, LayoutOverride&& constraints = {}) { return Field<T>(id, value, TextEditBehavior::ContinuousUpdate, style, config, std::move(constraints)); }
        /// As the first, updating continuously, with the default config.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(ID id, T& value, StyleRef style, LayoutOverride&& constraints = {}) { return Field<T>(id, value, TextEditBehavior::ContinuousUpdate, style, {}, std::move(constraints)); }
        /// As the first, updating continuously, in the theme's number style.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(ID id, T& value, NumericFieldConfig<ComponentT> config, LayoutOverride&& constraints = {}) { return Field<T>(id, value, TextEditBehavior::ContinuousUpdate, theme.controls->number, config, std::move(constraints)); }
        /// As the first, with the call site as the ID, updating continuously, with the default config.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(T& value, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field<T>(idManager.AllocateDynamicID(site), value, TextEditBehavior::ContinuousUpdate, style, {}, std::move(constraints)); }
        /// As the first, with the call site as the ID.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(       T& value, TextEditBehavior textEditBehavior, StyleRef style, NumericFieldConfig<ComponentT> config, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field<T>(idManager.AllocateDynamicID(site), value, textEditBehavior, style, config, std::move(constraints)); }
        /// As the first, with the call site as the ID, updating continuously.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(T& value, StyleRef style, NumericFieldConfig<ComponentT> config, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field<T>(idManager.AllocateDynamicID(site), value, TextEditBehavior::ContinuousUpdate, style, config, std::move(constraints)); }
        /// As the first, with the call site as the ID and the default config.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(       T& value, TextEditBehavior textEditBehavior, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field<T>(idManager.AllocateDynamicID(site), value, textEditBehavior, style, {}, std::move(constraints)); }
        /// As the first, with the call site as the ID, in the theme's number style.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(       T& value, TextEditBehavior textEditBehavior, NumericFieldConfig<ComponentT> config, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field<T>(idManager.AllocateDynamicID(site), value, textEditBehavior, theme.controls->number, config, std::move(constraints)); }
        /// As the first, with the call site as the ID, updating continuously, in the theme's number style.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(T& value, NumericFieldConfig<ComponentT> config, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field<T>(idManager.AllocateDynamicID(site), value, TextEditBehavior::ContinuousUpdate, theme.controls->number, config, std::move(constraints)); }
        /// As the first, with the call site as the ID and the default config, in the theme's number style.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(       T& value, TextEditBehavior textEditBehavior, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field<T>(idManager.AllocateDynamicID(site), value, textEditBehavior, theme.controls->number, {}, std::move(constraints)); }
        /// As the first, with the call site as the ID and the default config, updating continuously, in
        /// the theme's number style.
        template<typename T, typename ComponentT = typename TypeDimensions<T>::ComponentType>
        inline bool Field(       T& value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Field<T>(idManager.AllocateDynamicID(site), value, TextEditBehavior::ContinuousUpdate, theme.controls->number, {}, std::move(constraints)); }
        

        /// A number's type as a short tag: f32, f64, i8 ... u64 (empty for other types).
        template<typename T>
        static constexpr std::string_view TypeTag()
        {
            if constexpr (std::is_same_v<T, float>)         return "f32";
            else if constexpr (std::is_same_v<T, double>)   return "f64";
            else if constexpr (std::is_same_v<T, int8_t>)   return "i8";
            else if constexpr (std::is_same_v<T, int16_t>)  return "i16";
            else if constexpr (std::is_same_v<T, int32_t>)  return "i32";
            else if constexpr (std::is_same_v<T, int64_t>)  return "i64";
            else if constexpr (std::is_same_v<T, uint8_t>)  return "u8";
            else if constexpr (std::is_same_v<T, uint16_t>) return "u16";
            else if constexpr (std::is_same_v<T, uint32_t>) return "u32";
            else if constexpr (std::is_same_v<T, uint64_t>) return "u64";
            else if constexpr (std::is_same_v<T, std::string>) return "string";
            else return {};
        }

        /// A number field with its type after the value, e.g. "0.5  f32".
        template<typename T>
        bool TypedField(ID id, T& value, LayoutOverride&& constraints = {}) { return TypedField(id, value, theme.typedFieldStyleRef, std::move(constraints)); }
        /// As above; `style` is the box's around the number and its type.
        template<typename T>
        bool TypedField(ID id, T& value, StyleRef style, LayoutOverride&& constraints = {})
        {
            // The box's and the type's IDs under the field's own, so they don't depend on what came before.
            [[maybe_unused]] const bool pushed = idManager.PushParent(id);
            const ID boxID  = idManager.AllocateDynamicID("typed_field");
            const ID typeID = idManager.AllocateDynamicID("typed_field_type");
            if (pushed) (void)idManager.PopParent();
            BeginFieldBox(boxID, style, std::move(constraints));
            const bool changed = Field(id, value, TextEditBehavior::ContinuousUpdate, theme.typedFieldInputStyleRef, {},
                                       LayoutOverride{}.FlexGrow(1));
            Text(typeID, TypeTag<T>(), theme.typedFieldTypeStyleRef);
            EndFieldBox();
            return changed;
        }
        /// As above, with the call site as the ID.
        template<typename T>
        bool TypedField(T& value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return TypedField(idManager.AllocateDynamicID(site), value, std::move(constraints)); }
        /// As above, with the call site as the ID and a style for the box.
        template<typename T>
        bool TypedField(T& value, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return TypedField(idManager.AllocateDynamicID(site), value, style, std::move(constraints)); }

        /// A reorderable list: each row a grip, its index, the field (numbers with their type)
        /// and a remove button; "Add item" after the rows. The ID must be the same every frame
        /// so the reorder state survives.
        template<typename T>
        void Field(ID id, std::vector<T>& items, StyleRef style, LayoutOverride&& constraints = {})
        {
            if (BeginArea(id, style, std::move(constraints)))
            {
                // Everything inside under the list's own ID.
                [[maybe_unused]] const bool pushed = idManager.PushParent(id);
                auto onReorder = [&items](int from, int to)
                {
                    if (from < 0 || from >= (int)items.size()) return;
                    if (to   < 0 || to   >= (int)items.size()) return;
                    T moved = std::move(items[from]);
                    items.erase(items.begin() + from);
                    items.insert(items.begin() + to, std::move(moved));
                };

                if (BeginReorderableGroup(idManager.AllocateDynamicID("list_rows"), ReorderDirection::Vertical, std::move(onReorder),
                                          theme.collectionListStyleRef, tachyon::LayoutOverride{}.FlexGrow(1)))
                {
                    for (int i = 0; i < (int)items.size(); i++)
                    {
                        BeginReorderableItem(idManager.AllocateDynamicID("list_row"), theme.collectionRowStyleRef,
                                             tachyon::LayoutOverride{}.FlexGrow(1));
                        {
                            EmitDragHandle();
                            Text(idManager.AllocateDynamicID("list_index"), std::to_string(i), theme.collectionIndexStyleRef);
                            if constexpr (std::is_arithmetic_v<T>)
                                TypedField(items[i], tachyon::LayoutOverride{}.FlexGrow(1));
                            else
                                Field(items[i], tachyon::LayoutOverride{}.FlexGrow(1));
                            Button(theme.tabCloseIcon, [&items, i]() { items.erase(items.begin() + i); },
                                   theme.collectionRemoveStyleRef, tachyon::LayoutOverride{}.NoGrow());
                        }
                        EndReorderableItem();
                    }
                    EndReorderableGroup();
                }
                Button(idManager.AllocateDynamicID("list_add"), "+  Add item", [&items]() { items.push_back({}); },
                       theme.collectionAddStyleRef);
                if (pushed) (void)idManager.PopParent();
                EndArea();
            }
        }
        /// As above, in the theme's collection style.
        template<typename T>
        void Field(ID id, std::vector<T>& items, LayoutOverride&& constraints = {}) { Field(id, items, theme.collectionAreaStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        template<typename T>
        void Field(std::vector<T>& items, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Field(idManager.AllocateDynamicID(site), items, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's collection style.
        template<typename T>
        void Field(std::vector<T>& items, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Field(idManager.AllocateDynamicID(site), items, theme.collectionAreaStyleRef, std::move(constraints)); }

        /// A key-value list (std::string keys, V values): a Key / Value header with the types,
        /// then a row per entry (key, value, remove) and "Add entry".
        template<typename V>
        void Field(ID id, std::vector<std::pair<std::string, V>>& items, StyleRef style, LayoutOverride&& constraints = {})
        {
            if (BeginArea(id, style, std::move(constraints)))
            {
                // Everything inside under the dictionary's own ID.
                [[maybe_unused]] const bool pushed = idManager.PushParent(id);
                CollectionHeader(TypeTag<V>());
                for (int i = 0; i < (int)items.size(); i++)
                {
                    BeginHorizontal(idManager.AllocateDynamicID("dictionary_row"), theme.collectionEntryStyleRef, tachyon::LayoutOverride{}.NoShrink());
                    // Key and value share the row evenly whatever they hold, as the header's
                    // cells do: the columns line up from row to row.
                    Field(items[i].first,  tachyon::LayoutOverride{}.FlexGrow(1).FlexBasis(Pixels{ 0 }));
                    Field(items[i].second, TextEditBehavior::ContinuousUpdate, theme.collectionValueStyleRef,
                          tachyon::LayoutOverride{}.FlexGrow(1).FlexBasis(Pixels{ 0 }));
                    Button(theme.tabCloseIcon, [&items, i]() { items.erase(items.begin() + i); },
                           theme.collectionRemoveStyleRef, tachyon::LayoutOverride{}.NoGrow());
                    EndHorizontal();
                }
                Button(idManager.AllocateDynamicID("dictionary_add"), "+  Add entry",
                       [&items]() { items.push_back({ std::string{}, V{} }); }, theme.collectionAddEntryStyleRef);
                if (pushed) (void)idManager.PopParent();
                EndArea();
            }
        }
        /// As above, in the theme's collection style.
        template<typename V>
        void Field(ID id, std::vector<std::pair<std::string, V>>& items, LayoutOverride&& constraints = {}) { Field(id, items, theme.collectionAreaStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        template<typename V>
        void Field(std::vector<std::pair<std::string, V>>& items, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Field(idManager.AllocateDynamicID(site), items, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's collection style.
        template<typename V>
        void Field(std::vector<std::pair<std::string, V>>& items, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Field(idManager.AllocateDynamicID(site), items, theme.collectionAreaStyleRef, std::move(constraints)); }

		/// Key-value list over an unordered_map. Row order can change when the map rehashes;
        /// use the vector-of-pairs version for stable rows.
        template<typename V>
        void Field(ID id, std::unordered_map<std::string, V>& items, StyleRef style, LayoutOverride&& constraints = {})
        {
            if (BeginArea(id, style, std::move(constraints)))
            {
                // Everything inside under the dictionary's own ID.
                [[maybe_unused]] const bool pushed = idManager.PushParent(id);
                CollectionHeader(TypeTag<V>());
                // Map keys are const: edit a copy, committed on Enter/blur, and re-key
                // after the loop (renaming onto an existing key is ignored).
                std::string renameFrom, renameTo;
                bool        rename = false;
                for (auto& pair : items)
                {
                    BeginHorizontal(idManager.AllocateDynamicID("dictionary_row"), theme.collectionEntryStyleRef, tachyon::LayoutOverride{}.NoShrink());
                    std::string key = pair.first;
                    if (Field(key, TextEditBehavior::None, tachyon::LayoutOverride{}.FlexGrow(1)) && key != pair.first)
                    {
                        renameFrom = pair.first;
                        renameTo   = key;
                        rename     = true;
                    }
                    Field(pair.second, TextEditBehavior::ContinuousUpdate, theme.collectionValueStyleRef, tachyon::LayoutOverride{}.FlexGrow(1));
                    Button(theme.tabCloseIcon, [&items, k = pair.first]() { items.erase(k); },
                           theme.collectionRemoveStyleRef, tachyon::LayoutOverride{}.NoGrow());
                    EndHorizontal();
                }
                if (rename && !items.contains(renameTo))
                {
                    auto node = items.extract(renameFrom);
                    node.key() = renameTo;
                    items.insert(std::move(node));
                }
                Button(idManager.AllocateDynamicID("dictionary_add"), "+  Add entry",
                       [&items]() { items.emplace(std::string{}, V{}); }, theme.collectionAddEntryStyleRef);
                if (pushed) (void)idManager.PopParent();
                EndArea();
            }
        }
        /// As above, in the theme's collection style.
        template<typename V>
        void Field(ID id, std::unordered_map<std::string, V>& items, LayoutOverride&& constraints = {}) { Field(id, items, theme.collectionAreaStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        template<typename V>
        void Field(std::unordered_map<std::string, V>& items, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Field(idManager.AllocateDynamicID(site), items, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's collection style.
        template<typename V>
        void Field(std::unordered_map<std::string, V>& items, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Field(idManager.AllocateDynamicID(site), items, theme.collectionAreaStyleRef, std::move(constraints)); }

        /// A dictionary's header row: "Key string", "Value <type>".
        void CollectionHeader(std::string_view valueType);

        ///@}

        /// @name Edge and corner fields
        ///@{

        /// Border widths, padding or the like: a number field for each side, captioned T, R, B
        /// and L, after a link toggle. Linked, one field sets all four; linking makes the others
        /// the top's. It starts linked when the four are equal. True when the value changed.
        ///     BoxEdges border = BoxEdges(1);
        ///     EdgesField(idManager.AllocateDynamicID("border"), border);
        bool EdgesField(ID id, BoxEdges& value, NumericFieldConfig<int32_t> config = { .stepPerPixel = 0.25, .minVal = 0, .maxVal = 64 },
                        LayoutOverride&& constraints = {});
        /// As EdgesField, for corner radii: top left, top right, bottom right and bottom left.
        bool CornersField(ID id, BoxCorners& value, NumericFieldConfig<int32_t> config = { .stepPerPixel = 0.25, .minVal = 0, .maxVal = 64 },
                          LayoutOverride&& constraints = {});
        /// A shadow: its color over its offsets (X, Y), blur and spread. A transparent color
        /// is no shadow. True when the value changed.
        ///     BoxShadow shadow{ .y = 4, .blur = 12, .color = { 0, 0, 0, 90 } };
        ///     ShadowField(idManager.AllocateDynamicID("shadow"), shadow);
        bool ShadowField(ID id, BoxShadow& value, LayoutOverride&& constraints = {});

        ///@}


        /// @name Color and gradient fields
        ///@{

        // ---- ColorField: swatch + color picker popup ----
        /// A color swatch that opens a color picker; true when the color changed. allowHDR lets
        /// the picker take brightness over 1.
        bool        ColorField(ID id, tachyon::color4f& value, bool allowHDR, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's color field style.
        inline bool ColorField(ID id, tachyon::color4f& value, bool allowHDR = false, LayoutOverride&& constraints = {}) { return ColorField(id, value, allowHDR, theme.colorFieldStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool ColorField(       tachyon::color4f& value, bool allowHDR, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return ColorField(idManager.AllocateDynamicID(site), value, allowHDR, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's color field style.
        inline bool ColorField(       tachyon::color4f& value, bool allowHDR = false, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return ColorField(idManager.AllocateDynamicID(site), value, allowHDR, theme.colorFieldStyleRef, std::move(constraints)); }
        /// As above, for an 8-bit color.
        bool        ColorField(ID id, tachyon::color4b& value, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's color field style.
        inline bool ColorField(ID id, tachyon::color4b& value, LayoutOverride&& constraints = {}) { return ColorField(id, value, theme.colorFieldStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool ColorField(       tachyon::color4b& value, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return ColorField(idManager.AllocateDynamicID(site), value, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's color field style.
        inline bool ColorField(       tachyon::color4b& value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())                        { return ColorField(idManager.AllocateDynamicID(site), value, theme.colorFieldStyleRef, std::move(constraints)); }
        /// The color picker's swatches, which the user adds to and removes from; set them to
        /// start from the app's palette, read them to keep it. A palette of twelve to begin with.
        void        SetColorSwatches(std::span<const tachyon::color4f> colors);
        std::vector<tachyon::color4f> ColorSwatches() const;
        /// Adds a color to the picker's recent ones, as OK does: newest first, each once, at
        /// most 8. For colors the app restores from a previous run.
        void        AddRecentColor(tachyon::color4f color);

        // ---- GradientField: gradient swatch + editor popup ----
        /// A gradient swatch that opens a gradient editor; true when the gradient changed.
        bool        GradientField(ID id, tachyon::Gradient& value, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's gradient swatch style.
        inline bool GradientField(ID id, tachyon::Gradient& value, LayoutOverride&& constraints = {}) { return GradientField(id, value, theme.gradientSwatchStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool GradientField(       tachyon::Gradient& value, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return GradientField(idManager.AllocateDynamicID(site), value, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's gradient swatch style.
        inline bool GradientField(       tachyon::Gradient& value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return GradientField(idManager.AllocateDynamicID(site), value, theme.gradientSwatchStyleRef, std::move(constraints)); }
        /// As above, for a GradientF: up to GradientF::kMaxStops stops, colors over 1 (HDR),
        /// and each stop's interpolation to the next. The swatch shows it clamped to 0..1.
        bool        GradientField(ID id, tachyon::GradientF& value, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's gradient swatch style.
        inline bool GradientField(ID id, tachyon::GradientF& value, LayoutOverride&& constraints = {}) { return GradientField(id, value, theme.gradientSwatchStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool GradientField(       tachyon::GradientF& value, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return GradientField(idManager.AllocateDynamicID(site), value, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's gradient swatch style.
        inline bool GradientField(       tachyon::GradientF& value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return GradientField(idManager.AllocateDynamicID(site), value, theme.gradientSwatchStyleRef, std::move(constraints)); }

        ///@}

        /// @name Sliders
        ///@{

        // ---- SliderField: DragLabel + horizontal slider track + numeric textbox ----
        /// A label, a slider track and a number field for value in [minVal, maxVal]; true when
        /// it changed.
        bool        SliderField(ID id, float& value, float minVal, float maxVal,
                                std::string_view text, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's slider field style.
        inline bool SliderField(ID id, float& value, float minVal, float maxVal,
                                std::string_view text, LayoutOverride&& constraints = {}) { return SliderField(id, value, minVal, maxVal, text, theme.sliderFieldTrackStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool SliderField(float& value, float minVal, float maxVal,
                                std::string_view text, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return SliderField(idManager.AllocateDynamicID(site), value, minVal, maxVal, text, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's slider field style.
        inline bool SliderField(float& value, float minVal, float maxVal,
                                std::string_view text, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return SliderField(idManager.AllocateDynamicID(site), value, minVal, maxVal, text, theme.sliderFieldTrackStyleRef, std::move(constraints)); }

        /// Integer variant: snaps to whole numbers.
        bool        SliderField(ID id, int& value, int minVal, int maxVal,
                                std::string_view text, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's slider field style.
        inline bool SliderField(ID id, int& value, int minVal, int maxVal,
                                std::string_view text, LayoutOverride&& constraints = {}) { return SliderField(id, value, minVal, maxVal, text, theme.sliderFieldTrackStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline bool SliderField(int& value, int minVal, int maxVal,
                                std::string_view text, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return SliderField(idManager.AllocateDynamicID(site), value, minVal, maxVal, text, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's slider field style.
        inline bool SliderField(int& value, int minVal, int maxVal,
                                std::string_view text, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return SliderField(idManager.AllocateDynamicID(site), value, minVal, maxVal, text, theme.sliderFieldTrackStyleRef, std::move(constraints)); }

        /// Groove + knob without value text; drag-only. Integer types step in whole numbers,
        /// float and double move smoothly. Built for float, double and the 8 to 64 bit
        /// integer types.
        template<typename T> requires std::is_arithmetic_v<T>
        bool        Slider(ID id, T& value, std::type_identity_t<T> minVal, std::type_identity_t<T> maxVal, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's slider style.
        template<typename T> requires std::is_arithmetic_v<T>
        inline bool Slider(ID id, T& value, std::type_identity_t<T> minVal, std::type_identity_t<T> maxVal, LayoutOverride&& constraints = {}) { return Slider<T>(id, value, minVal, maxVal, theme.sliderStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        template<typename T> requires std::is_arithmetic_v<T>
        inline bool Slider(T& value, std::type_identity_t<T> minVal, std::type_identity_t<T> maxVal, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Slider<T>(idManager.AllocateDynamicID(site), value, minVal, maxVal, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's slider style.
        template<typename T> requires std::is_arithmetic_v<T>
        inline bool Slider(T& value, std::type_identity_t<T> minVal, std::type_identity_t<T> maxVal, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Slider<T>(idManager.AllocateDynamicID(site), value, minVal, maxVal, theme.sliderStyleRef, std::move(constraints)); }

        /// A number in [minVal, maxVal]: a slider taking the row's room and a value box after
        /// it to type into. True when the value changed. The types are Slider's.
        template<typename T> requires std::is_arithmetic_v<T>
        bool RangeField(ID id, T& value, std::type_identity_t<T> minVal, std::type_identity_t<T> maxVal, LayoutOverride&& constraints = {})
        {
            if (maxVal < minVal) std::swap(minVal, maxVal);
            BeginHorizontal(id, theme.rangeFieldStyleRef, std::move(constraints));
            [[maybe_unused]] const bool pushed = idManager.PushParent(id);   // the parts' IDs under the field's
            bool changed = Slider<T>(idManager.AllocateDynamicID("range_slider"), value, minVal, maxVal,
                                     theme.sliderStyleRef, LayoutOverride{}.FlexGrow(1));
            NumericFieldConfig<T> config{};
            config.minVal = minVal;
            config.maxVal = maxVal;
            changed = Field<T>(idManager.AllocateDynamicID("range_value"), value, TextEditBehavior::ContinuousUpdate,
                               theme.controls->number, config, LayoutOverride::FixedWidth(CssPx{ 56 }).NoGrow().NoShrink()) || changed;
            if (pushed) (void)idManager.PopParent();
            EndHorizontal();
            guiStateManager.SetModified(changed);
            return changed;
        }
        /// As above, with the call site as the ID.
        template<typename T> requires std::is_arithmetic_v<T>
        inline bool RangeField(T& value, std::type_identity_t<T> minVal, std::type_identity_t<T> maxVal, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return RangeField<T>(idManager.AllocateDynamicID(site), value, minVal, maxVal, std::move(constraints)); }



        ///@}

        /// @name Text, labels and images
        ///@{

        /// A label whose horizontal drag changes the value of the field after it; a click focuses
        /// that field and Escape cancels a drag. In a label group it takes the group's width.
        void        DragLabel(ID id, std::string_view text, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's drag label style.
        inline void DragLabel(ID id, std::string_view text,                 LayoutOverride&& constraints = {}) { DragLabel(id, text, theme.dragLabelStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void DragLabel(       std::string_view text, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { DragLabel(idManager.AllocateDynamicID(site), text, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's drag label style.
        inline void DragLabel(       std::string_view text,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { DragLabel(idManager.AllocateDynamicID(site), text, theme.dragLabelStyleRef, std::move(constraints)); }

        /// A label for the control after it: a click focuses that control. In a label group it
        /// takes the group's width.
        void        Label(ID id, std::string_view text, StyleRef style, LayoutOverride&& constraints = {});
        /// A label over a field taller than a row (a list): at the top, with a caption under
        /// it such as "3 items".
        void        Label(ID id, std::string_view text, std::string_view caption, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's top label style.
        inline void Label(ID id, std::string_view text, std::string_view caption, LayoutOverride&& constraints = {}) { Label(id, text, caption, theme.groupLabelTopStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void Label(       std::string_view text, std::string_view caption, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Label(idManager.AllocateDynamicID(site), text, caption, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's top label style.
        inline void Label(       std::string_view text, std::string_view caption, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Label(idManager.AllocateDynamicID(site), text, caption, theme.groupLabelTopStyleRef, std::move(constraints)); }
        /// As the first, in the theme's label style.
        inline void Label(ID id, std::string_view text,                 LayoutOverride&& constraints = {}) { Label(id, text, theme.labelStyleRef, std::move(constraints)); }
        /// As the first, with the call site as the ID.
        inline void Label(       std::string_view text, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Label(idManager.AllocateDynamicID(site), text, style, std::move(constraints)); }
        /// As the first, with the call site as the ID, in the theme's label style.
        inline void Label(       std::string_view text,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Label(idManager.AllocateDynamicID(site), text, theme.labelStyleRef, std::move(constraints)); }

        /// Static text.
        void        Text(ID id, std::string_view text, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's text style.
        inline void Text(ID id, std::string_view text,                 LayoutOverride&& constraints = {}) { Text(id, text, theme.staticTextStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void Text(       std::string_view text, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Text(idManager.AllocateDynamicID(site), text, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's text style.
        inline void Text(       std::string_view text,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Text(idManager.AllocateDynamicID(site), text, theme.staticTextStyleRef, std::move(constraints)); }

        /// Read-only rich text with links, mouse selection and Ctrl+C. `onLinkActivate` (optional)
        /// gets a clicked link's contentId. The ID must be the same every frame for the selection to last.
        void SelectableText(ID id, const std::span<ContentRun>& runs,
                            std::function<void(intptr_t contentId)> onLinkActivate,
                            StyleRef style, LayoutOverride&& constraints = {});
        /// As above, without link handling.
        inline void SelectableText(ID id, const std::span<ContentRun>& runs, StyleRef style, LayoutOverride&& constraints = {})
        { SelectableText(id, runs, {}, style, std::move(constraints)); }
        /// As above, in the theme's text style.
        inline void SelectableText(ID id, const std::span<ContentRun>& runs, LayoutOverride&& constraints = {})
        { SelectableText(id, runs, {}, theme.staticTextStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID (the same every frame).
        inline void SelectableText(const std::span<ContentRun>& runs, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { SelectableText(idManager.AllocateDynamicID(site), runs, {}, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's text style.
        inline void SelectableText(const std::span<ContentRun>& runs, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())
        { SelectableText(idManager.AllocateDynamicID(site), runs, {}, theme.staticTextStyleRef, std::move(constraints)); }

        /// Draws `image` (from graphicsContext->RegisterImage) stretched over the element's box.
        void        Image(ID id, ImageIndex image, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's image style.
        inline void Image(ID id, ImageIndex image,                 LayoutOverride&& constraints = {}) { Image(id, image, theme.imageStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void Image(       ImageIndex image, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Image(idManager.AllocateDynamicID(site), image, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's image style.
        inline void Image(       ImageIndex image,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Image(idManager.AllocateDynamicID(site), image, theme.imageStyleRef, std::move(constraints)); }

        /// Aspect-preserving: sizes the element to the largest sourceSize-aspect rect that fits
        /// the constraints. sourceSize is the image's pixel size.
        void        Image(ID id, ImageIndex image, uint2 sourceSize, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's image style.
        inline void Image(ID id, ImageIndex image, uint2 sourceSize,                 LayoutOverride&& constraints = {}) { Image(id, image, sourceSize, theme.imageStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void Image(       ImageIndex image, uint2 sourceSize, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Image(idManager.AllocateDynamicID(site), image, sourceSize, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's image style.
        inline void Image(       ImageIndex image, uint2 sourceSize,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Image(idManager.AllocateDynamicID(site), image, sourceSize, theme.imageStyleRef, std::move(constraints)); }

        /// Draws the part `uv` of `image` stretched over the element's padding box: a cell of an
        /// atlas (UVRect::FromPixels), or a zoomed or panned view of a big image.
        void        Image(ID id, ImageIndex image, const UVRect& uv, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's image style.
        inline void Image(ID id, ImageIndex image, const UVRect& uv,                 LayoutOverride&& constraints = {}) { Image(id, image, uv, theme.imageStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void Image(       ImageIndex image, const UVRect& uv, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Image(idManager.AllocateDynamicID(site), image, uv, style, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's image style.
        inline void Image(       ImageIndex image, const UVRect& uv,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Image(idManager.AllocateDynamicID(site), image, uv, theme.imageStyleRef, std::move(constraints)); }

        /// The part `uv` of an image `sourceSize` pixels big, sized like the aspect-preserving
        /// Image above to the aspect of that part.
        void        Image(ID id, ImageIndex image, uint2 sourceSize, const UVRect& uv, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, in the theme's image style.
        inline void Image(ID id, ImageIndex image, uint2 sourceSize, const UVRect& uv,                 LayoutOverride&& constraints = {}) { Image(id, image, sourceSize, uv, theme.imageStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID, in the theme's image style.
        inline void Image(       ImageIndex image, uint2 sourceSize, const UVRect& uv,                 LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Image(idManager.AllocateDynamicID(site), image, sourceSize, uv, theme.imageStyleRef, std::move(constraints)); }

        /// The part `uv` of `image` shown as `display` says: tinted, its channels picked (one
        /// shown as grey, say), sRGB-encoded for an image of linear values.
        void        Image(ID id, ImageIndex image, const UVRect& uv, const ImageDisplay& display, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, the whole image, in the theme's image style.
        inline void Image(ID id, ImageIndex image, const ImageDisplay& display, LayoutOverride&& constraints = {}) { Image(id, image, UVRect{}, display, theme.imageStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void Image(       ImageIndex image, const ImageDisplay& display, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Image(idManager.AllocateDynamicID(site), image, UVRect{}, display, theme.imageStyleRef, std::move(constraints)); }
        /// The part `uv` of an image `sourceSize` pixels big, shown as `display` says, sized
        /// like the aspect-preserving Image to the aspect of that part.
        void        Image(ID id, ImageIndex image, uint2 sourceSize, const UVRect& uv, const ImageDisplay& display, StyleRef style, LayoutOverride&& constraints = {});
        /// As above, the whole image, in the theme's image style.
        inline void Image(ID id, ImageIndex image, uint2 sourceSize, const ImageDisplay& display, LayoutOverride&& constraints = {}) { Image(id, image, sourceSize, UVRect{}, display, theme.imageStyleRef, std::move(constraints)); }
        /// As above, with the call site as the ID.
        inline void Image(       ImageIndex image, uint2 sourceSize, const ImageDisplay& display, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { Image(idManager.AllocateDynamicID(site), image, sourceSize, UVRect{}, display, theme.imageStyleRef, std::move(constraints)); }

        ///@}

        /// @name Ghost windows
        ///@{

        /// A ghost window: caption-less and transparent, e.g. a drag preview; 28 x 28 CSS px.
        /// Close it with EndGhostWindow, whether or not it opened.
        bool BeginGhostWindow(ID windowLayoutID, int2 position)
        {
            return BeginGhostWindow(windowLayoutID, position, int2{ styleManager.Px(28), styleManager.Px(28) });
        }

        /// `position` is the top-left in screen space; for drag previews use BeginCursorGhostWindow.
        bool BeginGhostWindow(ID windowLayoutID, int2 position, int2 size, StyleRef styleRef)
        {
            if (windowManager->GetWindowState(windowLayoutID) == WindowState::Closing)
            {
                m_windowOpen.push_back(false);   // its EndGhostWindow is still called
                return false;
            }

            LayoutOverride constraints = LayoutOverride::FixedSize(size).Position(position.x, position.y);

            ElementFlags elementFlags = tachyon::ElementFlags::WindowNoCaption | tachyon::ElementFlags::WindowIsTransparent;
            return BeginWindow(windowLayoutID, styleRef, std::move(constraints), elementFlags);
        }

        /// As above, in the theme's ghost window style.
        bool BeginGhostWindow(ID windowLayoutID, int2 position, int2 size)
        {
            return BeginGhostWindow(windowLayoutID, position, size, theme.ghostWindowStyleRef);
        }

        /// Sized to its content.
        bool BeginGhostWindow(ID windowLayoutID, int2 position, StyleRef styleRef)
        {
            if (windowManager->GetWindowState(windowLayoutID) == WindowState::Closing)
            {
                m_windowOpen.push_back(false);   // its EndGhostWindow is still called
                return false;
            }
            LayoutOverride constraints = LayoutOverride{}.Position(position.x, position.y);
            ElementFlags elementFlags = ElementFlags::WindowNoCaption | ElementFlags::WindowIsTransparent;
            return BeginWindow(windowLayoutID, styleRef, std::move(constraints), elementFlags);
        }

        /// Where a ghost sits from the cursor, clear of the OS cursor: 14 px for a 32 px cursor,
        /// in proportion for others, 14 CSS px when the backend can't tell the cursor's size.
        int2 CursorGhostOffset() const
        {
            const int32_t o = m_cursorSize > 0 ? (m_cursorSize * 14 + 16) / 32 : styleManager.Px(14);
            return int2{ o, o };
        }
        /// A ghost window at the cursor, offset by CursorGhostOffset; 28 x 28 CSS px.
        bool BeginCursorGhostWindow(ID windowLayoutID, int2 cursorPos)
        {
            return BeginGhostWindow(windowLayoutID, cursorPos + CursorGhostOffset());
        }
        /// As above, with a size and style.
        bool BeginCursorGhostWindow(ID windowLayoutID, int2 cursorPos, int2 size, StyleRef styleRef)
        {
            return BeginGhostWindow(windowLayoutID, cursorPos + CursorGhostOffset(), size, styleRef);
        }
        /// As above, with a size.
        bool BeginCursorGhostWindow(ID windowLayoutID, int2 cursorPos, int2 size)
        {
            return BeginGhostWindow(windowLayoutID, cursorPos + CursorGhostOffset(), size);
        }
        /// As above, with a style, sized to its content.
        bool BeginCursorGhostWindow(ID windowLayoutID, int2 cursorPos, StyleRef styleRef)
        {
            return BeginGhostWindow(windowLayoutID, cursorPos + CursorGhostOffset(), styleRef);
        }

        /// An icon in the open ghost window, 28 x 28 CSS px.
        void AddGhostIcon(IconID icon, std::source_location site = std::source_location::current())
        {
            AddGhostIcon(icon, int2{ styleManager.Px(28), styleManager.Px(28) }, site);
        }
        /// As above, `size` in pixels: in a ghost window of that size, a small icon by the
        /// cursor, for example.
        void AddGhostIcon(IconID icon, int2 size, std::source_location site = std::source_location::current())
        {
            auto dragGhostIconID = idManager.AllocateDynamicID(site);
            tachyon::Element ghostIcon
            {
                .id       = dragGhostIconID,
                .textID   = TextID::Invalid,
                .iconID   = icon,
                .styleRef = theme.ghostIconStyleRef,
            };

            auto ghostIconRes = elementStorage.Add(std::move(ghostIcon), tachyon::LayoutOverride::FixedSize(size));
            VERIFY(ghostIconRes.status);
            VERIFY(windowRegistry.Add(ghostIconRes.ref));
        }

        /// Closes BeginGhostWindow or BeginCursorGhostWindow.
        void EndGhostWindow()
        {
            EndWindow();
        }

        ///@}

        /// @name Windows
        ///@{

        /// As the full BeginWindow below, in the theme's window style.
        bool BeginWindow(ID windowLayoutID, std::string_view title, ElementFlags flags = ElementFlags::WindowUserControlled | ElementFlags::WindowIsCentered, int monitorIndex = -1)
        {
            return BeginWindow(windowLayoutID, title, theme.windowStyleRef, LayoutOverride{}, flags, monitorIndex);
        }

        /// As the full BeginWindow below.
        bool BeginWindow(ID windowLayoutID, std::string_view title, StyleRef styleRef, ElementFlags flags = ElementFlags::WindowUserControlled | ElementFlags::WindowIsCentered, int monitorIndex = -1)
        {
            return BeginWindow(windowLayoutID, title, styleRef, LayoutOverride{}, flags, monitorIndex);
        }

        /// As the full BeginWindow below, in the theme's window style.
        bool BeginWindow(ID windowLayoutID, std::string_view title, LayoutOverride&& constraints, ElementFlags flags = ElementFlags::WindowUserControlled | ElementFlags::WindowIsCentered, int monitorIndex = -1)
        {
            return BeginWindow(windowLayoutID, title, theme.windowStyleRef, std::move(constraints), flags, monitorIndex);
        }


        /// As the full BeginWindow below, without a title, in the theme's window style.
        bool BeginWindow(ID windowLayoutID, ElementFlags flags = ElementFlags::WindowUserControlled | ElementFlags::WindowIsCentered, int monitorIndex = -1)
        {
            return BeginWindow(windowLayoutID, theme.windowStyleRef, LayoutOverride{}, flags, monitorIndex);
        }

        /// As the full BeginWindow below, without a title.
        bool BeginWindow(ID windowLayoutID, StyleRef styleRef, ElementFlags flags = ElementFlags::WindowUserControlled | ElementFlags::WindowIsCentered, int monitorIndex = -1)
        {
            return BeginWindow(windowLayoutID, styleRef, LayoutOverride{}, flags, monitorIndex);
        }

        /// As the full BeginWindow below, without a title, in the theme's window style.
        bool BeginWindow(ID windowLayoutID, LayoutOverride&& constraints, ElementFlags flags = ElementFlags::WindowUserControlled | ElementFlags::WindowIsCentered, int monitorIndex = -1)
        {
            return BeginWindow(windowLayoutID, theme.windowStyleRef, std::move(constraints), flags, monitorIndex);
        }

        /// As the full BeginWindow below, without a title.
        bool BeginWindow(ID windowLayoutID, StyleRef styleRef, LayoutOverride&& constraints, ElementFlags flags = ElementFlags::WindowUserControlled | ElementFlags::WindowIsCentered, int monitorIndex = -1)
        {
            return BeginWindow(windowLayoutID, "", styleRef, std::move(constraints), flags, monitorIndex);
        }


        /// An OS window, made the first time its ID is seen; build its content while this
        /// returns true. `flags` (ElementFlags::Window*) set how it behaves; monitorIndex is the
        /// monitor a new window opens on (-1: the one at its fixed position, else the primary).
        /// EndWindow is called either way.
        bool BeginWindow(ID windowLayoutID, std::string_view title, StyleRef styleRef, LayoutOverride&& constraints, ElementFlags flags = ElementFlags::WindowUserControlled | ElementFlags::WindowIsCentered, int monitorIndex = -1)
        {
            const bool open = OpenWindow(windowLayoutID, title, styleRef, std::move(constraints), flags, monitorIndex);
            m_windowOpen.push_back(open);
            return open;
        }

        /// Internal: the body of BeginWindow; call BeginWindow.
        bool OpenWindow(ID windowLayoutID, std::string_view title, StyleRef styleRef, LayoutOverride&& constraints, ElementFlags flags, int monitorIndex)
        {
            if (windowLayoutID == ID::Invalid())
            {
                ReportMisuse("GUIApplication: BeginWindow with an invalid ID (not shown)");
                return false;
            }

            // Closed by the user since last frame.
            if (windowManager->GetWindowState(windowLayoutID) == WindowState::Closing
                || windowManager->WasUserClosed(windowLayoutID))
            {
                return false;
            }
            if (!m_restoredWindows.empty())
                ApplyRestoredWindow(windowLayoutID, constraints, flags);

            if (monitorIndex == -1)
            {
                if (constraints.x.type == PositionType::Fixed &&
                    constraints.y.type == PositionType::Fixed)
                {
                    monitorIndex = windowManager->GetMonitorIndexAt(tachyon::int2{ .x = constraints.x.near, .y = constraints.y.near });
                } else
                    monitorIndex = windowManager->GetPrimaryMonitorIndex();
            }

            Element windowElement
            {
                .id           = windowLayoutID,
                .textID       = (title.size() == 0) ? TextID::Invalid : textSystem->RegisterText(windowLayoutID, title, styleRef, tachyon::ElementState::None),
                .styleRef     = styleRef,
                .monitorIndex = (int16_t)monitorIndex,
                .flags        = ElementFlags::IsWindow | flags
            };

            auto addResult = elementStorage.Add(std::move(windowElement),
                                                std::move(constraints));
            VERIFY(addResult.status);
            windowRegistry.BeginWindowScope(windowLayoutID, addResult.ref);
            VERIFY(elementStorage.BeginChildren());

            tabChainManager.BeginWindow(windowLayoutID);
            [[maybe_unused]] bool pushed = idManager.PushParent(windowLayoutID);
			assert(pushed); // windows are top-level, so this can't fail

            m_windowIdScopeStack.push_back(pushed);
            activeWindowID = windowLayoutID;
            return true;
        }

        /// Closes BeginWindow; called whether or not it returned true.
        void EndWindow()
        {
            if (m_windowOpen.empty())
            {
                ReportMisuse("GUIApplication: EndWindow without BeginWindow (ignored)");
                return;
            }
            const bool open = m_windowOpen.back();
            m_windowOpen.pop_back();
            if (open)
                CloseWindow();
        }

        ///@}

        /// A container's scope: its End runs when the scope leaves (or at End()). True when
        /// the container's content is to be built, as its Begin returned.
        ///
        ///     if (auto menu = app.Menu("File")) { ...items... }
        template<void (GUIApplication::*EndFn)()>
        class [[nodiscard]] Scope
        {
        public:
            /// Made by the scope functions below.
            Scope(GUIApplication& app, bool open) : m_app(&app), m_open(open) {}
            Scope(Scope&& other) noexcept : m_app(std::exchange(other.m_app, nullptr)), m_open(other.m_open) {}
            Scope(const Scope&)            = delete;
            Scope& operator=(const Scope&) = delete;
            Scope& operator=(Scope&&)      = delete;
            ~Scope() { End(); }

            /// Ends the container now instead of when the scope leaves.
            void End()
            {
                if (GUIApplication* app = std::exchange(m_app, nullptr))
                    (app->*EndFn)();
            }
            explicit operator bool() const { return m_open; }

        private:
            GUIApplication* m_app;
            bool            m_open;
        };

        /// @name Container scopes
        /// Scopes for the Begin / End pairs, taking the Begin's arguments.
        ///@{
        template<class... A> auto Window(A&&... a)           { return Scope<&GUIApplication::EndWindow>(*this, BeginWindow(std::forward<A>(a)...)); }
        template<class... A> auto GhostWindow(A&&... a)      { return Scope<&GUIApplication::EndGhostWindow>(*this, BeginGhostWindow(std::forward<A>(a)...)); }
        template<class... A> auto CursorGhostWindow(A&&... a){ return Scope<&GUIApplication::EndGhostWindow>(*this, BeginCursorGhostWindow(std::forward<A>(a)...)); }
        template<class... A> auto Menu(A&&... a)             { return Scope<&GUIApplication::EndMenu>(*this, BeginMenu(std::forward<A>(a)...)); }
        template<class... A> auto MenuBar(A&&... a)          { return Scope<&GUIApplication::EndMenuBar>(*this, BeginMenuBar(std::forward<A>(a)...)); }
        template<class... A> auto ContextMenu(A&&... a)      { return Scope<&GUIApplication::EndContextMenu>(*this, BeginContextMenu(std::forward<A>(a)...)); }
        template<class... A> auto Tooltip(A&&... a)          { return Scope<&GUIApplication::EndTooltip>(*this, BeginTooltip(std::forward<A>(a)...)); }
        template<class... A> auto Cached(A&&... a)           { return Scope<&GUIApplication::EndCached>(*this, BeginCached(std::forward<A>(a)...)); }
        template<class... A> auto Horizontal(A&&... a)       { return Scope<&GUIApplication::EndHorizontal>(*this, BeginHorizontal(std::forward<A>(a)...)); }
        template<class... A> auto Vertical(A&&... a)         { return Scope<&GUIApplication::EndVertical>(*this, BeginVertical(std::forward<A>(a)...)); }
        template<class... A> auto HorizontalWrap(A&&... a)   { return Scope<&GUIApplication::EndHorizontalWrap>(*this, BeginHorizontalWrap(std::forward<A>(a)...)); }
        template<class... A> auto VerticalWrap(A&&... a)     { return Scope<&GUIApplication::EndVerticalWrap>(*this, BeginVerticalWrap(std::forward<A>(a)...)); }
        template<class... A> auto Area(A&&... a)             { return Scope<&GUIApplication::EndArea>(*this, BeginArea(std::forward<A>(a)...)); }
        template<class... A> auto LabelGroup(A&&... a)       { return Scope<&GUIApplication::EndLabelGroup>(*this, BeginLabelGroup(std::forward<A>(a)...)); }
        template<class... A> auto ButtonGroup(A&&... a)      { return Scope<&GUIApplication::EndButtonGroup>(*this, BeginButtonGroup(std::forward<A>(a)...)); }
        template<class... A> auto ToggleGroup(A&&... a)      { return Scope<&GUIApplication::EndToggleGroup>(*this, BeginToggleGroup(std::forward<A>(a)...)); }
        template<class... A> auto Table(A&&... a)            { return Scope<&GUIApplication::EndTable>(*this, BeginTable(std::forward<A>(a)...)); }
        template<class... A> auto Row(A&&... a)              { return Scope<&GUIApplication::EndRow>(*this, BeginRow(std::forward<A>(a)...)); }
        template<class... A> auto ListView(A&&... a)         { return Scope<&GUIApplication::EndListView>(*this, BeginListView(std::forward<A>(a)...)); }
        template<class... A> auto GridView(A&&... a)         { return Scope<&GUIApplication::EndGridView>(*this, BeginGridView(std::forward<A>(a)...)); }
        template<class... A> auto TabBar(A&&... a)           { return Scope<&GUIApplication::EndTabBar>(*this, BeginTabBar(std::forward<A>(a)...)); }
        template<class... A> auto Toolbar(A&&... a)          { return Scope<&GUIApplication::EndToolbar>(*this, BeginToolbar(std::forward<A>(a)...)); }
        template<class... A> auto StatusBar(A&&... a)        { return Scope<&GUIApplication::EndStatusBar>(*this, BeginStatusBar(std::forward<A>(a)...)); }
        template<class... A> auto TitleBar(A&&... a)         { return Scope<&GUIApplication::EndTitleBar>(*this, BeginTitleBar(std::forward<A>(a)...)); }
        template<class... A> auto ReorderableGroup(A&&... a) { return Scope<&GUIApplication::EndReorderableGroup>(*this, BeginReorderableGroup(std::forward<A>(a)...)); }
        template<class... A> auto ReorderableItem(A&&... a)  { return Scope<&GUIApplication::EndReorderableItem>(*this, BeginReorderableItem(std::forward<A>(a)...)); }
        template<class... A> auto Disabled(A&&... a)         { return Scope<&GUIApplication::EndDisabled>(*this, BeginDisabled(std::forward<A>(a)...)); }
        template<class... A> auto Invalid(A&&... a)          { return Scope<&GUIApplication::EndInvalid>(*this, BeginInvalid(std::forward<A>(a)...)); }
        template<class... A> auto Selected(A&&... a)         { return Scope<&GUIApplication::EndSelected>(*this, BeginSelected(std::forward<A>(a)...)); }
        template<class... A> auto Indeterminate(A&&... a)    { return Scope<&GUIApplication::EndIndeterminate>(*this, BeginIndeterminate(std::forward<A>(a)...)); }
        template<class... A> auto DockingContainer(A&&... a) { return Scope<&GUIApplication::EndDockingContainer>(*this, BeginDockingContainer(std::forward<A>(a)...)); }
        template<class... A> auto DockingFrame(A&&... a)     { return Scope<&GUIApplication::EndDockingFrame>(*this, BeginDockingFrame(std::forward<A>(a)...)); }
        ///@}

        /// @name Boxes
        ///@{

        /// Internal: the body of EndWindow for an open window; call EndWindow.
        void CloseWindow()
        {
            tabChainManager.EndWindow();
            if (!m_windowIdScopeStack.empty() && m_windowIdScopeStack.back())
                (void)idManager.PopParent();
            if (!m_windowIdScopeStack.empty())
                m_windowIdScopeStack.pop_back();
            VERIFY(elementStorage.EndChildren());
            windowRegistry.EndWindowScope();
            activeWindowID = ID::Invalid();
            guiStateManager.Labels().ClearPendingLabel();
        }

        /// A plain box of a fixed size in pixels, in a style; textID is optional.
        void AddBox(ID id, int2 size, StyleRef styleRef, TextID textID = TextID::Invalid)
        {
            Element boxElement {};
            boxElement.id = id;
            boxElement.flags = ElementFlags::None;
            boxElement.styleRef = styleRef;
            boxElement.textID = textID;
            boxElement.state = guiStateManager.GetCurrentState(id);

            auto childB1 = elementStorage.Add(std::move(boxElement), LayoutOverride::FixedSize(size));
            VERIFY(childB1.status);
            VERIFY(windowRegistry.Add(childB1.ref));
        }

        /// As above, with the call site as the ID.
        void AddBox(int2 size, StyleRef styleRef, TextID textID = TextID::Invalid, std::source_location site = std::source_location::current())
        {
            AddBox(idManager.AllocateDynamicID(site), size, styleRef, textID);
        }

        /// As above, with text.
        void AddBox(ID id, int2 size, StyleRef styleRef, std::string_view text)
        {
            ElementState state = guiStateManager.GetCurrentState(id);
            auto childB1 = elementStorage.Add(Element
                                              {
                                                  .id = id,
                                                  .textID = textSystem->RegisterText(id, text, styleRef, state),
                                                  .styleRef = styleRef,
                                                  .flags = ElementFlags::None,
                                                  .state = state
                                              },
                                              LayoutOverride::FixedSize(size));
            VERIFY(childB1.status);
            VERIFY(windowRegistry.Add(childB1.ref));
        }

        /// As above, with an icon and text.
        void AddBox(ID id, int2 size, StyleRef styleRef, IconID iconID, std::string_view text)
        {
            ElementState state = guiStateManager.GetCurrentState(id);
            auto childB1 = elementStorage.Add(Element
                                              {
                                                  .id = id,
                                                  .textID = textSystem->RegisterText(id, iconID, text, styleRef, state),
                                                  .styleRef = styleRef,
                                                  .flags = ElementFlags::None,
                                                  .state = state
                                              },
                                              LayoutOverride::FixedSize(size));
            VERIFY(childB1.status);
            VERIFY(windowRegistry.Add(childB1.ref));
        }

        /// As above, sized to its content.
        void AddBox(ID id, StyleRef styleRef, IconID iconID, std::string_view text)
        {
            ElementState state = guiStateManager.GetCurrentState(id);
            auto childB1 = elementStorage.Add(Element
                                              {
                                                  .id = id,
                                                  .textID = textSystem->RegisterText(id, iconID, text, styleRef, state),
                                                  .styleRef = styleRef,
                                                  .flags = ElementFlags::None,
                                                  .state = state
                                              });
            VERIFY(childB1.status);
            VERIFY(windowRegistry.Add(childB1.ref));
        }

        /// A box with text, sized to its content, with the call site as the ID.
        void AddBox(StyleRef styleRef, std::string_view text, std::source_location site = std::source_location::current())
        {
            AddBox(idManager.AllocateDynamicID(site), styleRef, IconID::Invalid, text);
        }

        /// A fixed-size box with text, with the call site as the ID.
        void AddBox(int2 size, StyleRef styleRef, std::string_view text, std::source_location site = std::source_location::current())
        {
            AddBox(idManager.AllocateDynamicID(site), size, styleRef, text);
        }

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
        void RenderSettingsPanel(SettingsPanelState& state);

        ///@}

        /// @name Saved UI state
        /// The UI's state as JSON text, which the host stores where and when it likes. Name
        /// what to keep once, by keys that stay the same between runs; the named objects
        /// must outlive the naming:
        ///
        ///     PersistWindow("main", mainWindowID);         // position, size, mode
        ///     PersistDocking("dock", dockingLayout);       // panels by type, else title
        ///     PersistTable("assets", tableState, columns); // column widths and order, by header
        ///     PersistToolbars("toolbars", toolbarSides);   // items by debugName
        ///     PersistValue("zoom", zoom);                  // an app setting, if it wants
        ///     PersistDocuments("documents", windows);      // each main window's documents
        ///     PersistShortcuts("shortcuts", commandManager); // the shortcuts the user changed
        ///     PersistLayoutPresets("layouts", presets);    // saved layouts, file types' layouts
        ///
        /// RestoreUIState applies saved text: windows when they are next declared, the rest
        /// at once. What it doesn't know (keys, panels, columns) is skipped.
        ///@{

        /// Keeps the window's position, size and mode.
        void PersistWindow(std::string key, ID windowID);
        /// Keeps the layout's dock tree; panels are matched by type, else by title.
        void PersistDocking(std::string key, DockingLayout& layout);
        /// Keeps the table's column widths and order, matching columns by header.
        void PersistTable(std::string key, TableState& state, std::span<VirtualTableColumn> columns);
        /// Keeps each side's toolbar items, by debugName.
        void PersistToolbars(std::string key, std::span<std::vector<ToolbarItem>, kToolbarSideCount> sides);
        /// Keeps an app value.
        void PersistValue(std::string key, bool& value);
        /// As above, for an int.
        void PersistValue(std::string key, int& value);
        /// As above, for a float.
        void PersistValue(std::string key, float& value);
        /// As above, for a string.
        void PersistValue(std::string key, std::string& value);
        /// Keeps the documents of each main window that `windows` lists when the state is
        /// saved: their names, kinds and order, the active one, each one's dock tree, and the
        /// window's position, size and mode. The app makes them again (TakeSavedDocuments).
        void PersistDocuments(std::string key, std::function<std::vector<DocumentWindowRef>()> windows);
        /// Keeps the shortcuts that aren't the ones their commands were registered with,
        /// matching commands by mode name and description. Register the commands before
        /// RestoreUIState; ones it doesn't find keep their own.
        void PersistShortcuts(std::string key, CommandManager& commands);
        /// Keeps the layouts the user saved and the file types' layouts; the app adds its
        /// built-in ones itself, before or after RestoreUIState.
        void PersistLayoutPresets(std::string key, LayoutPresets& presets);
        /// Keeps each theme's variables, set with SetThemeVariable.
        void PersistThemeVariables(std::string key);
        /// The main windows of documents RestoreUIState read for `key`, in the order they were
        /// listed; empty when none were saved. Taking them clears them. Make each document with
        /// its panels, then RestoreDocumentLayout, and place each window with RestoreWindowPlace.
        std::vector<SavedDocumentWindow> TakeSavedDocuments(std::string_view key);
        /// Lays a document's panels out as saved, and gives them their own states back:
        /// - panels by type, else title; with several of one kind, the n-th in the saved tree
        ///   is the n-th the document has
        /// - a panel the saved tree names that the document hasn't (a second of a kind, say)
        ///   is made by `makePanel`, as for ApplyDockLayout; without it, it's left out
        /// - the document's panels the saved tree doesn't have go to its first leaf
        ///
        /// False (the layout stays) when it can't be read.
        bool RestoreDocumentLayout(Document& document, const SavedDocument& saved,
                                   const std::function<std::optional<ID>(std::string_view key)>& makePanel = {});
        /// Puts a window where `saved` was when it's next declared, as PersistWindow does
        /// (on its monitor, or the same place on another). Nothing when no place was saved.
        void RestoreWindowPlace(ID windowID, const SavedDocumentWindow& saved);
        /// A layout's dock tree as text, panels by type, else title, as a LayoutPreset keeps
        /// it; empty when it has none. Floating panels aren't in it.
        std::string  SaveDockLayout(const DockingLayout& layout) const;
        /// Lays a layout's panels out as `tree` (SaveDockLayout's text) says:
        /// - a panel it names that the layout hasn't is made by `makePanel`, given the panel's
        ///   type, else title; it creates the panel in layout.panels and returns its ID, or
        ///   nullopt to leave it out
        /// - with several of one kind in the tree, each is a panel of its own: the layout's
        ///   own first, then ones `makePanel` makes
        /// - panels it doesn't name are closed, as closing their tabs does
        ///
        /// False when the tree can't be read or has no panel left: the layout stays as it was.
        /// Call it outside the layout's Docking, e.g. before it in the frame.
        bool         ApplyDockLayout(DockingLayout& layout, std::string_view tree,
                                     const std::function<std::optional<ID>(std::string_view key)>& makePanel = {});
        /// The named state as JSON text.
        std::string  SaveUIState() const;
        /// Applies JSON text from SaveUIState. An error when it doesn't parse, isn't an object
        /// or was saved by a newer version.
        Result<void> RestoreUIState(std::string_view json);

        ///@}

    private:
        /// GUIApplicationInternals (gui_application_internal.h) re-exposes these to
        /// the library's own code and the tests.
        friend class GUIApplicationInternals;

        /// Segmented's body: `pick` writes a clicked segment's index to the caller's value.
        bool SegmentedImpl(ID id, int selected, std::span<const std::string_view> options,
                           std::function<void(int)> pick, LayoutOverride&& constraints);

        /// Cached scopes being rebuilt (BeginCached misses), innermost last.
        std::vector<ID>                            m_cacheRecordStack;

        /// This frame's input as seen by cached scopes; refreshed lazily once per frame.
        bool     m_keyboardPending = false;
        bool     m_tabPending      = false;
        uint64_t m_inputFlagsFrame = 0;
        void     RefreshCachedInputFlags();

        /// Registers a swatch claim with the enclosing cached scopes so hit frames can keep it alive.
        void NoteSwatchClaim(ID swatchID);
        /// A color style of `owner`'s own for a color the app gives (and may change any frame):
        /// changed in place while `owner` asks for it each frame, freed the frame after it
        /// doesn't. RegisterColorStyle would add an entry for every color it's ever given.
        VisualColorStyleIndex AppColorStyle(ID owner, color4f color);
        /// The text of the label just before the current control (empty without one).
        std::string PendingLabelText() const;
        /// As PendingLabelText, the text system's own, valid until the text changes.
        std::string_view PendingLabelTextView() const;
        /// How color swatches draw a color (the theme's checkerboard and alpha bar).
        struct ColorSwatchLook SwatchLook() const;

        /// Panel id -> its dock content (cached scope) id, for InvalidatePanel.
        RecentIDMap<tachyon::ID>                           m_panelContentIDs;

        /// Save-stack for nested BeginToolbar/EndToolbar.
        std::vector<const ControlStyles*> controlStylesStack;

        ID tooltipWindowID     { ID::Invalid() };
        ID contextMenuWindowID { ID::Invalid() };
        ID contextMenuTargetID { ID::Invalid() }; ///< element the context menu is attached to
        std::optional<int2> contextMenuScreenPos; ///< the right-click or OpenContextMenu point; else below the target
        bool m_contextMenuClaimed = false;   ///< a context menu opened this frame; the first one wins
        uint32_t m_contextMenuOpenings = 0;  ///< see ContextMenuOpenings
        ID tabDragGhostWindowID{ ID::Invalid() }; ///< ghost window of a drag (dock tab, document, payload) and the dock drop overlay

        FrameTimingSample frameTimingHistory[kFrameHistoryCount] = {};
        int               frameTimingHead = 0;           ///< next write slot

        /// Table drag state that persists across frames (defs in gui_table_types.h).
        ColumnDragState m_columnDrag{};
        TreeDropState   m_treeDropState{};

        // ---- ListView ID->index map (shared by every list view; cleared once per frame) ----
        // Filled by ListItem when dragDrop is on; valid in end-of-frame handlers via FindListItemIndex().
        std::unordered_map<tachyon::ID, int> m_listItemIndexByID;
        /// A BusyButton's width while it wasn't busy, kept while it is.
        RecentIDMap<int32_t> m_busyButtonWidths;
        /// A BackgroundTasks pill's popover: its window, and whether it's open.
        struct TasksPopover
        {
            tachyon::ID windowID = tachyon::ID::Invalid();
            bool        open     = false;
        };
        RecentIDMap<TasksPopover> m_tasksPopovers;
        /// A task's bar: the fill by its state, sliding while running with no value known.
        void TaskBar(ID id, const ProgressTask& task, StyleRef trackStyle, LayoutOverride&& constraints);
        /// A step's 16px glyph for `state`.
        void StepGlyph(ID id, TaskState state);


        /// Transient construction state (defs in gui_tree_grid_types.h), valid only between
        /// Begin*/End*. Handlers run later, so they must capture pointers, never read these.
        TreeViewState m_treeState{};
        GridViewState m_gridViewState;

        /// GridView rename lookup, shared by every grid view; cleared before construction.
        std::unordered_map<tachyon::ID, GridItemRenameInfo> m_gridItemRenameByID;


        /// Transient state of the VirtualTable being emitted (def in gui_table_types.h).
        std::optional<TableEmit> m_tableEmit;
        /// Emit states of outer tables while a table is built inside a cell, innermost last.
        std::vector<std::optional<TableEmit>> m_outerTableEmits;

        int CurrentCellCol() const
        {
            const int c = m_tableEmit->currentCol;
            assert(c < int(m_tableEmit->columnCount));
            return c;
        }

        TabBarState m_tabBarState;
        TabState    m_tabState;

        /// Enables the panels reachable from layout.root; called by BeginDockingContainer each frame.
        void EnableVisiblePanels(DockingLayout& layout);

        /// Transient, valid only between BeginDockingContainer / EndDockingContainer
        /// (def in gui_docking_types.h); handlers must capture pointers, not read this.
        DockingConstructionState m_dockingState;

        /// Docking layouts emitted this frame (cleared at frame start); used by
        /// SyncDockingScrollOffsets and cross-dock drop hit-testing.
        std::vector<DockingLayout*> m_dockingLayoutsThisFrame{};
        /// Panels closed this frame, kept until the next one starts (ClosePanel).
        std::vector<Panel> m_closedPanels;
        /// The controls with a command mode of their own (ClaimCommandMode), by their ID, and
        /// the frame each was last built in.
        struct CommandModeClaim { CommandMode mode; uint64_t frame; };
        std::unordered_map<ID, CommandModeClaim> m_commandModeClaims;
        uint64_t    m_commandModeFrame = 0;
        /// The mode a claim set, while it holds; Default when none does.
        CommandMode m_claimedCommandMode = CommandMode::Default;

        /// Toolbar docks emitted this frame, walked by SyncToolbarDockRects (type in controls_toolbar_dock.h).
        std::vector<struct ToolbarDockState*> m_toolbarDocksThisFrame{};

        /// After input dispatch: stores each selected panel's scroll offset so it survives a tab switch.
        void SyncDockingScrollOffsets();

        /// Snapshots each toolbar dock side's screen rect for next frame's drag hit-testing.
        void SyncToolbarDockRects();

        /// Uses last frame's tab-bar rects, so it works during construction.
        tachyon::DockNode* FindDockLeafTabBarCachedAtScreenPos(tachyon::int2 screenPos);

        std::vector<std::unique_ptr<FloatingDockWindow>> m_floatingDockWindows;

        /// The floating windows of `documents` (all of them when null).
        void EmitFloatingDockWindowsOf(const DocumentSet* documents);

        /// Document sets built this frame (cleared at frame start): ActivateDocumentOf, and the
        /// bars a dragged document drops on.
        std::vector<DocumentSet*> m_documentSetsThisFrame{};
        /// Shows the document of a set built this frame that owns `layout`; false when none does.
        bool ActivateDocumentOf(const DockingLayout* layout);
        /// A toast shown: what it says, when it came and went, and its elements' parent ID.
        struct ShownToast
        {
            ToastID   handle = 0;
            ToastDesc desc;
            ID        id = ID::Invalid();   ///< static, released when it's gone
            float     shownAt = 0.0f;       ///< frame time, seconds
            float     leftAt  = -1.0f;      ///< when it started going; negative while it stays
            float     shownFor = 0.0f;      ///< seconds it has been shown without the pointer over the stack
        };
        std::vector<ShownToast> m_toasts;
        ToastID     m_nextToast = 0;
        float       m_toastsTime = -1.0f;   ///< the frame time Toasts last ran at
        bool        m_toastsExpanded = false;   ///< "+N earlier" clicked: every toast shown
        /// Each window's status bar, and the frame time it was last built: the toasts sit above it.
        struct StatusBarSeen { ID id = ID::Invalid(); float builtAt = -1.0f; };
        std::unordered_map<ID, StatusBarSeen> m_statusBars;
        ID          m_toastStackID = ID::Invalid();
        bool        m_toastsBuilt  = false;   ///< built this frame: moved over its window after OnGUI

        DocumentDrag m_documentDrag;   ///< the document tab being dragged, if any
        std::vector<IntRect> m_documentBarRects;   ///< last frame's document bars, screen pixels
        std::optional<DocumentMove> m_documentMove;   ///< a drop, done at the next frame's start
        /// Moves or tears off the dropped document (m_documentMove); at frame start.
        void ApplyDocumentMove();
        /// After layout: each set's bar and tab rects, for next frame's drops.
        void SyncDocumentRects();
        /// The set whose bar is at `screenPos` (last frame's rects); null when none is.
        DocumentSet* FindDocumentBarAt(tachyon::int2 screenPos);

        /// Debug asserts for Begin*/End* stacks left unbalanced at frame end. Also used by the headless tests.
        void RegisterFrameHooks();   // per-frame stage hooks; Initialize (and test harnesses) call it
        void RegisterFrameBalanceChecks();
        /// API misuse (e.g. an End without its Begin): logged once, and the caller carries on.
        static void ReportMisuse(const char* message);
        /// The bodies of the conditional Begin / End pairs (the public ones keep the open stacks).
        bool OpenMenu(ID menuID, const GUIContent& content, StyleRef buttonStyle, StyleRef menuStyle, StyleRef itemStyle, LayoutOverride&& constraints);
        void CloseMenu();
        /// A tooltip's box: the plain one; a few lines; property help's, on the popup surface; an
        /// error's, on the popup surface with an error border.
        enum class TooltipBox : uint8_t { Plain, Lines, Help, Error };
        bool OpenTooltip(ID targetID, TooltipBox box = TooltipBox::Plain);
        /// A node socket's tooltip: its pin's name, type and value, and a wired input's source.
        void ShowPinTooltip(const NodeGraph& view, ID socketID, PropertyEndpoint pin, bool isOutput);
        /// Closes what OpenTooltip opened: the box and the window.
        void CloseTooltip();
        /// Text cut short, as last frame laid it out.
        struct CutShortText
        {
            ID      id = ID::Invalid();
            ID      windowID = ID::Invalid();  ///< the top-level window it's in
            int2    windowPos{};               ///< ... where that window was
            int2    at{};                      ///< where its text starts, at the top of its line
            int32_t width = 0;                 ///< its text (and an icon beside it) whole, on one line
            int32_t height = 0;                ///< its padding box's height; its text's, under an icon
            bool    textOnly = false;          ///< an icon above or below it stays out
            int16_t monitorIndex = -1;         ///< its window's monitor (the primary when unknown)
        };
        /// Before construction, from last frame's layout: the text in the tooltip's target (its
        /// own, or a part's under `mousePos`) that is cut short, by its own box or one around
        /// it. No id if none.
        CutShortText FindCutShortText(int2 mousePos) const;
        /// After OnGUI, when no other tooltip showed: the text found cut short, whole, right
        /// over itself.
        void ShowCutShortText();
        CutShortText m_cutShort{};
        /// FindCutShortText's walk of the target's elements, kept for its storage.
        mutable std::vector<ElementRef> m_cutShortWalk;
        /// GradientField(Gradient&)'s gradient as given and as edited, kept for their storage.
        GradientF m_gradientFieldGiven, m_gradientFieldEdited;
        bool OpenContextMenuWindow(ID targetID);
        bool OpenCached(ID id, StyleRef style, uint64_t signature, LayoutOverride&& constraints);
        static void ReportInvalidControlID(ID id);
        /// Adds `id` to the Tab order, unless it's disabled.
        void RegisterTabStop(ID id);
        /// SearchField, also giving the inner text field's ID.
        bool SearchField(ID id, std::string& value, const GUIContent& content, TextEditBehavior textEditBehavior, StyleRef style, LayoutOverride&& constraints, ID* outFieldID);
        /// A box that draws the border of the field inside it (a field with a caption or a
        /// unit): it takes the field's hover and focus, so its :hover / :focus rules show them.
        void BeginFieldBox(ID id, StyleRef style, LayoutOverride&& constraints);
        void EndFieldBox();

        /// Rebuilds the styles when a reload is pending or the main window's
        /// display scale changed. Runs before the managers begin their frame.
        void ApplyPendingStyleReload();
        /// EdgesField and CornersField: four sides with their captions and names, in order.
        bool BoxSidesField(ID id, uint16_t* const (&sides)[4], const std::string_view (&captions)[4],
                           const std::string_view (&names)[4], NumericFieldConfig<int32_t> config, LayoutOverride&& constraints);

        /// Requests the cursor for the mouse at `mousePosition` over `hoverID`: a link's own
        /// cursor over a link, else the element's (CSS cursor), the arrow while dragging.
        void UpdateMouseCursor(ID hoverID, ID hoverWindowID, int2 mousePosition);

        void OnRender(float elapsedTimeSecs);
        /// After EndFrame: starts the transitions of the elements whose hover, focus or press
        /// changed since the last call, and sets the propagated hover and focus.
        void FireStateTransitions(float elapsedTimeSecs);
        /// What FireStateTransitions saw last: hovered and focused (each with the ancestors
        /// that take their state), and pressed.
        struct TransitionsSeen
        {
            std::vector<ID> hover;
            std::vector<ID> focused;
            ID              active = ID::Invalid();
        };
        TransitionsSeen m_transitionsSeen;
        TransitionsSeen m_transitionsNow;   ///< FireStateTransitions' buffers, kept for their room
        /// The box style's CSS shadows (and the focus ring when `ring`), blended as the box is.
        void RenderBoxShadows(IntRect rectLayout, IntRect clipRectScreen, const TransitionState& ts, bool ring);
        /// One shadow layer around a box with corner `radius`; nothing for one hidden under it.
        void RenderShadowLayer(IntRect rectLayout, IntRect clipRectScreen, const VisualShadow& s, float radius);
        /// An invalid element's error halo, `grown` (0 to 1) of the way in; drawn before its box.
        void RenderInvalidHalo(IntRect rectLayout, IntRect clipRectScreen, const TransitionState& ts, float grown);
        /// An invalid element's error border, in its own border widths (at least one pixel) and
        /// corners; drawn over its box.
        void RenderInvalidBorder(IntRect rectLayout, IntRect clipRectScreen, const TransitionState& ts, IntRect snappedPx);
        /// The part of a box drawn with `ts` that its opaque background surely covers: inside its
        /// borders and corners, a little in from where it snaps to pixels. Empty when the
        /// background isn't opaque.
        IntRect OpaqueInterior(IntRect rectLayout, const TransitionState& ts) const;
        /// Whether `element`'s box, drawn with `ts`, draws nothing (StyleManager::IsBoxBlank),
        /// with no color or image of its own.
        bool IsBoxBlank(const Element& element, const TransitionState& ts) const;
        void OnFrame();
        Result<void> RecoverDevice();

        /// Change via RequestReloadTheme so the reload happens between frames.
        std::string m_resourceRoot;
        std::unique_ptr<IWindowBackend> m_osWindowBackend;     ///< wrapped by windowBackend
        ImageWindowBackend*  m_imageWindows    { nullptr };    ///< == windowBackend
        MouseButtons         m_injectedButtons { MouseButtons::None };
        int2 InjectedScreenPos(ID windowID, int2 pos, bool press = false);
        void InjectedFocus(ID windowID, bool press);
        AllocationHooks m_allocationHooks;
        std::unique_ptr<GraphicsContext> m_graphicsBackend;
        MouseButtons m_lastPhysicalButtons { MouseButtons::None };  ///< for SynthesizeMissingMouseEvents
        std::string ResourcePath(std::string_view path) const;   // relative paths resolve against m_resourceRoot
        std::string m_themePath     { "themes/dark.css" };
        bool        m_initialized = false;   ///< Initialize succeeded; Cleanup clears it
        bool        m_inFrame     = false;   ///< inside OnFrame (a frame can't run inside another)
        Result<void> m_themeReload {};

        /// Saved UI state: what the app named, and windows waiting for their saved rect.
        struct PersistedWindow   { std::string key; ID target; };
        struct PersistedDock     { std::string key; DockingLayout* target; };
        struct PersistedTable    { struct Target { TableState* state; std::span<VirtualTableColumn> columns; }; std::string key; Target target; };
        struct PersistedToolbars { std::string key; std::span<std::vector<ToolbarItem>, kToolbarSideCount> target; };
        struct PersistedValue    { using Target = std::variant<bool*, int*, float*, std::string*>; std::string key; Target target; };
        struct PersistedDocuments { std::string key; std::function<std::vector<DocumentWindowRef>()> target; };
        struct PersistedShortcuts { std::string key; CommandManager* target; };
        struct PersistedPresets   { std::string key; LayoutPresets* target; };
        struct RestoredWindow
        {
            IntRect    rect {};
            IntRect    monitor {};            ///< the bounds of the monitor it was on, when saved with them
            WindowMode mode = WindowMode::Normal;
            bool       hasMonitor  = false;
            bool       hasPosition = false;
            bool       rectDone    = false;
        };
        std::vector<PersistedWindow>   m_persistWindows;
        std::vector<PersistedDock>     m_persistDocks;
        std::vector<PersistedTable>    m_persistTables;
        std::vector<PersistedToolbars> m_persistToolbars;
        std::vector<PersistedValue>    m_persistValues;
        std::vector<PersistedDocuments> m_persistDocuments;
        std::vector<PersistedShortcuts> m_persistShortcuts;
        std::vector<PersistedPresets>   m_persistPresets;
        std::vector<std::string>        m_persistThemeVariables;   ///< PersistThemeVariables' keys
        /// Read by RestoreUIState, until the app takes them (TakeSavedDocuments).
        std::unordered_map<std::string, std::vector<SavedDocumentWindow>> m_savedDocuments;
        std::unordered_map<ID, RestoredWindow> m_restoredWindows;
        void ApplyRestoredWindow(ID windowID, LayoutOverride& constraints, ElementFlags& flags);
        /// Moves a restored rect onto the monitor it was saved on, or the same place on another.
        void PlaceOnSavedMonitor(RestoredWindow& restored) const;
        int32_t      m_cursorSize  = 0;   ///< the OS cursor's, in pixels (0: unknown); read with the styles
        /// Begin/End contract: whether each open BeginWindow / BeginMenu (and BeginContextMenu)
        /// / BeginTooltip / BeginCached scope is showing; its End pops it.
        std::vector<bool> m_windowOpen, m_menuOpen, m_tooltipOpen, m_cachedOpen;
        bool m_nextMenuIsDropdown = false;   ///< BeginDropdownMenu's trigger isn't a menu-bar item
        /// The disabled, selected and invalid scopes around each open tooltip, set aside while
        /// it's built (OpenTooltip) and put back when it's closed.
        std::vector<ConstructionScopes> m_tooltipScopes;
        /// The same for each open menu (BeginMenu, BeginContextMenu): its items aren't
        /// selected or disabled for what the menu is built inside (a selected tab's).
        std::vector<ConstructionScopes> m_menuScopes;
        /// The theme that last loaded, for a reload that fails to fall back to.
        std::string m_loadedThemePath;
        float       m_loadedFontScale { 1.0f };
        std::optional<AccentColors> m_accent;         ///< SetAccent's; none: the palette's own
        std::optional<AccentColors> m_loadedAccent;   ///< the one the loaded theme has
        /// SetThemeVariable's, by the theme's path (lexically normal, with forward slashes).
        std::map<std::string, ThemeVariableOverrides, std::less<>> m_themeVariables;
        /// The theme loaded's, made when there are none.
        ThemeVariableOverrides& ThemeVariables();
        /// CurveEditor's channel tree and frame ruler, for views with paths and fps.
        void CurveTree(CurveViewRef view);
        void CurveRuler(CurveViewRef view);
        /// A theme's path as m_themeVariables keys it: backslashes as forward slashes, then
        /// lexically normal, so one theme written two ways is one key on every platform.
        static std::string ThemePathKey(std::string_view themePath);
        /// When to load the theme again after a color was shown at once; negative for never.
        double                      m_themeReloadAt = -1.0;
        /// How long a color must stay unchanged before the theme loads again.
        static constexpr double     kThemeSettleSecs = 0.4;
        std::vector<std::string> m_styleFiles { "styles.css" };
        float       m_globalFontScale { 1.0f };
        float       m_uiScale { 1.0f };
        std::optional<bool> m_reducedMotion;   ///< set by SetReducedMotion; else the OS's
        WheelMode   m_wheelMode = DefaultWheelMode();

        /// A theme switch crossfades: each window's last frame in the old theme, drawn over the
        /// new one and fading out over kThemeCrossfadeSecs.
        struct ThemeCrossfade
        {
            ID         window = ID::Invalid();
            tachyon::Image* image = nullptr;
            ImageIndex index  = ImageIndex::Invalid;
        };
        static constexpr float kThemeCrossfadeSecs = 0.2f;
        std::vector<ThemeCrossfade> m_crossfades;
        float                       m_crossfadeStart = 0.0f;           ///< frame clock seconds
        VisualBoxStyleIndex         m_crossfadeStyle = VisualBoxStyleIndex::Invalid; ///< a borderless box filled by its texture
        /// Reads each window's last frame, before a theme switch replaces its styles.
        void CaptureThemeCrossfade();
        /// Releases the captured frames.
        void EndThemeCrossfade();
        float       m_displayScale { 1.0f };
        FrameClock  m_frameClock;   ///< animation time, snapped to the refresh while vsync-locked
        bool        m_themeReloadPending { false };

        // ---- Redrawing only when needed (SetRedrawMode) ----
        RedrawMode     m_redrawMode     = RedrawMode::WhenNeeded;
        RedrawRequests m_redrawRequests;                 ///< RequestRedraw, RequestRedrawIn
        bool           m_moreFrames     = true;          ///< the last frame asks for another: something animates, or its draws changed
        uint64_t       m_seenEvents     = 0;             ///< the backend's event count when the last frame began
        int64_t        m_timerAt        = INT64_MAX;     ///< the library's next timer (a tooltip's delay), steady-clock ns
        float          m_buildTimerAt   = INFINITY;      ///< ScheduleFrameAt during this build, frame-clock seconds
        int64_t        m_frameTickNanos = 0;             ///< steady-clock ns the frame clock last ticked at
        bool           m_paceFrames     = false;         ///< Run is the loop: PresentFrame paces frames to the display
        std::thread::id m_uiThread;                      ///< Initialize's: a request from any other wakes the backend
        VsyncLock      m_vsyncLock;                      ///< whether presents wait for the vsync
        /// In PresentFrame under Run: when the frame took less than a refresh period of `hz`
        /// (present didn't wait for vsync), sleeps the rest of it (FramePaceWaitSeconds).
        void PaceFrame(float hz);
        /// The rate the frame clock snaps to: the windows' common refresh rate while presents
        /// are locked to the vsync; 0 (the wall clock) otherwise.
        float AnimationRefreshRate() const;
        /// A frame at frame-clock time `frameSecs`, for a control that changes by itself later
        /// (a toast hiding). Call while building.
        void ScheduleFrameAt(float frameSecs) { m_buildTimerAt = std::min(m_buildTimerAt, frameSecs); }
        /// After the build: whether something asks for another frame, and the library's next timer.
        void NoteFrameNeeds(float elapsedTimeSecs);

        tachyon::ElementRef RegisterElementInternal(tachyon::Element&& element, LayoutOverride&& constraints, bool updateState = true);

        /// Invalidates the scopes under the cursor and, on key input, the focused one.
        /// Call after hit-testing, before dispatch.
        void        InvalidateCachedScopesForInput(ID overID);
        /// The PropagatesDescendantState ancestors of `leafID`'s element, innermost first.
        static std::vector<ID> CollectPropagatedAncestors(const ElementStorage& storage, ID leafID);
        /// The same into `out`, reusing its room.
        static void CollectPropagatedAncestors(const ElementStorage& storage, ID leafID, std::vector<ID>& out);
        /// Before construction: a tooltip or context menu on an element that takes its parts'
        /// states (PropagatesDescendantState) is for those parts too. Also notes the target's
        /// text cut short (FindCutShortText), with the pointer at `mousePos`.
        void NoteTargetAncestors(int2 mousePos);
        /// Before construction: the element an open context menu was opened on, which looks
        /// hovered until the menu closes (InteractionState::SetMenuOwnerID).
        void NoteContextMenuOwner();
        /// What the tooltip follows the pointer to: the hovered element, else a disabled one.
        ID TooltipHoverID() const
        {
            const ID hovered = guiStateManager.Interaction().GetHoveredID();
            return hovered != ID::Invalid() ? hovered : guiStateManager.Interaction().GetHoveredDisabledID();
        }
        /// Rebuilds, next frame, the cached scopes `id` is in.
        void        InvalidateCachedScopesAbove(ID id);
        /// As InvalidateCachedScopesAbove, from layout: this frame's capture would clear it, so
        /// it applies after the frame is drawn.
        void        RebuildCachedScopesAbove(ID id) { m_cacheRebuildRequests.push_back(id); }
        std::vector<ID> m_cacheRebuildRequests;

        /// Internal: called by the docking each frame.
        void        NotePanelContentID(ID panelId, ID contentID) { m_panelContentIDs[panelId] = contentID; }
        /// At Cleanup: gives back the static IDs the application made for itself (its popup,
        /// tooltip, menu and picker windows, toasts) and closes its torn-off panel windows.
        void        ReleaseOwnIDs();
        /// Destroys every panel of `layout`, as ClosePanel does each, leaving its tree.
        void        ErasePanels(DockingLayout& layout);
        /// Sets the command mode from the claims (ClaimCommandMode) the focus is within, before
        /// the frame's input is handled; drops claims no longer built that the focus isn't in.
        void        ApplyClaimedCommandMode();
        /// Hands the frame's input to the element handlers, then calls onChanged of the docked
        /// panels the user acted in.
        void        DispatchInput(ID overID);
        /// The elements the user acts on with this frame's input: under the pointer and the
        /// one holding it for a press, a release, a drag or the wheel; the focused one for keys
        /// and text. None for the pointer only moving.
        std::vector<ID> ActedOnIDs(ID overID) const;
        /// Calls onChanged of each docked panel holding one of `actedOn`, once each.
        void        ReportChangedPanels(std::vector<ID> actedOn);

        /// Set by RenderNodeView around each renderBody; Start elsewhere.
        TextAlign nodeRowTextAlign = TextAlign::Start;

        /// When > 0, a Field() in a node row grows to fill the body with this minimum width.
        /// Set by RenderNodeView around each renderBody; 0 elsewhere.
        int32_t nodeRowFieldMinWidth = 0;

        bool BeginDockingFrame();
        void EndDockingFrame();

        ID activeWindowID { ID::Invalid() };
        std::vector<bool> m_windowIdScopeStack;

        /// The node view's breadcrumb, zoom controls and minimap, over its canvas.
        void EmitNodeViewOverlays(NodeViewRef view, ID canvasID);

        /// Each window's title bar, from its last BeginTitleBar / EndTitleBar.
        struct TitleBarInfo { ID barID = ID::Invalid(); ID maximizeID = ID::Invalid(); std::vector<ID> captions; };
        RecentIDMap<TitleBarInfo> m_titleBars;
        std::vector<ID> m_titleBarStack;    ///< bar IDs between BeginTitleBar and EndTitleBar
        std::vector<ID> m_titleBarCaptions; ///< controls in the open title bar whose background drags the window
        std::unordered_set<ID> m_closeRequests;   ///< ConfirmClose windows whose title-bar close was clicked
        /// The suggestion list of CommandSearch and AutocompleteField: rows in a popup under
        /// `anchorID` that leaves the keyboard with the field, at least `minWidth` wide. A
        /// click on row i calls onPick(i).
        struct SuggestionRow { IconID icon = IconID::Invalid; std::string_view text; std::string_view trailing; };
        static constexpr int kMaxSuggestions = 12;
        void SuggestionPopup(ID windowID, ID anchorID, std::span<const SuggestionRow> rows, int current,
                             bool reserveIcon, int32_t minWidth, std::function<void(int)> onPick);
        /// AutocompleteField's state between frames, by field ID.
        struct AutocompleteState
        {
            ID      listWindowID = ID::Invalid();
            int     current      = -1;      ///< highlighted suggestion, -1 for none
            bool    dismissed    = false;   ///< list closed until the text changes or the field is clicked
            bool    picked       = false;   ///< a suggestion went into the value since the last call
            int32_t width        = 0;       ///< the field's width last frame, for the list's
        };
        RecentIDMap<AutocompleteState> m_autocomplete;
        /// Popup windows of state that went (RecentIDMap): closed, their static IDs released a
        /// few frames later, once the windows are gone.
        struct RetiredWindow { ID id = ID::Invalid(); uint32_t framesLeft = 0; };
        std::vector<RetiredWindow> m_retiredWindows;
        /// Once per frame: drops the per-ID state of controls no longer built.
        void PruneStaleControlState();

        /// A popup that isn't a menu (the command search's list) and closes on a press outside
        /// its elements: they take no focus, so the press may not move it away from them.
        struct PressOutsideWatch { ID inside[2]; std::function<void()> onPressOutside; };
        std::vector<PressOutsideWatch> m_pressOutsideWatches;   ///< this frame's, from construction
        void CloseOnPressOutside(ID inside, ID alsoInside, std::function<void()> onPressOutside)
        { m_pressOutsideWatches.push_back({ { inside, alsoInside }, std::move(onPressOutside) }); }
        void RunPressOutsideWatches();
        /// After dispatch: offers a drag from another application to the element under the
        /// pointer in the window it's over (by `input`'s hit test) and up, and its drop; then
        /// gives a drop none took to the file drop handler. Redraws the drop target, of either
        /// kind of drag, where it was and where it is.
        void DispatchFileDrops(const FrameInput& input);
        /// The first element from `overID` up whose handler takes `type`; Invalid when none does.
        ID   OfferFileDrop(EventType type, ID overID, int2 screenPos, const FileDrop* drop);
        ID   m_fileDragTargetID = ID::Invalid();
        ID   m_drawnDropTargetID = ID::Invalid();   ///< DropTargetID as the cached scopes last drew it
        std::vector<FileDrop> m_heldFileDrops;   ///< dropped on a cached scope drawn from its capture: offered next frame
        std::function<void(const FileDrop&)> m_fileDropHandler;
        std::vector<TextStyle> m_mnemonicStyles;  ///< this frame's underlined mnemonic letters (MessageDialog)
        /// Windows dimmed under a modal dialog, by window ID: fading in while wanted, out after.
        struct ScrimFade { float amount = 0.0f; bool wanted = false; VisualColorStyleIndex color = VisualColorStyleIndex::Invalid; };
        std::unordered_map<ID, ScrimFade> m_scrims;
        float m_scrimTime = -1.0f;
        void DrawScrims(float now);
        /// Render: AddCustomDrawAfter owners waiting for the walk to pass their subtree.
        struct PendingAfterDraw { uint32_t endIdx; ElementRef owner; };
        std::vector<PendingAfterDraw> m_pendingAfterDraws;
        /// A control in the open title bar whose own background is caption (e.g. a tab strip).
        void TitleBarCaption(ID id) { m_titleBarCaptions.push_back(id); }
        void DockFloatingWindow(FloatingDockWindow& fw);

        /// Popup content for ColorField / GradientField.
        void EmitColorPicker(tachyon::color4f& outColor, bool allowHDR);
        /// The editor's body, on its working copy, which it writes to `outGradient`.
        void EmitGradientEditor(tachyon::GradientF& outGradient);
        /// GradientField on a GradientF; `gradient8` is the Gradient it stands for, which limits
        /// the editor to its stops and colors (null for a GradientF field). `cancelled` when the
        /// editor's Cancel put the gradient back this frame.
        bool GradientFieldCore(ID id, tachyon::GradientF& value, const tachyon::Gradient* gradient8,
                               bool& cancelled, StyleRef style, LayoutOverride&& constraints);

        /// Column-boundary sizers for [colStart, colEnd), anchored to each header cell's right edge.
        /// skipDragged leaves out the dragged column's sizer; EmitDraggedColumnOnTop emits it last.
        void EmitColumnSizers(TableEmit& emit, int colStart, int colEnd,
                              bool skipDragged = false);
        /// 1px column dividers for headerless tables, which have no sizers.
        void EmitColumnSeparators(TableEmit& emit, int colStart, int colEnd);
        /// Full-height strips for columns with columnBackground: above the row backdrops, below the cells.
        void EmitColumnBackgrounds(TableEmit& emit, int colStart, int colEnd);

        /// followTail, run from the body section's post-layout hook (final viewport/content height).
        void UpdateTableFollowTail(TableState& state, int32_t viewportH, int32_t contentH);
        void ScrollTableSectionsToBottom(TableState& state);
        /// 1px separator between adjacent frozen sections.
        void EmitTableSectionSeparator();

        /// Adds column c's reorder-drag X offset while a drag is live.
        tachyon::LayoutOverride ApplyColumnDragOffsetX(tachyon::LayoutOverride lo,
                                                   const TableEmit& emit, int c) const
        {
            if (emit.dragActive)
                lo = std::move(lo).PositionX(tachyon::PositionConstraintAxis::Relative(emit.columns[c].internal.dragOffsetX));
            return lo;
        }
        /// Mirrors Y across the left/mid/right bodies and X to the mid header; absent sections have invalid IDs.
        void MirrorTableScroll(TableState* state);
        /// `gridCol` is section-local. `sectionMin/Max` are the inclusive global columns
        /// the reorder drag may move this header within.
        void EmitTableHeaderCell(TableEmit& emit, tachyon::ID tableID, int c, int16_t gridCol,
                                 bool isStretchTrack, int sectionMin, int sectionMax,
                                 int effectiveSortCol, IconID sortIcon);
        /// Header cells go into row 0 of the section's body grid, StickyY-pinned to the top.
        void EmitTableHeaderSection(TableEmit& emit, tachyon::ID tableID,
                                    int colStart, int colEnd, bool lastColIsStretch,
                                    int effectiveSortCol, IconID sortIcon);
        /// Stretch for Stretch columns and the middle section's last column; fitContent
        /// forces Fixed (fit-content sections have no leftover space to absorb).
        GridTrack ComputeSectionColumnTrack(const TableEmit& emit, int c, int colEnd,
                                            bool isMiddle, bool fitContent = false) const;
        /// Follow with the row loop and CloseTableBodySection. `sampleViewport` records the
        /// viewport size for next frame (primary section only).
        void OpenTableBodySection(TableEmit& emit, tachyon::ID sectionID, tachyon::StyleRef sectionStyle,
                                  tachyon::LayoutOverride&& layout, bool sampleViewport);
        /// Emits sizers and the section's H scrollbar (the rightmost section also gets the
        /// shared V scrollbar). suppressHorzScrollbar is for fit-content sections.
        void CloseTableBodySection(TableEmit& emit,
                                   tachyon::ID sectionBodyID, bool emitVerticalScrollbar,
                                   bool suppressHorzScrollbar = false);
        /// Row loop for an open body section: spacers for off-screen rows, backdrop + cells for visible ones.
        void EmitVirtualBodyRows(TableEmit& emit,
                                 int colStart, int colEnd,
                                 int totalRowCount, int32_t actualRowHeight,
                                 int firstVisible, int lastVisible,
                                 tachyon::ID rowsRangeID,
                                 bool isLastSection);

        /// Emits the dragged column (cells, header, sizer) last so it paints on top.
        /// Only when emit.dragActive and draggedCol is in [colStart, colEnd).
        void EmitDraggedColumnOnTop(TableEmit& emit, tachyon::ID tableID,
                                    int colStart, int colEnd,
                                    int firstVisible, int lastVisible,
                                    tachyon::ID rowsRangeID,
                                    bool lastColIsStretch,
                                    int effectiveSortCol, IconID sortIcon);
        /// Cell emitters for Cell() / TreeCell(), into the open body section.
        void EmitDirectCellText(const VirtualTableColumn& column, TableEmit& emit,
                                tachyon::ID cellID, tachyon::ElementState cellState, tachyon::ElementFlags cellFlags,
                                tachyon::StyleRef cellStyleRef, tachyon::EventHandler cellHandler,
                                tachyon::TextID textID,
                                int colIdx, int colStart, int16_t gridRow);
        void EmitDirectCellCustom(const VirtualTableColumn& column, TableEmit& emit,
                                  tachyon::ID cellID, tachyon::ElementState cellState, tachyon::ElementFlags cellFlags,
                                  tachyon::StyleRef cellStyleRef, tachyon::EventHandler cellHandler,
                                  bool cellSelected,
                                  std::function<void()> emit_fn,
                                  int colIdx, int colStart, int16_t gridRow);
        /// Returns the cell's element.
        tachyon::ElementRef EmitDirectCellTree(const VirtualTableColumn& column, TableEmit& emit,
                                tachyon::ID cellID, tachyon::ElementState cellState, tachyon::ElementFlags cellFlags,
                                tachyon::StyleRef cellStyleRef, tachyon::EventHandler cellHandler,
                                bool cellSelected,
                                tachyon::TextID textID,
                                int treeDepth, TreeOpenRef treeIsOpen, IconID treeIcon,
                                uint32_t treeAncestorMask, bool treeIsLastSibling,
                                std::string* treeRenameBuffer, bool treeRenameActive,
                                tachyon::ID treeBodyID, bool reserveExpander,
                                int colIdx, int colStart, int16_t gridRow);
        /// One element spanning [colStart, colEnd) at gridRow.
        void EmitDirectRowBackdrop(tachyon::ID rowID, int16_t gridRow,
                                   int colStart, int colEnd,
                                   tachyon::ElementState backdropState,
                                   tachyon::ElementFlags backdropFlags,
                                   tachyon::StyleRef rowStyle,
                                   tachyon::EventHandler backdropHandler,
                                   TableState* tableState,
                                   bool isLastSection);
        /// Invisible row of `height` pixels at gridRow.
        void EmitDirectRowSpacer(int16_t gridRow,
                                 int colStart, int colEnd, int32_t height);
        /// Row-mode backdrop MouseDown handler, shared by all rows (the row comes from the event id):
        /// selection, double-click toggle, rename start.
        tachyon::EventHandler BuildRowBackdropHandler(TableState* state,
                                                  tachyon::ID containerID);
        /// Focus on click, scroll routing to the middle body, keyboard navigation.
        tachyon::EventHandler BuildTableContainerHandler(TableState* state,
                                                     tachyon::ID containerID);

        /// Tree/list item construction helpers (OnGUI only, not from handlers).
        bool IsTreeItemSelected(tachyon::ID id, int itemIndex) const;
        tachyon::TextID TreeItemRegisterText(tachyon::ID id, std::string_view text, IconID icon, StyleRef style, tachyon::ElementState state);
        void TreeItemRowCustomDraw(const tachyon::ElementRef& rowRef, bool hasArrow, tachyon::ID rowID);
        tachyon::EventHandler MakeTreeRowDragDropHandler(tachyon::ID rowID, bool rowHasChildren, ItemDragDropConfig* dd, bool* isOpen = nullptr);
        bool TreeItemRenameCheck(tachyon::ID bodyID, std::string* renameBuffer, StyleRef textStyle);

        struct TreeClickState { tachyon::ID lastClickID = tachyon::ID::Invalid(); int64_t lastClickTimeNanos = 0; };

    };

    /// @}
} // namespace tachyon
