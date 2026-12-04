#pragma once

#include <gui_controls/gui_application.h>
#include <gui_controls/gui_curve_types.h>
#include <gui_controls/gui_node_view_types.h>

#include <string>
#include <string_view>

namespace tachyon
{
    /// @addtogroup controls_data
    /// @{

    /// A view's own state as text, for a panel to keep with its layout (Panel::saveState and
    /// Panel::restoreState), and back. Restore returns false, and changes nothing, for text it
    /// can't read; a value it doesn't know stays as it is.
    ///
    ///     panel.saveState    = [this] { return SaveViewState(graph); };
    ///     panel.restoreState = [this](std::string_view state) { RestoreViewState(graph, state); };

    /// A node view's pan and zoom (NodeViewState::transform).
    std::string SaveViewState(const NodeViewState& view);
    bool        RestoreViewState(NodeViewState& view, std::string_view state);


    /// The part of a curve plot in view in its editor. Empty until the editor has shown it.
    std::string SaveViewState(const CurveViewState& view);
    bool        RestoreViewState(CurveViewState& view, std::string_view state);


    /// The settings page open, by its name. False when no page has that name: the one open
    /// stays.
    std::string SaveViewState(const GUIApplication::SettingsPanelState& settings);
    bool        RestoreViewState(GUIApplication::SettingsPanelState& settings, std::string_view state);

    /// @}
}
