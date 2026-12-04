#include <gui_docking/gui_docking.h>
#include <gui_docking/gui_docking_internal.h>

#include <gui_core/text/gui_text_system.h>

#include <span>
#include <string>

namespace tachyon::docking
{
    namespace
    {
        // A Lucide shape (ISC), 24-unit strokes with round caps, in one neutral grey so it draws
        // as a mask in the color of where it's shown; as the theme registers its own.
        IconID RegisterIcon(ITextSystem* textSystem, const char* name, const char* shapes)
        {
            if (!textSystem)
                return IconID::Invalid;
            const std::string svg = std::string(R"(<svg viewBox="0 0 24 24" xmlns="http://www.w3.org/2000/svg" fill="none" stroke="#909090" )"
                                                R"(stroke-width="2" stroke-linecap="round" stroke-linejoin="round">)") + shapes + "</svg>";
            const std::string fullName = std::string("tachyon/") + name;
            return textSystem->RegisterIconFromSVG(fullName.c_str(), svg.data(), svg.size());
        }
    }

    void Styles::Load(GUIApplication& app)
    {
        GUITheme& theme = app.theme;
        dockWindowStyleRef = theme.GetStyle("dock-window");
        dockWindowLeafStyleRef = theme.GetStyle("dock-window-leaf");
        dockWindowPanelStyleRef = theme.GetStyle("dock-window-panel");
        dockWindowBodyStyleRef = theme.GetStyle("dock-window-body");
        documentsStyleRef = theme.GetStyle("documents");
        documentBarStyleRef = theme.GetStyle("document-bar");
        documentRowStyleRef = theme.GetStyle("document-row");
        documentTabBarStyleRef = theme.GetStyle("document-tab-bar");
        documentTabStyleRef = theme.GetStyle("document-tab");
        documentNameStyleRef = theme.GetStyle("document-name");
        documentExtensionStyleRef = theme.GetStyle("document-extension");
        documentMarkStyleRef = theme.GetStyle("document-mark");
        documentCloseStyleRef = theme.GetStyle("document-close");
        documentDirtyStyleRef = theme.GetStyle("document-dirty");
        documentLineStyleRef = theme.GetStyle("document-line");
        documentNewStyleRef = theme.GetStyle("document-new");
        documentListStyleRef = theme.GetStyle("document-list");
        titleBarDocumentsStyleRef = theme.GetStyle("title-bar-documents");
        dockContainerStyleRef = theme.GetStyle("dock-container");
        dockContainerMainStyleRef = theme.GetStyle("dock-container-main");
        dockSplitHorzStyleRef = theme.GetStyle("dock-split-horz");
        dockSplitVertStyleRef = theme.GetStyle("dock-split-vert");
        dockSizerHorzStyleRef = theme.GetStyle("dock-sizer-horz");
        dockSizerVertStyleRef = theme.GetStyle("dock-sizer-vert");
        dockLeafStyleRef = theme.GetStyle("dock-leaf");
        dockContentStyleRef = theme.GetStyle("dock-content");
        dockIcon = RegisterIcon(app.textSystem, "dock", R"(<path d="M3 5h18v14H3ZM15 5v14M8 12h4M10 10l2 2-2 2"/>)");
        // The document list's trigger draws its text and arrow in parts of its own.
        theme.RegisterDropdownParts(documentListStyleRef, "document-list");
    }

    Context& Prepare(GUIApplication& app, Context& context)
    {
        if (context.stylesGeneration != app.StylesGeneration())
        {
            context.styles.Load(app);
            context.stylesGeneration = app.StylesGeneration();
        }
        return context;
    }

    const Styles& GetStyles(GUIApplication& app, Context& context) { return Prepare(app, context).styles; }

    void Install(GUIApplication& app, Context& context)
    {
        app.OnFrameStage(FrameStage::PreConstruct, [&app, &context] { BeginFrame(app, context); });
        app.OnFrameStage(FrameStage::PostInput, [&app, &context] { EndFrame(app, context); });
        app.OnFrameStage(FrameStage::EndFrame, [&context]
        {
            context.panelContentIDs.EndFrame();
            // A container left open: reported and closed, and the next frame starts clean.
            if (context.dockingState.containerID != ID::Invalid())
            {
                GUIApplication::ReportMisuse("docking: unbalanced BeginDockingContainer/EndDockingContainer at end of frame (closed)");
                context.dockingState = {};
            }
        });
        app.OnInputDispatched([&app, &context](std::span<const ID> actedOn) { ReportChangedPanels(app, context, actedOn); });
        // The panels go before their styles do; layoutsThisFrame still holds last frame's
        // layouts here, and the visible panels come back next frame.
        app.OnBeforeStylesCleared([&app, &context]
        {
            for (DockingLayout* layout : context.layoutsThisFrame)
                if (layout) DisableAllPanels(app, context, *layout);
        });
    }

    void Cleanup(GUIApplication& app, Context& context)
    {
        // Torn-off windows: their panels are hidden and destroyed with them, and their IDs and
        // trees' go back.
        while (!context.floatingDockWindows.empty())
            CloseFloatingDockWindow(app, context, context.floatingDockWindows.size() - 1);
        context.closedPanels.clear();   // what they hold goes before the graphics it may use
    }

    void NotePanelContentID(GUIApplication&, Context& context, ID panelId, ID contentID) { context.panelContentIDs[panelId] = contentID; }

    void InvalidatePanel(GUIApplication& app, Context& context, ID panelId)
    {
        if (const ID* contentID = context.panelContentIDs.Find(panelId))
            app.Invalidate(*contentID);
    }

    void CreatePanel(GUIApplication&, Context&, std::unordered_map<tachyon::ID, Panel>& panels, ID id, std::string title, tachyon::IconID icon,
                     std::function<void()> onPanelGUI,
                     std::string panelType,
                     std::function<void()> onEnable,
                     std::function<void()> onDisable)
    {
        panels[id] = Panel{
            .id         = id,
            .title      = std::move(title),
            .icon       = icon,
            .panelType  = std::move(panelType),
            .onPanelGUI = std::move(onPanelGUI),
            .onEnable   = std::move(onEnable),
            .onDisable  = std::move(onDisable),
        };
    }
}
