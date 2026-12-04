#pragma once

// What a tab bar (BeginTabBar) keeps while it's built and from frame to frame.

#include <gui_core/gui_id.h>
#include <gui_core/gui_base_types.h>
#include <gui_core/style/gui_style_text.h>   // IconID

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace tachyon
{
    /// @addtogroup controls_docking
    /// @{

    /// How a tab bar lays out tabs that don't fit on one row.
    enum class TabBarLayout : uint8_t
    {
        OneRow,  ///< one row; the tabs that don't fit are listed by a "+N" button after the others
        Rows     ///< every tab shown, on as many rows as they take
    };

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

    /// @}
}
