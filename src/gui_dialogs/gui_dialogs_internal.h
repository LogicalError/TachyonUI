#pragma once

// Not installed: what the dialogs' own code shares.

#include <gui_dialogs/gui_dialogs.h>

namespace tachyon::dialogs
{
    /// `context`, with its styles looked up again when the app's styles loaded since: what
    /// each dialog does first.
    Context& Prepare(GUIApplication& app, Context& context);
}
