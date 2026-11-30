#include <gui_controls/gui_application_internal.h>

#include <algorithm>

#include <cstdlib>
#include <memory>
#include <string>

namespace tachyon
{

    // ---------------------------------------------------------------------------
    // Menu widgets (BeginMenu / MenuItem / EndMenu). MenuManager itself lives in gui_core.
    // ---------------------------------------------------------------------------


    static void ShowScrollUpButton(GUIApplication& application, ID id, ID windowID, const StyleRef& styleRef, int32_t windowWidth)
    {
        const int32_t borderWidth = application.styleManager.Px(1);
        const int32_t buttonWidth = std::max(0, windowWidth - borderWidth * 2);
        application.RegisterElement(tachyon::Element{
            .id = id,
            .eventHandler = [&application, windowID = windowID](ElementEvent&& event) -> bool {
                if (event.type == EventType::MouseDown && event.state.LeftPressed()) {
                    auto& scrollManagement = application.guiStateManager.GetScrollManagement();
                    auto handle = scrollManagement.GetOrCreateScrollOffsetHandle(windowID);
                    int2 offset = scrollManagement.GetScrollOffset(handle);
                    offset.y = std::min(0, offset.y + application.styleManager.Px(60));
                    scrollManagement.SetScrollOffset(handle, offset);
                    return true;
                }
                return false;
            },
            .styleRef = styleRef
            }, "...",
            LayoutOverride::FixedWidth(Pixels{ buttonWidth }).Anchored(windowID, AnchorPlacement::InsideTopLeft, {(int16_t)borderWidth, (int16_t)borderWidth}));
    }

    static void ShowScrollDownButton(GUIApplication& application, ID id, ID windowID, const StyleRef& styleRef, int32_t windowWidth)
    {
        const int32_t borderWidth = application.styleManager.Px(1);
        const int32_t buttonWidth = std::max(0, windowWidth - borderWidth * 2);
        application.RegisterElement(tachyon::Element{
                .id = id,
                .eventHandler = [&application, windowID = windowID](ElementEvent&& event) -> bool {
                    if (event.type == EventType::MouseDown && event.state.LeftPressed()) {
                        auto& scrollManagement = application.guiStateManager.GetScrollManagement();
                        auto handle = scrollManagement.GetOrCreateScrollOffsetHandle(windowID);
                        int2 offset = scrollManagement.GetScrollOffset(handle);
                        offset.y -= application.styleManager.Px(60);
                        scrollManagement.SetScrollOffset(handle, offset);
                        return true;
                    }
                    return false;
                },
                .styleRef = styleRef
            }, "...",
                LayoutOverride::FixedWidth(Pixels{ buttonWidth }).Anchored(windowID, AnchorPlacement::InsideBottomLeft, {(int16_t)borderWidth, (int16_t)-borderWidth}));
    }

    static void MenuTriggerButton(GUIApplication& application, ID menuID, const GUIContent& content, StyleRef buttonStyle, bool isMenuBar, LayoutOverride&& constraints)
    {
        auto handler = [&menuManager = application.menuManager, &guiStateManager = application.guiStateManager, menuID, isMenuBar](ElementEvent&& event) -> bool
        {
            switch (event.type)
            {
                case EventType::MouseDown:
                {
                    if (!event.state.LeftPressed())
                        break;

                    TakeFocus(guiStateManager, event.id);
                    guiStateManager.Interaction().SetClicked(event.id);
                    // Menu bar keeps keyboard focus on the trigger (the bar item stays
                    // selected); a standalone dropdown drops focus into its list.
                    menuManager.ToggleOrOpenMenu(guiStateManager, menuID, /*focusIntoMenu*/ !isMenuBar);
                    return true;
                }

                case EventType::KeyDown:
                {
                    if ((guiStateManager.GetCurrentState(event.id) & ElementState::Focused) == ElementState::None)
                        break;

                    if (IsActivationKey(event))
                    {
                        guiStateManager.Interaction().SetClicked(event.id);
                        menuManager.ToggleOrOpenMenu(guiStateManager, menuID, /*focusIntoMenu*/ !isMenuBar);
                        menuManager.mouseHiddenForMenu = true;
                        return true;
                    }

                    // Menu bar: Left/Right move between sibling triggers.
                    if (isMenuBar && (event.state.lastKey == KeyCode::Left || event.state.lastKey == KeyCode::Right))
                        return menuManager.NavigateMenuBar(guiStateManager, menuID, event.state.lastKey);

                    // Down opens the dropdown; for a menu bar it also moves focus
                    // into the first item (the dropdown was already shown on open).
                    if (event.state.lastKey == KeyCode::Down)
                    {
                        if (isMenuBar)
                            menuManager.EnterMenuFromTrigger(guiStateManager, menuID);
                        else
                            menuManager.OpenMenu(guiStateManager, menuID);
                        menuManager.mouseHiddenForMenu = true;
                        return true;
                    }

                    // Menu bar: Escape exits the bar entirely.
                    if (isMenuBar && event.state.lastKey == KeyCode::Escape)
                    {
                        menuManager.CloseAll(guiStateManager);
                        return true;
                    }
                    break;
                }
                default: break;
            }
            return false;
        };

        // A menu-bar item is its text (and icon). A dropdown lays out its content (an icon,
        // if any, and the text) and then an arrow, pointing up (and the button selected)
        // while its menu is open; both are parts the trigger draws and takes the input for.
        const auto& root = application.menuManager.levels[0];
        const bool  open = !isMenuBar && root.isOpen && root.triggerID == menuID;
        if (open) application.guiStateManager.Construction().PushSelected();
        if (isMenuBar)
        {
            application.RegisterControl(tachyon::Element{ .id = menuID, .eventHandler = std::move(handler), .styleRef = buttonStyle },
                                [&application, content](tachyon::Element& element) {
                                    return application.textSystem->RegisterText(element.id, content.icon, content.text, element.styleRef, element.state);
                                },
                                std::move(constraints));
        }
        else
        {
            application.RegisterControl(tachyon::Element{ .id = menuID, .eventHandler = std::move(handler), .styleRef = buttonStyle },
                                        std::move(constraints));
            const ElementState triggerState = application.guiStateManager.GetCurrentState(menuID);
            const GUITheme::DropdownParts parts = application.theme.DropdownPartsFor(buttonStyle);
            auto part = [&](std::string_view name, StyleRef style, IconID icon, std::string_view text, LayoutOverride&& partConstraints)
            {
                const ID partID = application.idManager.AllocateDynamicID(name);
                tachyon::Element element{ .id = partID, .styleRef = style, .flags = ElementFlags::NoInput, .state = triggerState };
                element.textID = application.textSystem->RegisterText(partID, icon, text, style, triggerState);
                const auto added = application.elementStorage.Add(std::move(element), std::move(partConstraints));
                VERIFY(added.status);
                VERIFY(application.windowRegistry.Add(added.ref));
            };
            VERIFY(application.elementStorage.BeginChildren());
            [[maybe_unused]] const bool pushed = application.idManager.PushParent(menuID);   // the parts' IDs under the trigger's
            part("content", parts.content, content.icon, content.text, LayoutOverride{});
            if (parts.arrow.layoutStyleIndex != LayoutStyleIndex::Invalid)   // an icon menu button has none
                part("arrow", parts.arrow, open ? application.theme.dropdownArrowUpIcon : application.theme.dropdownArrowIcon, {},
                     LayoutOverride{}.NoGrow().NoShrink());
            if (pushed) (void)application.idManager.PopParent();
            VERIFY(application.elementStorage.EndChildren());
        }
        if (open) application.guiStateManager.Construction().PopSelected();
        if (!content.tooltip.empty())
            application.SetTooltip(menuID, content.tooltip);

        // Snapshot the trigger's final screen rect after layout; next frame's BeginMenu
        // uses it to match the popup width and to detect side-flipped placement.
        // Rects aren't available at construction time (cleared each BeginConstruction).
        auto triggerRef = application.elementStorage.FindElementRefByID(menuID);
        if (triggerRef.IsValid())
        {
            auto& triggerRects = GUIApplicationInternals::MenuRects(application).TriggerRects();
		    [[maybe_unused]]
            auto result =
            application.elementStorage.AddPostLayout(triggerRef,
                [&triggerRects, menuID](tachyon::PostLayoutContext& ctx)
                {
                    const tachyon::IntRect r = ctx.ElementRect();
                    if (r.w > 0 && r.h > 0) triggerRects[menuID] = r;
                });
        }
    }


    bool GUIApplication::BeginMenuBar(ID id, StyleRef style, LayoutOverride&& constraints)
    {
        // While a bar menu is open, hovering another top-level trigger switches to it.
        // Done before any BeginMenu (using last frame's trigger list) so two dropdowns
        // never show at once. Skipped while keyboard-navigating.
        if (!menuManager.mouseHiddenForMenu && menuManager.IsOpen()
            && menuManager.IsMenuBarTrigger(menuManager.levels[0].triggerID))
        {
            const ID hovered = guiStateManager.Interaction().GetHoveredID();
            if (hovered != menuManager.levels[0].triggerID && menuManager.IsMenuBarTrigger(hovered))
            {
                guiStateManager.Interaction().SetFocusID(hovered);
                menuManager.OpenMenu(guiStateManager, hovered, /*focusIntoMenu*/ false);
            }
        }

        // Mark the construction scope so BeginMenu triggers inside register as
        // keyboard-navigable menu-bar items (see MenuTriggerButton / NavigateMenuBar).
        menuManager.buildingMenuBar = true;
        menuManager.menuBarTriggers.clear();
        return BeginHorizontal(id, style, std::move(constraints));
    }

    void GUIApplication::EndMenuBar()
    {
        EndHorizontal();
        menuManager.buildingMenuBar = false;
    }

    bool GUIApplication::BeginTitleBar(ID id, StyleRef style, LayoutOverride&& constraints)
    {
        m_titleBarStack.push_back(id);
        return BeginMenuBar(id, style, std::move(constraints));
    }

    void GUIApplication::EndTitleBar()
    {
        if (m_titleBarStack.empty())
        {
            ReportMisuse("GUIApplication: EndTitleBar without BeginTitleBar (ignored)");
            return;
        }
        const ID barID = m_titleBarStack.back();
        m_titleBarStack.pop_back();

        const ID          windowID  = windowRegistry.GetCurrentWindowID();
        const ElementRef  windowRef = windowRegistry.GetWindowRef(windowID);
        const bool        ownsChrome = elementStorage.IsValidRef(windowRef)
            && (elementStorage.GetElementUnsafe(windowRef).flags & ElementFlags::WindowCustomTitleBar) != ElementFlags::None;

        TitleBarInfo bar{ .barID = barID, .captions = std::move(m_titleBarCaptions) };
        m_titleBarCaptions.clear();
        if (ownsChrome)
        {
            [[maybe_unused]] const bool pushed = idManager.PushParent(barID);
            Button(idManager.AllocateDynamicID("minimize"), theme.windowMinimizeIcon,
                   [this, windowID] { windowManager->SetWindowMode(windowID, WindowMode::Minimized); }, theme.titleBarButtonStyleRef);
            // Maximized restores; otherwise (fullscreen too) it maximizes.
            const bool maximized = windowManager->GetWindowMode(windowID) == WindowMode::Maximized;
            bar.maximizeID = idManager.AllocateDynamicID("maximize");
            Button(bar.maximizeID, maximized ? theme.windowRestoreIcon : theme.windowMaximizeIcon,
                   [this, windowID, maximized] {
                       windowManager->SetWindowMode(windowID, maximized ? WindowMode::Normal : WindowMode::Maximized);
                   }, theme.titleBarButtonStyleRef);
            const bool confirmClose = (elementStorage.GetElementUnsafe(windowRef).flags & ElementFlags::WindowConfirmClose) != ElementFlags::None;
            Button(idManager.AllocateDynamicID("close"), theme.tabCloseIcon,
                   [this, windowID, confirmClose] {
                       if (confirmClose) m_closeRequests.insert(windowID);   // the app decides (CloseRequested)
                       else              (void)windowManager->RequestUserClose(windowID);
                   }, theme.titleBarCloseButtonStyleRef);
            if (pushed)
                (void)idManager.PopParent();
        }
        EndMenuBar();
        m_titleBars[windowID] = bar;
    }

    WindowHitArea GUIApplication::TitleBarHitTest(ID windowID, int2 screenPos) const
    {
        const TitleBarInfo* bar = m_titleBars.Find(windowID);
        if (bar == nullptr)
            return WindowHitArea::Client;
        const ElementRef barRef = elementStorage.FindElementRefByID(bar->barID);
        if (!barRef.IsValid() || !elementStorage.GetElementRectUnsafe(barRef).rect.Contains(screenPos))
            return WindowHitArea::Client;

        const ID hit = elementStorage.GetElementIDAt(windowRegistry.GetWindowRef(windowID), screenPos);
        if (hit == bar->maximizeID)
            return WindowHitArea::MaximizeButton;
        // The bar itself, and anything in it that takes no input (spacers, the title).
        const ElementRef hitRef = elementStorage.FindElementRefByID(hit);
        if (hit == bar->barID || !hitRef.IsValid())
            return WindowHitArea::Caption;
        if (std::find(bar->captions.begin(), bar->captions.end(), hit) != bar->captions.end())
            return WindowHitArea::Caption;
        const Element& element = elementStorage.GetElementUnsafe(hitRef);
        const bool interactive = element.eventHandler || (element.flags & ElementFlags::IsControl) != ElementFlags::None;
        return interactive ? WindowHitArea::Client : WindowHitArea::Caption;
    }


    tachyon::ElementRef GUIApplication::MenuItemRow(ID id, tachyon::EventHandler handler, StyleRef rowStyle,
                                                bool reserveIcon, IconID icon, std::string_view text,
                                                std::string_view trailing, StyleRef trailingStyle,
                                                LayoutOverride&& constraints, bool destructive, bool lit)
    {
        const tachyon::ElementState litState = lit ? tachyon::ElementState::Hover : tachyon::ElementState::None;
        const tachyon::ElementState rowState = guiStateManager.GetCurrentState(id) | litState;
        const bool selected = (rowState & tachyon::ElementState::Selected) != tachyon::ElementState::None;

        tachyon::Element row{};
        row.id           = id;
        row.eventHandler = std::move(handler);
        row.styleRef     = rowStyle;
        row.state        = rowState;
        // The row is the focusable control; its children are non-interactive.
        tachyon::ElementRef rowRef = RegisterControl(std::move(row), std::move(constraints));

        VERIFY(elementStorage.BeginChildren());

        // A part of the row: drawn, not a control or a Tab stop.
        auto addPart = [this, litState](StyleRef style, IconID partIcon, std::string_view partText)
        {
            tachyon::Element part{};
            part.id       = idManager.AllocateDynamicID();
            part.flags    = tachyon::ElementFlags::NoInput;
            part.styleRef = style;
            part.state    = guiStateManager.GetCurrentState(part.id) | litState;
            part.textID   = textSystem->RegisterText(part.id, partIcon, partText, part.styleRef, part.state);
            RegisterElementInternal(std::move(part), tachyon::LayoutOverride{}, false);
        };

        // Left column - present for every item in a menu that uses icons or has a
        // checkable (selected) item, so labels line up. A selected item shows a
        // checkmark here; otherwise the item's own icon, if any.
        if (reserveIcon)
            addPart(destructive ? theme.menuItemDestructiveIconStyleRef : theme.menuItemIconStyleRef,
                    selected ? theme.menuCheckIcon : icon, std::string_view{});

        // Label fills the row and pushes any trailing text to the right edge.
        addPart(destructive ? theme.menuItemDestructiveLabelStyleRef : theme.menuItemLabelStyleRef, IconID::Invalid, text);

        // Trailing keyboard shortcut or submenu arrow, pinned right.
        if (!trailing.empty())
            addPart(trailingStyle, IconID::Invalid, trailing);

        VERIFY(elementStorage.EndChildren());
        return rowRef;
    }


    bool GUIApplication::BeginMenu(ID menuID, const GUIContent& content, StyleRef buttonStyle, StyleRef menuStyle, StyleRef itemStyle, LayoutOverride&& constraints)
    {
        const bool open = OpenMenu(menuID, content, buttonStyle, menuStyle, itemStyle, std::move(constraints));
        m_menuOpen.push_back(open);
        if (open)   // after the trigger: a disabled or selected trigger still looks it
            m_menuScopes.push_back(guiStateManager.Construction().SetAside());
        return open;
    }

    bool GUIApplication::BeginDropdownMenu(ID menuID, const GUIContent& content, StyleRef buttonStyle, StyleRef menuStyle, StyleRef itemStyle, LayoutOverride&& constraints)
    {
        m_nextMenuIsDropdown = menuManager.currentDepth == -1;
        const bool open = BeginMenu(menuID, content, buttonStyle, menuStyle, itemStyle, std::move(constraints));
        m_nextMenuIsDropdown = false;
        return open;
    }

    bool GUIApplication::OpenMenu(ID menuID, const GUIContent& content, StyleRef buttonStyle, StyleRef menuStyle, StyleRef itemStyle, LayoutOverride&& constraints)
    {
        auto& level = menuManager.GetOrCreateNextLevel(idManager);
	    assert(level.windowID != ID::Invalid()); // must have a valid window ID for scroll buttons

        if (menuManager.currentDepth == -1)
        {
            // Register as a menu-bar trigger (ordered) so Left/Right nav is
            // data-driven across whatever triggers the app placed in the bar. A dropdown
            // placed in the bar isn't one of its menus.
            const bool inMenuBar = menuManager.buildingMenuBar && !std::exchange(m_nextMenuIsDropdown, false);
            if (inMenuBar)
                menuManager.menuBarTriggers.push_back(menuID);
		    MenuTriggerButton(*this, menuID, content, buttonStyle, inMenuBar, std::move(constraints));
        } else
        {
            // Inside another menu: create submenu trigger item
            auto& parentLevel = menuManager.levels[menuManager.currentDepth];

            // Auto-select only when focus moves into the menu (see MenuItem) - keeps
            // a menu-bar dropdown from cascading this submenu open before navigation.
            if (parentLevel.isOpen && parentLevel.activeItemID == ID::Invalid() && menuManager.focusSubmenuOnOpen)
            {
                parentLevel.activeItemID = menuID;
                guiStateManager.Interaction().SetFocusID(menuID);
            }

            // Update activeItemID on hover (only when mouse is not hidden for keyboard nav)
            if (!menuManager.mouseHiddenForMenu && guiStateManager.Interaction().GetHoveredID() == menuID)
            {
                if (parentLevel.activeItemID != menuID)
                {
                    parentLevel.activeItemID = menuID;
                    guiStateManager.Interaction().SetFocusID(menuID);
                    menuManager.suppressedSubmenuTriggerDepth = -1;
                }
            }

            // Open submenu when this trigger is the active item.
            // The submenu is always shown when navigating to a trigger (mouse or keyboard),
            // but focus only moves into it on mouse hover - keyboard requires Right arrow.
            if (parentLevel.activeItemID == menuID)
            {
                bool suppressed = (menuManager.suppressedSubmenuTriggerDepth == level.depth);
                if (!suppressed && (!level.isOpen || level.triggerID != menuID))
                {
                    // Close any previously open sibling submenu
                    menuManager.CloseFromDepth(level.depth);
                    level.isOpen = true;
                    level.triggerID = menuID;
                    level.activeItemID = ID::Invalid(); // will be set to first child during construction
                    // Mouse hover opens submenu and focuses into it; keyboard nav shows it but keeps focus on trigger
                    menuManager.focusSubmenuOnOpen = !menuManager.mouseHiddenForMenu;
                }
            }
            else if (level.isOpen && level.triggerID == menuID)
            {
                // Active item moved away from this trigger - close our submenu
                // (but only if no child level has an active item, i.e. we're not in a deeper submenu)
                bool childHasActive = false;
                for (int i = level.depth; i < MenuManager::kMaxDepth && menuManager.levels[i].isOpen; i++)
                {
                    if (menuManager.levels[i].activeItemID != ID::Invalid())
                    {
                        childHasActive = true;
                        break;
                    }
                }
                if (!childHasActive)
                {
                    menuManager.CloseFromDepth(level.depth);
                }
            }

            // Register submenu trigger item (has its own handler for Right arrow).
            // Same row layout as a MenuItem, but the trailing slot shows a submenu
            // arrow instead of a shortcut so triggers align with sibling items.
            // After the above, so it's lit while its submenu is open (the pointer in the
            // submenu too), from the frame it opens to the frame it closes.
            const bool submenuOpen = level.isOpen && level.triggerID == menuID;
            MenuItemRow(menuID,
                MakeSubmenuTriggerHandler(idManager, guiStateManager, elementStorage, menuManager, menuManager.currentDepth),
                itemStyle, parentLevel.reserveIconColumn, content.icon, content.text,
                "\xE2\x80\xBA" /* U+203A single right angle quote */, theme.menuItemArrowStyleRef,
                LayoutOverride{}, false, submenuOpen);
        }

        // Check if this submenu should be shown
        if (level.isOpen && level.triggerID == menuID && level.windowID != ID::Invalid())
        {
            if (menuManager.currentDepth == -1)
            {
                menuManager.maxOpenDepth = -1;
            }

            AnchorPlacement anchor = (menuManager.currentDepth == -1)
                ? AnchorPlacement::OutsideBottom | AnchorPlacement::InsideLeft
                : AnchorPlacement::InsideTop | AnchorPlacement::OutsideRight;

            // Anchor popup below the trigger button (auto-flip, avoid overlapping trigger)
            auto pos = LayoutOverride{}.Anchored(menuID, anchor, {}, AutoFlipMode::FlipAvoidTarget);

            // Clamp menu height to monitor work area.
            const auto& workArea = windowManager->GetPrimaryMonitor().workArea;

            // Top-level width, based on where the popup landed last frame:
            //   - below/above the trigger: at least the trigger's width
            //   - auto-flipped to its side: natural content width
            // Submenus use a fixed minimum; they have no trigger button to match.
            const int kSubmenuFallbackMinWidth = styleManager.Px(160);
            auto windowConstraints = [&]() {
                if (menuManager.currentDepth != -1)
                    return pos.MinWidth(Pixels{ kSubmenuFallbackMinWidth }).MaxHeight(Pixels{ workArea.h });

                const tachyon::IntRect* triggerRectPtr = m_menuRects->FindTriggerRect(menuID);
                if (!triggerRectPtr)
                    return pos.MaxHeight(Pixels{ workArea.h }); // no button rect yet - safest is content-width

                const tachyon::IntRect& triggerRect = *triggerRectPtr;
                bool sidePlacedLastFrame = false;
                if (const tachyon::IntRect* windowRectPtr = m_menuRects->FindWindowRect(menuID))
                {
                    const tachyon::IntRect& windowRect = *windowRectPtr;
                    // Side-placed <=> the X ranges of the popup and the trigger button
                    // don't overlap. Below/above keeps them X-aligned.
                    const int32_t triggerLeft  = triggerRect.x;
                    const int32_t triggerRight = triggerRect.x + triggerRect.w;
                    const int32_t windowLeft   = windowRect.x;
                    const int32_t windowRight  = windowRect.x + windowRect.w;
                    sidePlacedLastFrame = (windowRight <= triggerLeft) || (windowLeft >= triggerRight);
                }

                return sidePlacedLastFrame
                    ? pos.MaxHeight(Pixels{ workArea.h })
                    : pos.MinWidth(Pixels{ triggerRect.w }).MaxHeight(Pixels{ workArea.h });
            }();

            level.windowID = menuManager.PopupWindowFor(menuID, idManager);
            menuManager.PrepareLevelWindow(level, guiStateManager.GetScrollManagement());
            if (BeginWindow(level.windowID, menuStyle, std::move(windowConstraints),
                            ElementFlags::IsMenuWindow))
            {
                // Snapshot the popup rect for next frame's side-placement check.
                // Top-level only; submenus are always side-placed.
                if (menuManager.currentDepth == -1)
                {
                    auto windowElementRef = elementStorage.FindElementRefByID(level.windowID);
                    if (windowElementRef.IsValid())
                    {
                        auto& windowRects = m_menuRects->WindowRects();
                        [[maybe_unused]] auto cdRes = elementStorage.AddPostLayout(windowElementRef,
                            [&windowRects, menuID](tachyon::PostLayoutContext& ctx)
                            {
                                const tachyon::IntRect r = ctx.ElementRect();
                                if (r.w > 0 && r.h > 0) windowRects[menuID] = r;
                            });
                    }
                }

                menuManager.currentDepth = level.depth;
			    menuManager.maxOpenDepth = std::max(menuManager.maxOpenDepth, menuManager.currentDepth);
                // Reserve the icon column from last frame's content (stable per trigger),
                // then re-accumulate this frame as items declare icons.
                level.reserveIconColumn = menuManager.menuItemsHaveIcons[level.triggerID];
                level.itemsHaveIcons    = false;
                level.filtering         = false;
                level.scrollUpID   = idManager.AllocateDynamicID();
                level.scrollDownID = idManager.AllocateDynamicID();
                return true;
            } else
            {
                EndWindow();   // the popup window's skipped scope
                if (menuManager.currentDepth == -1)
                {
                    menuManager.justClosedTriggerID = level.triggerID;
                    menuManager.CloseAll(guiStateManager);
                } else
                {
                    menuManager.CloseFromDepth(level.depth);
                }
                return false;
            }
        }
        return false;
    }

    bool GUIApplication::Dropdown(ID id, int& selected, std::span<const std::string_view> options, StyleRef style, LayoutOverride&& constraints)
    {
        const int count = int(options.size());
        const int shown = selected;
        const bool valid = shown >= 0 && shown < count;
        bool changed = false;
        if (BeginMenu(id, valid ? options[size_t(shown)] : std::string_view{}, style,
                      theme.menuStyleRef, theme.menuItemRowStyleRef, std::move(constraints)))
        {
            // The rows' IDs up front, so the list can open on the current option instead
            // of the first one.
            std::vector<ID> rows(options.size());
            for (ID& row : rows)
                row = idManager.AllocateDynamicID("dropdown_option");

            auto& level = menuManager.levels[menuManager.currentDepth];
            if (valid && level.isOpen && level.activeItemID == ID::Invalid() && menuManager.focusSubmenuOnOpen)
            {
                level.activeItemID = rows[size_t(shown)];
                guiStateManager.Interaction().SetFocusID(level.activeItemID);
            }

            for (int i = 0; i < count; ++i)
            {
                const bool current = i == shown;
                if (current) BeginSelected();
                if (MenuItem(rows[size_t(i)], options[size_t(i)]) && !current)
                {
                    selected = i;
                    changed = true;
                }
                if (current) EndSelected();
            }
        }
        EndMenu();
        guiStateManager.SetModified(changed);
        return changed;
    }

    namespace
    {
        bool ContainsIgnoringCase(std::string_view text, std::string_view part)
        {
            auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c; };
            return std::search(text.begin(), text.end(), part.begin(), part.end(),
                               [&](char a, char b) { return lower(a) == lower(b); }) != text.end();
        }
    }

    void GUIApplication::MenuFilter()
    {
        if (menuManager.currentDepth < 0 || menuManager.currentDepth >= MenuManager::kMaxDepth)
        {
            ReportMisuse("GUIApplication: MenuFilter outside an open menu (ignored)");
            return;
        }
        auto& level = menuManager.levels[menuManager.currentDepth];
        ID fieldID = ID::Invalid();
        SearchField(idManager.AllocateDynamicID("menu_filter"), level.filter, theme.searchIcon,
                    TextEditBehavior::ContinuousUpdate, theme.searchTextboxStyleRef, tachyon::LayoutOverride{}.NoShrink(), &fieldID);
        // The filter takes the keyboard when the menu opens; holding the menu's active
        // slot keeps the first item from taking it.
        if (level.isOpen && level.activeItemID == ID::Invalid())
        {
            level.activeItemID = fieldID;
            guiStateManager.Interaction().SetFocusID(fieldID);
            guiStateManager.TextEditorFocus().Set(fieldID);
        }
        level.filtering = !level.filter.empty();
    }

    void GUIApplication::MenuHeader(std::string_view text)
    {
        if (menuManager.currentDepth >= 0 && menuManager.levels[menuManager.currentDepth].filtering)
            return;
        Text(idManager.AllocateDynamicID("menu_header"), text, theme.menuHeaderStyleRef, tachyon::LayoutOverride{}.NoGrow().NoShrink());
    }

    void GUIApplication::MenuSeparator()
    {
        if (menuManager.currentDepth >= 0 && menuManager.levels[menuManager.currentDepth].filtering)
            return;
        const tachyon::ID sepID = idManager.AllocateDynamicID();
        tachyon::Element sep{};
        sep.id       = sepID;
        sep.styleRef = theme.menuSeparatorStyleRef;
        sep.flags    = tachyon::ElementFlags::NoInput;
        sep.state    = guiStateManager.GetCurrentState(sepID);
        auto sRes = elementStorage.Add(std::move(sep),
            tachyon::LayoutOverride{}.NoGrow().NoShrink());
        VERIFY(sRes.status);
        VERIFY(windowRegistry.Add(sRes.ref));
    }

    bool GUIApplication::MenuItem(ID id, const GUIContent& content, std::string_view shortcut, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints)
    {
        return MenuItemImpl(id, content, shortcut, std::move(onClick), style, false, std::move(constraints));
    }

    bool GUIApplication::DestructiveMenuItem(ID id, const GUIContent& content, std::string_view shortcut, std::function<void()> onClick, StyleRef style, LayoutOverride&& constraints)
    {
        return MenuItemImpl(id, content, shortcut, std::move(onClick), style, true, std::move(constraints));
    }

    bool GUIApplication::MenuItemImpl(ID id, const GUIContent& content, std::string_view shortcut, std::function<void()> onClick,
                                      StyleRef style, bool destructive, LayoutOverride&& constraints)
    {
        const IconID           icon = content.icon;
        const std::string_view text = content.text;
        ShowContentTooltip(id, content);
        if (menuManager.currentDepth < 0 || menuManager.currentDepth >= MenuManager::kMaxDepth)
        {
            ReportMisuse("GUIApplication: MenuItem outside an open menu (ignored)");
            return false;
        }
        auto& level = menuManager.levels[menuManager.currentDepth];
        if (level.filtering && !ContainsIgnoringCase(text, level.filter))
            return false;
        // A disabled item shows but can't be chosen, by mouse or keyboard.
        const bool disabled = guiStateManager.Construction().IsDisabled();
        if (disabled) onClick = nullptr;

        // Reserve the left column when this item has an icon or is checkable
        // (selected items show a checkmark there).
        const bool selected = (guiStateManager.GetCurrentState(id) & tachyon::ElementState::Selected) != tachyon::ElementState::None;
        if (icon != IconID::Invalid || selected)
            level.itemsHaveIcons = true;

        // A destructive item in the default row style takes the destructive row's hover.
        if (destructive && style == theme.menuItemRowStyleRef)
            style = theme.menuItemDestructiveRowStyleRef;
        MenuItemRow(id,
            MakeMenuItemHandler(idManager, guiStateManager, elementStorage, menuManager, menuManager.currentDepth, onClick),
            style, level.reserveIconColumn, icon, text, shortcut, theme.menuItemShortcutStyleRef,
            std::move(constraints), destructive);
        if (disabled)
            return false;

        // Auto-select the first item only when focus is meant to move into the menu
        // (context menus, dropdowns, or after Down from a menu-bar trigger). In
        // menu-bar mode focus stays on the trigger, so nothing is pre-selected and a
        // leading submenu trigger won't auto-cascade its child open.
        if (level.isOpen && level.activeItemID == ID::Invalid() && menuManager.focusSubmenuOnOpen)
        {
            level.activeItemID = id;
            guiStateManager.Interaction().SetFocusID(id);
        }

        // Update activeItemID on hover (only when mouse is not hidden for keyboard nav)
        if (!menuManager.mouseHiddenForMenu && guiStateManager.Interaction().GetHoveredID() == id)
        {
            if (level.activeItemID != id)
            {
                level.activeItemID = id;
                guiStateManager.Interaction().SetFocusID(id);
                // Close any open child submenu since we moved to a regular item
                menuManager.CloseFromDepth(menuManager.currentDepth + 1);
                menuManager.suppressedSubmenuTriggerDepth = -1;
            }
        }

        bool activated = guiStateManager.Interaction().HasBeenClicked(id);
        if (activated)
            menuManager.requestCloseAll = true;
        return activated;
    }

    bool GUIApplication::MenuItem(CommandID command)
    {
        const CommandManager::Command* found = commandManager.GetCommand(command);
        if (found == nullptr) return false;
        const CommandManager::Command& c = *found;
        // No shortcut key -> empty trailing column.
        return MenuItem({ c.icon, c.description },
                        c.HasShortcut() ? std::string_view(c.displayString) : std::string_view{},
                        c.callback);
    }

    bool GUIApplication::CommandButton(CommandID command, StyleRef style, LayoutOverride&& constraints)
    {
        const CommandManager::Command* found = commandManager.GetCommand(command);
        if (found == nullptr) return false;
        const CommandManager::Command& c = *found;
        // Icon-only when the command has an icon; fall back to the label otherwise.
        const std::string_view text = (c.icon != IconID::Invalid)
            ? std::string_view{} : std::string_view(c.description);
        bool clicked = Button({ c.icon, text }, c.callback, style, std::move(constraints));
        SetTooltip(std::string_view(c.description), c.HasShortcut() ? std::string_view(c.displayString) : std::string_view{});
        return clicked;
    }

    // Called for every BeginMenu / BeginContextMenu, open or not.
    void GUIApplication::EndMenu()
    {
        if (m_menuOpen.empty())
        {
            ReportMisuse("GUIApplication: EndMenu without BeginMenu (ignored)");
            return;
        }
        const bool open = m_menuOpen.back();
        m_menuOpen.pop_back();
        if (open)
        {
            CloseMenu();
            if (!m_menuScopes.empty())
            {
                guiStateManager.Construction().Restore(m_menuScopes.back());
                m_menuScopes.pop_back();
            }
        }
    }

    void GUIApplication::CloseMenu()
    {
        if (menuManager.currentDepth < 0)
        {
            ReportMisuse("GUIApplication: EndMenu without an open BeginMenu (ignored)");
            return;
        }
        auto& level = menuManager.levels[menuManager.currentDepth];

        // Remember whether this menu used icons (keyed by trigger) so the icon
        // column can be reserved on the very first frame of the next open.
        menuManager.menuItemsHaveIcons[level.triggerID] = level.itemsHaveIcons;

        // Add scroll buttons after all menu items so they render on top.
        // (IDs were pre-allocated in BeginMenu for stable dynamic ID ordering)
        const int32_t menuWindowWidth = windowManager->GetWindowRect(level.windowID).w;
        if (level.canScrollUp)
        {
            ShowScrollUpButton(*this, level.scrollUpID, level.windowID, theme.menuScrollButtonStyleRef, menuWindowWidth);
        }
        if (level.canScrollDown)
        {
            ShowScrollDownButton(*this, level.scrollDownID, level.windowID, theme.menuScrollButtonStyleRef, menuWindowWidth);
        }

        EndWindow();

        menuManager.currentDepth--;
        if (menuManager.requestCloseAll)
        {
            // Back outside all menus: finalize. CloseAll is the single point of responsibility
            // for restoring focus, and does nothing once the menu is marked closed.
            if (menuManager.currentDepth == -1)
                menuManager.CloseAll(guiStateManager);
            else
                level.isOpen = false;
        }

        if (menuManager.currentDepth <= -1)
            menuManager.requestCloseAll = false;
    }

    bool GUIApplication::CloseRequested(ID windowID)
    {
        const bool fromTitleBar = m_closeRequests.erase(windowID) > 0;
        const bool fromOS       = windowManager->TakeCloseRequest(windowID);
        return fromTitleBar || fromOS;
    }
}
