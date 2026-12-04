#pragma once

// Not installed: docking's helpers shared between its files.

#include <gui_docking/gui_docking.h>

#include <span>

namespace tachyon::docking
{
    /// `context`, with its styles looked up again when the app's styles loaded since.
    Context& Prepare(GUIApplication& app, Context& context);
    /// Notes the content element (cached scope) of a docked panel, for InvalidatePanel.
    void NotePanelContentID(GUIApplication& app, Context& context, ID panelId, ID contentID);
    /// Calls onChanged of each docked panel holding one of `actedOn`, once each.
    void ReportChangedPanels(GUIApplication& app, Context& context, std::span<const ID> actedOn);
    /// Before the frame is built: what last frame left (closed panels, a dropped document).
    void BeginFrame(GUIApplication& app, Context& context);
    /// After the frame's input: scroll offsets and the document bars' rects, for next frame.
    void EndFrame(GUIApplication& app, Context& context);

    /// Enables the panels reachable from layout.root; called by BeginDockingContainer each frame.
    void EnableVisiblePanels(GUIApplication& app, Context& context, DockingLayout& layout);
    /// After input dispatch: stores each selected panel's scroll offset so it survives a tab switch.
    void SyncDockingScrollOffsets(GUIApplication& app, Context& context);
    /// Uses last frame's tab-bar rects, so it works during construction.
    DockNode* FindDockLeafTabBarCachedAtScreenPos(GUIApplication& app, Context& context, tachyon::int2 screenPos);
    /// The floating windows of `documents` (all of them when null).
    void EmitFloatingDockWindowsOf(GUIApplication& app, Context& context, const DocumentSet* documents);
    /// Shows the document of a set built this frame that owns `layout`; false when none does.
    bool ActivateDocumentOf(GUIApplication& app, Context& context, const DockingLayout* layout);
    /// Moves or tears off the dropped document (Context::documentMove); at frame start.
    void ApplyDocumentMove(GUIApplication& app, Context& context);
    /// After layout: each set's bar and tab rects, for next frame's drops.
    void SyncDocumentRects(GUIApplication& app, Context& context);
    /// The set whose bar is at `screenPos` (last frame's rects); null when none is.
    DocumentSet* FindDocumentBarAt(GUIApplication& app, Context& context, tachyon::int2 screenPos);
    /// Destroys every panel of `layout`, as ClosePanel does each, leaving its tree.
    void        ErasePanels(GUIApplication& app, Context& context, DockingLayout& layout);
    void DockFloatingWindow(GUIApplication& app, Context& context, FloatingDockWindow& fw);
}
