#pragma once

// What a MessageDialog shows: its icon, buttons, affected items and the rest.

#include <gui_core/gui_base_types.h>   // color4f

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace tachyon::dialogs
{
    /// @addtogroup controls
    /// @{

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

    /// @}
}
