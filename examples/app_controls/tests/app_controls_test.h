#pragma once

// What the app-level controls' tests share: the style files that hold their styles, and their
// styles in a test's app.

#include "headless_gui_app.h"

#include <app_controls/gui_app_controls.h>

#include <string_view>

namespace tachyon::app_controls
{
    /// The library's styles and the app-level controls' own; set before Initialize.
    inline constexpr std::string_view kStyleFiles[] = { "styles.css", "app_controls.css" };

    /// The controls' styles in `app`, from a fixture's const member functions too.
    inline const Styles& ControlStyles(const GUITest::HeadlessGUIApp& app, Context& context)
    {
        return GetStyles(const_cast<GUITest::HeadlessGUIApp&>(app), context);
    }
}
