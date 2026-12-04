# Writing a control

The checklist for adding a control to the library. It builds on
[Common conventions](../controls/conventions.md).

## Must have

**Identity**

- [ ] Two overloads:
  - one with an explicit `ID`
  - one with an implicit dynamic ID

  For example, `Checkbox` (simplified from `gui_application.h`):

  ```cpp
  // Explicit ID
  bool Checkbox(ID id, bool& value, std::string_view text = {}, LayoutOverride&& constraints = {});

  // Implicit dynamic ID, made from the place it's called from
  bool Checkbox(bool& value, std::string_view text = {}, LayoutOverride&& constraints = {},
                std::source_location site = std::source_location::current())
  {
      return Checkbox(idManager.AllocateDynamicID(site), value, text, std::move(constraints));
  }
  ```

- [ ] A control is often built from several elements: a field can have a caption, an icon,
  or a box drawn around it. Each of these elements needs an ID of its own. Make those IDs
  from the ID the control was given:
  - call `idManager.PushParent(id)` with the control's ID
  - get an ID for each element with `idManager.AllocateDynamicID("caption")`, using a
    different name for each element
  - call `idManager.PopParent()` (only if `PushParent` returned true)
  - an element's ID then only depends on the control's ID and its name, so it stays the
    same every frame, whatever is drawn before the control

  For example, `Checkbox` draws a box and a label inside itself:

  ```cpp
  const bool pushed = idManager.PushParent(id);   // id: the checkbox's own ID

  tachyon::Element box{};
  box.id = idManager.AllocateDynamicID("checkboxBox");
  // ...
  tachyon::Element label{};
  label.id = idManager.AllocateDynamicID("checkboxLabel");
  // ...

  if (pushed)
      (void)idManager.PopParent();
  ```

- [ ] Register the control with `RegisterControl`, not `RegisterElement`:
  - it marks it as a control
  - it adds it to the Tab order
  - it reports an invalid ID
- [ ] Its elements that aren't controls themselves (captions, icons, tracks) use
  `RegisterElement` with `ElementFlags::NoInput`:
  - `NoInput` makes the mouse ignore that element
  - a click on the caption goes to the control it sits in, as if the caption weren't there

  For example, in `Checkbox`:

  ```cpp
  // The checkbox itself: a control, so it takes clicks and is a Tab stop
  tachyon::Element control{};
  control.id           = id;
  control.state        = guiStateManager.GetCurrentState(id);
  control.styleRef     = style;
  control.eventHandler = tachyon::MakeButtonHandler(guiStateManager, [value, onToggle]() { onToggle(!value); });
  RegisterControl(std::move(control), std::move(constraints));

  // Its label: not a control, so clicks on it go through to the checkbox
  tachyon::Element label{};
  label.id       = idManager.AllocateDynamicID("checkboxLabel");
  label.styleRef = theme.checkboxLabelStyleRef;
  label.flags    = tachyon::ElementFlags::NoInput;
  label.textID   = textSystem->RegisterText(label.id, text, label.styleRef, label.state);
  RegisterElement(std::move(label), LayoutOverride{});
  ```


**Keyboard**

- [ ] Tab and Shift+Tab reach the control in draw order, unless it's disabled.
  - a Tab stop is a control that Tab can move the keyboard focus to
  - `RegisterControl` makes the control a Tab stop, in the order the controls are drawn
  - a disabled control is left out, so Tab skips it

  For example, `RegisterControl` calls `RegisterTabStop`:

  ```cpp
  // Tab skips a disabled control, as the mouse does.
  void GUIApplication::RegisterTabStop(ID id)
  {
      if (!guiStateManager.Construction().IsDisabled())
          tabChainManager.RegisterTabTarget(id);
  }
  ```

- [ ] Everything the mouse does also works from the keyboard while the control has the
  focus. The focused control is the one that gets the key presses.
  - Space and Enter activate it; `IsActivationKey` checks for those keys
  - arrow keys step a value or move a highlight
  - Escape cancels
  - use the same keys as similar controls:
    - a slider: the arrow keys, Page Up / Page Down and Home / End
    - a list: Up / Down

  For example, the button that opens a `Dropdown` opens it on Space, Enter or Down:

  ```cpp
  case EventType::KeyDown:
  {
      if ((guiStateManager.GetCurrentState(event.id) & ElementState::Focused) == ElementState::None)
          break;

      if (IsActivationKey(event))
      {
          guiStateManager.Interaction().SetClicked(event.id);
          menuManager.ToggleOrOpenMenu(guiStateManager, menuID, /*focusIntoMenu*/ !isMenuBar);
          // ...
          return true;
      }
      // ...
      if (event.state.lastKey == KeyCode::Down)
      {
          // ...
          menuManager.OpenMenu(guiStateManager, menuID);
          // ...
          return true;
      }
      // ...
  }
  ```

- [ ] The key handler returns `true` for the keys it uses and `false` for every other key.
  - the key handler is the control's `eventHandler` when it gets a `KeyDown` event
  - `true` means the key is used, so an app shortcut on the same key doesn't fire as well
  - `false` leaves the key to the app's shortcuts

  For example, the keys of the integer `SliderField`:

  ```cpp
  case tachyon::EventType::KeyDown:
  {
      // ...
      // Arrows step 1, Page Up / Down a tenth of the range, Home / End to its ends.
      if (gsm.Interaction().GetFocusedID() != event.id || event.state.consumed)
          break;
      const int bigStep = std::max(1, range / 10);
      int step = 0;
      switch (event.state.lastKey)
      {
          case tachyon::KeyCode::Left:  case tachyon::KeyCode::Down:     step = -1;       break;
          case tachyon::KeyCode::Right: case tachyon::KeyCode::Up:       step = +1;       break;
          case tachyon::KeyCode::PageDown:                               step = -bigStep; break;
          case tachyon::KeyCode::PageUp:                                 step = +bigStep; break;
          case tachyon::KeyCode::Home: *valuePtr = minVal; return true;
          case tachyon::KeyCode::End:  *valuePtr = maxVal; return true;
          default: break;
      }
      if (step == 0)
          break;          // not a slider key: the handler returns false
      *valuePtr = std::clamp(*valuePtr + step, minVal, maxVal);
      return true;
  }
  ```

- [ ] A text field only takes the keys that the text editor uses.
  - `MakeTextBoxHandler` builds a handler that does this
  - in a handler of your own, ask `TextEditorUsesKey` whether the editor uses a key

  For example, in `MakeNumericalBoxHandler`, the handler of the number fields:

  ```cpp
  case EventType::KeyDown:
  case EventType::KeyUp:
  case EventType::TextInput:
      if (guiStateManager.Interaction().GetFocusedID() == event.id && !event.state.consumed)
          return event.type == EventType::TextInput ? !event.state.textInput.empty()
                                                    : TextEditorUsesKey(event.state, /*readOnly*/ false);
      break;
  ```

**Focus**

- [ ] A click on the control, or a press on it that starts a drag, gives it the focus.
  - call `Interaction().SetFocusID(id)` with the control's ID
  - a text field also sets `TextEditorFocus()`, the field that typing goes to
  - other controls clear `TextEditorFocus()`

  For example, a press on the integer `SliderField`:

  ```cpp
  case tachyon::EventType::MouseDown:
      if (event.state.LeftPressed())
      {
          gsm.Interaction().SetFocusID(event.id);
          gsm.TextEditorFocus().Clear();   // not a text field
          // ...
          return true;
      }
      break;
  ```

  And a press on a number field, in `MakeNumericalBoxHandler`:

  ```cpp
  guiStateManager.Interaction().SetFocusID(event.id);
  guiStateManager.TextEditorFocus().Set(event.id);   // a text field
  ```

- [ ] Focus is visible. The control's CSS class has one of these:
  - a text field: a `:focus` rule that draws the border in `--accent`, as it shows while typing
    after a click too
  - anything else: an entry in the `:focus-visible` list in `styles.css`. That list draws
    `box-shadow: var(--focus-ring)`, the control's own border in the accent, only when the
    focus came from the keyboard.

  Also:
  - a press doesn't change the border: no `:active` border color
  - full-width rows and tabs use the inset outline in `--accent` too
  - for a control whose border is drawn by a part (a check box's box, a switch's track), the
    part's class is in the list
  - `KeyboardFocusTest` fails for any Tab stop without visible focus

  For example, in `styles.css`:

  ```css
  /* A :focus rule, for a text field */
  .textbox:focus, .number-field:focus  { border-color: var(--accent); background-color: var(--bg-input); }

  /* The focus list */
  .button:focus-visible, .checkbox-box:focus-visible, .switch-track:focus-visible,
  /* ... */ {
      box-shadow: var(--focus-ring);
  }

  /* The inset outline */
  .list-item:focus-visible, .list-item-row:focus-visible,
  /* ... */ {
      box-shadow: inset 0 0 0 1px var(--accent);
  }
  ```

- [ ] Sometimes the border isn't drawn by the control's own element but by a box element
  around it, for example for a field with a caption or a unit. That box element has:
  - `ElementFlags::PropagatesDescendantState`, so it takes on the hover and focus state of
    the elements inside it (see `BeginFieldBox`)
  - `:hover`, `:focus` and `:focus-visible` rules

  For example, `BeginFieldBox`:

  ```cpp
  void GUIApplication::BeginFieldBox(ID id, StyleRef style, LayoutOverride&& constraints)
  {
      RegisterElement(tachyon::Element{ .id = id, .styleRef = style, .flags = ElementFlags::PropagatesDescendantState },
                      std::move(constraints));
      VERIFY(elementStorage.BeginChildren());
  }
  ```

**States**

- [ ] Hover, active (held down), focused, disabled and, where it fits, selected each have a
  style.
  - get the state from `guiStateManager.GetCurrentState(id)`
  - set it on the control's own element and on every element inside it

  For example, in `Checkbox`:

  ```cpp
  const tachyon::ElementState state = guiStateManager.GetCurrentState(id);
  tachyon::Element control{};
  control.id           = id;
  control.state        = state;   // the checkbox itself
  // ...
  const tachyon::ElementState partState = value ? (state | tachyon::ElementState::Selected) : state;
  tachyon::Element box{};
  box.id       = idManager.AllocateDynamicID("checkboxBox");
  box.state    = partState;      // the box inside it
  ```

- [ ] Disabled. The app disables controls by drawing them between `BeginDisabled()` and
  `EndDisabled()`. A disabled control:
  - fades as a whole through `--disabled-opacity`, so it needs no `:disabled` colors
  - takes no input
  - is not a Tab stop
  - still catches mouse hits on its elements, so a click on them doesn't reach what is
    behind them
  - can still get events, so its key handlers and callbacks must check that it's disabled
    and then do nothing

  For example, in `MenuItem`:

  ```cpp
  // A disabled item shows but can't be chosen, by mouse or keyboard.
  const bool disabled = guiStateManager.Construction().IsDisabled();
  if (disabled) onClick = nullptr;
  ```

- [ ] Indeterminate. One field can edit several selected objects whose values differ. The
  app then draws it between `BeginIndeterminate()` and `EndIndeterminate()`. An
  indeterminate control:
  - shows a dash instead of a value
  - returns `false` until the user edits it

  For example, in `Field`:

  ```cpp
  if (guiStateManager.Construction().IsIndeterminate())
  {
      RegisterControl(tachyon::Element { .id = id, .styleRef = style, .flags = ElementFlags::DoNotMeasureText },
          [this](tachyon::Element& element) { return textSystem->RegisterText(element.id, "\xe2\x80\x94", element.styleRef, element.state); },
          std::move(constraints));
      return false;
  }
  ```

**Values and results**

- [ ] A value control takes a `T&`, a reference to the caller's value, and writes to it.
  - it returns `true` on the frame the user changed the value, not on every commit. The
    text system can report a commit when the text didn't change, for example for an arrow
    key in a one-line field.
  - it calls `guiStateManager.SetModified(changed)`

  For example, the end of `Checkbox`:

  ```cpp
  const bool modified = guiStateManager.Interaction().HasBeenClicked(id);
  guiStateManager.SetModified(modified);
  return modified;
  ```

- [ ] An event handler runs during input, after the control's function has returned for
  this frame. If a handler writes the value then:
  - wrap the handler in `ReportingChanges`, which marks the control clicked when the value
    changed
  - in the next call, count `Interaction().HasBeenClicked(id)` as a change

  For example, in the integer `SliderField`:

  ```cpp
  track.eventHandler = ReportingChanges(guiStateManager, valuePtr,
                                        MakeIntSliderDrag(guiStateManager, elementStorage,
                                                          valuePtr, minVal, maxVal, trackWidth));
  // ...
  const bool changed = value != before || guiStateManager.Interaction().HasBeenClicked(id);
  guiStateManager.SetModified(changed);
  return changed;
  ```

- [ ] Callbacks run from the input handler, after the frame. What they capture must still
  be there then:
  - capture copies, or references to storage that outlives the frame
  - never the caller's temporaries, such as a `span` of the caller's strings

  For example, `AutocompleteField` copies the caller's suggestions:

  ```cpp
  // These run from event handlers, after the caller's suggestions may be gone: copies.
  std::vector<std::string> matchTexts;
  matchTexts.reserve(matches.size());
  for (const int i : matches)
      matchTexts.emplace_back(suggestions[size_t(i)]);
  auto pick = [&state, &value, matchTexts](int row)
  ```

- [ ] Editable text has undo. The text system's editable text provides it.

  For example, `Field` registers its text as editable text:

  ```cpp
  return textSystem->RegisterEditableText(element.id, value, textEditBehavior, element.styleRef, element.state, modified);
  ```

**Labels and tooltips**

- [ ] The control works after `Label(...)`. `Label` draws a caption in front of a control
  and binds to it:
  - clicking the label focuses the control
  - focus shows on the label
  - `Label` binds to the first control in the next element, so the control must be that
    element or its first control

  For example:

  ```cpp
  Label("Visible");
  Checkbox(visible);
  ```

  The label's `:focus` rule in `styles.css` shows the focus of the control:

  ```css
  .label:focus, .label-help:focus  { color: var(--text-1); }
  ```

- [ ] Numeric fields work after `DragLabel(...)`. Dragging the label scrubs the field's
  value: the label sends `LabelDrag*` events to the field.

  For example, in `MakeNumericalBoxHandler`:

  ```cpp
  case EventType::LabelDrag:
  {
      auto* snapshot = store.Get<LabelDragSnapshot>(event.id);
      if (!snapshot) return false;
      T newVal = config.Calculate(static_cast<int32_t>(event.state.scroll.x), LabelDragSpeedScale(event.state), snapshot->startValue);
      value = newVal;
      return true;
  }
  ```

- [ ] `SetTooltip` and `BeginContextMenu`, called right after the control, attach to it.
  - they attach to the last element finished at the caller's level, `GetLastItemID()`.
    That is the last element registered by the code that called the control, not one of
    the elements inside the control.
  - so the control adds one outer element at that level, with its other elements inside it
  - if elements inside take input, such as a color swatch and its fields, the outer element
    gets `ElementFlags::PropagatesDescendantState` (see `BeginFieldBox`)
  - to show a `GUIContent` tooltip, call `ShowContentTooltip`

  For example, `SetTooltip` and `BeginContextMenu` without an ID, in `gui_application.h`:

  ```cpp
  inline void SetTooltip(std::string_view text) { SetTooltip(elementStorage.GetLastItemID(), text); }
  // ...
  inline bool BeginContextMenu() { return BeginContextMenu(elementStorage.GetLastItemID()); }
  ```

  And `Button` shows the tooltip of its `GUIContent`:

  ```cpp
  ShowContentTooltip(id, content);
  ```

- [ ] The context menu also opens from the keyboard, with Shift+F10 or the Menu key.
  `BeginContextMenu` handles this for the focused control.

  For example, in `BeginContextMenu`:

  ```cpp
  if (e.type == tachyon::EventType::KeyDown &&
      (e.state.lastKey == tachyon::KeyCode::Application || e.state.lastKey == tachyon::KeyCode::Menu ||
       (e.state.lastKey == tachyon::KeyCode::F10 && (e.state.modifiers & KeyModifier::Shift) != KeyModifier::None)))
      byKeyboard = true;
  ```

**Popups**

For a control that opens a popup, such as a list, a picker or a menu:

- [ ] The popup is placed with `Anchored(id, ...)`, next to the control, and flips to the
  other side at the screen edge.

  For example, in `ColorField`:

  ```cpp
  LayoutOverride popupPos = LayoutOverride{}.Anchored(swatchID,
      AnchorPlacement::OutsideBottom | AnchorPlacement::InsideLeft,
      {0, int16_t(styleManager.Px(4))}, AutoFlipMode::FlipAvoidTarget);
  ```

- [ ] A list for the control is at least as wide as the control.

  For example, in `OpenMenu`, which `BeginMenu` and `Dropdown` use:

  ```cpp
  pos.MinWidth(Pixels{ triggerRect.w }).MaxHeight(Pixels{ workArea.h });
  ```

- [ ] The popup closes:
  - on Escape. Escape cancels and gives the focus back to the control. For a picker
    window, use `TakeEscapeFor`.
  - on a press outside both the popup and the control, its title bar included. Use
    `CloseOnPressOutside`.
  - when the focus leaves it

  For example, Escape in `ColorField`:

  ```cpp
  // Escape is Cancel, and the keyboard goes back to the swatch.
  if (cp.triggerID == swatchID && cp.closeRequest == ColorPickerState::CloseRequest::None && TakeEscapeFor(cp.windowID, swatchID))
  {
      cp.closeRequest = ColorPickerState::CloseRequest::Cancel;
      guiStateManager.Interaction().SetFocusID(swatchID);
  }
  ```

  And a press outside, in `AutocompleteField`:

  ```cpp
  CloseOnPressOutside(id, state.listWindowID, [&state] { state.dismissed = true; state.current = -1; });
  ```

- [ ] Keys go to the right place:
  - for a suggestion list, to the field. The list's window gets `WindowNotFocusable`.
  - for a menu or a picker, to the popup

  For example, the suggestion list of `AutocompleteField`:

  ```cpp
  const ElementFlags flags = ElementFlags::WindowNoCaption | ElementFlags::WindowIsPopup
                           | ElementFlags::Shadows | ElementFlags::WindowNotFocusable;
  ```

- [ ] Tab from the control goes to the next control, not into the popup.
- [ ] The popup opens on the current value: a dropdown opens on the selected option,
  scrolled into view.

  For example, in `Dropdown`:

  ```cpp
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
  ```

**Theming and layout**

- [ ] Each of the control's elements has its own CSS class. That class is:
  - registered in `GUITheme`
  - listed in [Default CSS classes](../controls/css-classes.md)
  - written with palette variables, not literal colors

  For example, `Checkbox`'s classes, registered in `gui_theme.cpp`:

  ```cpp
  checkboxStyleRef                  = registerCSS("checkbox");
  checkboxBoxStyleRef               = registerCSS("checkbox-box");
  checkboxLabelStyleRef             = registerCSS("checkbox-label");
  ```

  And one of them in `styles.css`:

  ```css
  .checkbox-box::highlight(selected) { background-color: var(--accent); border-color: var(--accent); color: var(--on-accent); }
  ```

- [ ] If the control looks different in a toolbar, it gets a toolbar variant. It then takes
  its style from `theme.controls->`, which points to the toolbar styles inside a toolbar.

  For example, `Dropdown` without a style:

  ```cpp
  inline bool Dropdown(ID id, int& selected, std::span<const std::string_view> options, LayoutOverride&& constraints = {}) { return Dropdown(id, selected, options, theme.controls->menuTrigger, std::move(constraints)); }
  ```

  And `BeginToolbar`, which switches to the toolbar styles:

  ```cpp
  theme.controls = &theme.toolbarControls;
  ```

- [ ] Sizes are in CSS pixels, so the UI scale applies. Convert sizes computed in code with
  `styleManager.Px`.

  For example, in `SliderField`:

  ```cpp
  const int kDefaultTrackWidth = styleManager.Px(120);
  ```

- [ ] The last parameter is `LayoutOverride&& constraints = {}`. It is applied to the
  control's outer element.
  - give it sensible flex defaults: a field grows in a row, a button doesn't

  For example, `SliderField` grows in its row:

  ```cpp
  const auto trackRef = RegisterControl(std::move(track), std::move(constraints).FlexGrow(1));
  ```

- [ ] In a row that fills, a field fills the row like the others. The node view sets
  `SetFieldRowFill` while it draws a node's property row.

  For example, in `Field`:

  ```cpp
  // In a row that fills (SetFieldRowFill), fill the body after the label.
  if (m_fieldRowFill > 0 && !constraints.HasFixedWidth())
      constraints.FlexGrow(1).MinWidth(Pixels{ m_fieldRowFill });
  ```

**Frame and cache**

- [ ] Begin / End pairs follow [Begin and End](../overview/begin-end.md):
  - End is called whatever Begin returned
  - misuse goes to `ReportMisuse`; it isn't fatal

  For example, `Dropdown` calls `EndMenu` whether `BeginMenu` returned true or not:

  ```cpp
  if (BeginMenu(id, valid ? options[size_t(shown)] : std::string_view{}, style,
                theme.menuStyleRef, theme.menuItemRowStyleRef, std::move(constraints)))
  {
      // ...
  }
  EndMenu();
  ```

  And `EndCached` reports a missing `BeginCached` and goes on:

  ```cpp
  if (m_cachedOpen.empty())
  {
      ReportMisuse("GUIApplication: EndCached without BeginCached (ignored)");
      return;
  }
  ```

- [ ] A cached panel keeps its drawing from earlier frames. It is rebuilt when input
  reaches it or its size changes. When the control's drawing changes without either, call
  `Invalidate`, or `RebuildCachedScopesAbove` from layout. Otherwise the cached panel shows
  the old drawing. This happens for:
  - an animation
  - a value set from outside
  - a size learned after layout

  For example, `NodeView` learns its size after layout:

  ```cpp
  // The nodes were centered for last frame's size. A cached panel around the
  // view only rebuilds when its own size changes, so ask for the redraw.
  if (view.lastInnerSize.x != centeredFor.x || view.lastInnerSize.y != centeredFor.y)
      RebuildCachedScopesAbove(canvasID);
  ```

- [ ] State kept between frames doesn't depend on the order in which other controls are
  called.
  - keep per-ID state in the element data store, or in a map keyed by ID

  For example, `SelectableText` keeps its press in the element data store:

  ```cpp
  auto& store = guiStateManager.GetElementDataStore();
  // ...
  store.GetOrCreate<PointerDrag>(id).Press(ev, elementStorage);
  ```

  And `AutocompleteField` keeps its state in a map keyed by ID:

  ```cpp
  AutocompleteState& state = m_autocomplete[id];
  ```

## Press and drag

A press on an element can become a click or a drag. Keep a `Gesture`
(`gui_core/input/gui_gesture.h`) in the control's state for each thing a press can do, and
pass it the events of the element that is pressed. Its phases nest inside the element's
hover:

- Idle: nothing pressed
- Pressed: the button is down, but the pointer hasn't moved far; it may still be a click
- Dragging: it has moved `Px(kDragStartDistance)`, or it drags from the press on

`Gesture<T>` keeps a `T`, the value the drag changes, as it was at the press, in `before`.
Escape puts it back, and the release can commit it as one undo step. `Gesture<>` keeps nothing.

- `Press` when the button goes down. It records where the pointer is and keeps the value.
  It also does what almost every press does, as its `PressOptions` say:
  - takes the keyboard focus, and a text editor that had it lets go (`.focus = false` for
    none, `.focusID` for another element)
  - takes the mouse capture, so the moves, the release and Escape still reach the element
    when the pointer leaves it (`.capture = false` when the press doesn't need it)
  - `.button` for another button than the left one, `.atOnce` for elements that can only
    be dragged, like sizers and scrollbar thumbs

  For example, the curve editor's keys, and its view dragged with the middle button:

  ```cpp
  v->keyDrag.Press(event, es, gsm, CurvesOf(*v));
  v->pan.Press(event, es, gsm, ShownOf(*v), { .button = panButton, .atOnce = true, .focus = false });
  ```

- `TakeFocus(gsm, id)` focuses an element for a press that starts no gesture (a click on
  a row, say).

- `Move` returns true for a move that is part of a drag: once the pointer has moved
  `Px(kDragStartDistance)` in a straight line from the press (`IsDragTravel`), or from the
  press on with `.atOnce`.

  For example, a node in `NodeView`:

  ```cpp
  if (!view.nodeDrag.Move(event, styleManager.Px(kDragStartDistance))) return true;
  ```

- `Release` says whether the press ended as a click or a drag. `before` is still there, for
  the commit.

  For example, the plot's handles:

  ```cpp
  if (v->handleDrag.Release(event) == PointerDrag::Ended::No)
      return false;
  const PlotEdit edit{ v->handleDrag.before, HandleXs(*v) };
  ```

- `Cancel` takes Escape going down on the pressed element. It drops the press and its
  capture, and gives the value back; the moves and the release that follow are ignored.

  For example, the integer `SliderField`:

  ```cpp
  if (auto* s = store.Get<IntSliderState>(event.id); s && s->drag.Cancel(event, gsm, *valuePtr))
      return true;
  ```

- `Reset` drops a press and its value, for example when the control is disabled under it.

- The press itself is the `PointerDrag` in `drag`, for where it began and how far it moved.
  Use a bare `PointerDrag` only where a press only tells a click from a drag, with no focus,
  capture or value to put back (`SelectableText`).

- `LocalDelta` is the distance moved in the element's layout space. It follows a zoomed
  canvas.

  For example, a node in `NodeView`:

  ```cpp
  // The node is inside the canvas: its layout space is node.pos space.
  const int2 idelta = view.nodeDrag.drag.LocalDelta(event, elementStorage);
  ```

- `ScreenDelta` is the distance moved in screen pixels, for moving an OS window.

  For example, a floating toolbar window:

  ```cpp
  // An OS window: it moves in screen pixels.
  const int2 delta = drag.press.drag.ScreenDelta(e.state);
  ```

Also:

- The part of a drawn control under the pointer (a key, a handle, a clip's end) shows it's
  hovered. Keep a `HoverPart<Part>`: on each move, `Track` runs the hit test unless one of the
  control's presses is held (`AnyHeld`), so the part being dragged stays lit; draw with
  `Shown(elementHovered)`.

  For example, the curve editor:

  ```cpp
  v->hover.Track(AnyHeld(v->pan, v->keyDrag, v->tangentDrag, v->boxSelect), [&] {
      CurveViewState::HoverTarget under;
      // ... the key, handle or curve under the pointer
      return under;
  });
  ```

- A drag can be tracked outside element events, for a group or for the whole app. Drop
  such a drag when `InputManager::IsDragAbandoned` says the release won't arrive.

  For example, the reorderable groups:

  ```cpp
  if (m_drag.IsPressed() && ctx.inputManager != nullptr && ctx.inputManager->IsDragAbandoned())
      m_drag = {};
  ```

- For double-clicks, use `DoubleClickTracker::IsDoubleClick`. It uses the OS double-click
  time.

  For example, a node in `NodeView`:

  ```cpp
  if (view.nodeDoubleClick.IsDoubleClick(outerID))
  ```

## Drag and drop inside the application

Any element can be a drag source, and any element can be a drop target. They agree on a
payload: a type number, and a value of any C++ type that goes with it.

- The payload type is a `uint32_t`.
  - the library's own are in `DragPayload`:
    - `DragPayload::Image` carries a `DraggedImage`: the registered image, its size, and its
      RGBA pixels
    - `DragPayload::Files` carries a `DraggedFiles`: paths
  - an application picks its own for its own things, any other non-zero value. A
    four-character code reads well in a debugger.

    ```cpp
    constexpr uint32_t kAssetPayload = 0x41535354;   // 'ASST'
    struct DraggedAsset { AssetID id; };
    ```

- The handlers below are in `gui_core/input/gui_drag_drop.h`, part of `gui_core`, so every
  control and extension uses the same drag and drop.
  - `gui_controls/gui_default_handlers.h` includes it.
  - Drag events, and files dropped from other applications, go to the element under the
    pointer first, then up through its parents until one takes them
    (`DispatchToElementChain`). So a drop target gets them over the elements inside it.
- A drag source is an element with `MakeDragSourceHandler<T>`.
  - a left press arms it, and it becomes a drag once the pointer moves the drag distance. A
    click stays a click.
  - the function gives the payload when the drag starts
  - the last argument draws a ghost of what is dragged by the pointer.
    `ImageDragGhost(image, size)` draws a picture, fitted into 64 x 64 CSS px.

    ```cpp
    element.eventHandler = MakeDragSourceHandler<DraggedImage>(app.guiStateManager, DragPayload::Image,
        [&] { return DraggedImage{ picture, pictureSize, picturePixels }; },
        app.ImageDragGhost(picture, pictureSize));
    ```

  - for a ghost of your own, pass any `DragVisualizer`. It runs every frame of the drag and
    draws in `DragGhostWindowID()`:

    ```cpp
    [&](const DragVisualContext& drag) {
        if (app.BeginCursorGhostWindow(app.DragGhostWindowID(), drag.screenPos))
            app.AddGhostIcon(icon);
        app.EndGhostWindow();
    }
    ```

- A drop target is an element with `MakeDropTargetHandler<T>`.
  - it takes a drag of that payload type whose value is a `T`
  - an optional second function can refuse a payload, for example a folder refusing itself
  - the first function gets the payload and the source's ID at the drop

    ```cpp
    element.eventHandler = MakeDropTargetHandler<DraggedAsset>(kAssetPayload,
        [&](const DraggedAsset& asset, ID /*source*/) { slot.asset = asset.id; },
        [&](const DraggedAsset& asset) { return IsMaterial(asset.id); });
    ```

- While a drag is over the target, `DropTargetID()` returns its ID. Draw it as the drop target
  then.

  ```cpp
  const bool dropHere = app.DropTargetID() == id;
  Element well{ .id = id, .styleRef = dropHere ? wellDropStyle : wellStyle };
  ```

- A payload that refers to data, like `DraggedImage`'s pixels, doesn't copy it. The source
  keeps the data alive while the drag lasts, and in the frame of the drop.
- Escape cancels the drag. Nothing is dropped, and `DropTargetID()` is Invalid again.
- The events behind the helpers, for a handler of your own:
  - `EventType::DragEnter` when the drag comes over the element: return true to take it
  - `EventType::DragOver` each frame it stays, `EventType::DragOut` when it leaves
  - `EventType::Drop` at the release: return true if it took the drop
  - all of them bubble from the element under the pointer up to its parents, as file drops do
  - `event.state.dragPayloadType` is the type, `event.state.DraggedAs<T>()` the value (null
    for another type)
- Elements in a cached panel take drags too. The panel is built again when the drop target
  comes or goes.

## Files from other applications

Files and text can be dragged onto an element from another application.

- While they are dragged over an element, its handler gets `EventType::FileDragOver`.
  - the handler returns true to accept them
  - `FileDragTargetID()` then returns that element, so the control can draw it as the drop
    target
- A drop arrives as `EventType::FileDrop`.
  - the paths are in `state.droppedFiles`, the text in `state.textInput`
  - the handler returns true if it took the drop
- Both events bubble: they go first to the element under the pointer, then to its parents,
  until a handler returns true.
- Disabled elements get neither event.
- What is dropped is only known at the drop, not while it is dragged over.
- Elements in a cached panel get the events too. The panel is built again while the drag
  is over it, as it is under the mouse.

```cpp
element.eventHandler = [&](ElementEvent&& event) {
    if (event.type == EventType::FileDragOver)
        return true;
    if (event.type == EventType::FileDrop)
    {
        for (const std::string& path : event.state.droppedFiles)
            Import(path);
        return true;
    }
    return false;
};
```

A drop no element takes goes to the application's handler:

```cpp
app.SetFileDropHandler([&](const FileDrop& drop) {
    for (const std::string& path : drop.files)
        Open(path);
});
```

No built-in control accepts drops.

One control can take both kinds of drag: a picture dragged from another of its controls and
an image file from another application.

- handle `FileDragOver` and `FileDrop` beside the in-app drag's events
- draw it as the drop target while `DropTargetID()` returns it. That covers both kinds, where
  `FileDragTargetID()` covers files only.

```cpp
EventHandler takesPictures = MakeDropTargetHandler<DraggedImage>(DragPayload::Image,
    [&](const DraggedImage& image, ID) { Show(image.rgba, image.size); });
element.eventHandler = [&, takesPictures](ElementEvent&& event) {
    if (event.type == EventType::FileDragOver)
        return true;
    if (event.type == EventType::FileDrop)
        return OpenImageFile(event.state.droppedFiles);
    return takesPictures(std::move(event));
};
```

## Pen input

A pen on a tablet or pen display drives the pointer as a mouse does.

- Its tip is the left button: a control that works with the mouse works with a pen.
- Every pointer event (moves, presses, releases, the wheel) also carries the pen in
  `event.state.pen`, a `PenState`.
  - `IsPen()`: a pen moved the pointer, not the mouse
  - `eraser`: the pen's eraser end is the one in use
  - `inProximity`, `touching`: near the tablet, and on it
  - `buttons`: the barrel buttons held, bit 0 the first

  ```cpp
  if (event.state.IsPen() && event.state.pen.eraser)
      EraseAt(event.LocalCursor(storage));
  ```

- The pen's values, as far as the pen has them (others stay 0):

  | Field | Range |
  | --- | --- |
  | `pressure` | 0 to 1 |
  | `tilt` | degrees, -90 to 90: x leaning right, y leaning down |
  | `rotation` | the barrel's, degrees -180 to 180, clockwise, 0 up |
  | `distance` | to the tablet, 0 to 1 |
  | `slider` | a finger wheel or slider (an airbrush pen), 0 to 1 |
  | `tangentialPressure` | from squeezing the barrel, 0 to 1 |

- With the mouse, `pressure` is 1 while a button is held and 0 otherwise, so a brush works
  with either:

  ```cpp
  const float width = minWidth + (maxWidth - minWidth) * event.state.pen.pressure;
  ```

- A pressure change with no move reaches the handler with the next pointer event.
  `InputManager::GetPen()` has the latest values at any time.
- Tests give the pen with `InjectPen(pen)` before the pointer events it goes with; a default
  `PenState` hands the pointer back to the mouse.

  ```cpp
  app.InjectPen(PenState{ .pointer = PointerType::Pen, .inProximity = true, .touching = true,
                          .pressure = 0.6f });
  app.InjectMouseDown(at);
  ```

## Controls outside GUIApplication

A library of controls on top of `gui_controls` (such as `gui_views` or `gui_dialogs`), or an
app's own, can't add members to `GUIApplication`. Its controls are free functions in a namespace of its
own, and they take the app.

- The app comes first, then the library's context; the rest is as a member control's
  would be:

  ```cpp
  ratings::Rating(*this, ratingContext, ratingID, stars);   // in your app class
  ```

- What it keeps from frame to frame, and its styles, are a plain struct the app owns and
  passes to each of its controls: a context. The library knows nothing of where it's kept.
- What has to happen once a frame, or at cleanup, are functions the app calls itself, at
  the right point: the end of `OnGUI`, before its own `Cleanup`.

  ```cpp
  namespace ratings
  {
      struct Context
      {
          StyleRef starStyle{};
          uint32_t stylesGeneration = 0;
      };

      void Rating(GUIApplication& app, Context& context, ID id, int& stars, LayoutOverride&& constraints = {});
      void EndGUI(GUIApplication& app, Context& context);    // last in OnGUI
      void Cleanup(GUIApplication& app, Context& context);   // before GUIApplication::Cleanup
  }
  ```

- Styles come from the theme by their CSS classes. A theme load clears every `StyleRef`, so
  look them up again when `app.StylesGeneration()` changes:

  ```cpp
  if (context.stylesGeneration != app.StylesGeneration())
  {
      context.starStyle        = app.theme.GetStyle("rating-star");
      context.stylesGeneration = app.StylesGeneration();
  }
  ```

- A lambda that runs later (an event handler, a post-layout callback) holds a pointer to
  the context, which lives as long as the app.
  - `std::function` keeps what a lambda holds inline up to 48 bytes (MSVC); beyond that, it
    allocates. For a handler made for every row or node each frame, keep its captures small:
    a reference to the context, and values, rather than a reference to each part of it.
- Work at points of the frame `OnGUI` doesn't reach (before the frame is built, after its
  input, before a theme reload clears the styles) is registered once, after `Initialize`,
  with the hooks the app offers. `docking::Install` does it this way:

  ```cpp
  app.OnFrameStage(FrameStage::PreConstruct, [&app, &context] { BeginFrame(app, context); });
  app.OnInputDispatched([&app, &context](std::span<const ID> actedOn) { ReportChangedPanels(app, context, actedOn); });
  app.OnBeforeStylesCleared([&app, &context] {
      for (DockingLayout* layout : context.layoutsThisFrame)
          if (layout) DisableAllPanels(app, context, *layout);
  });
  ```

  - A hook holds the context by reference, so the context can't move: delete its copy
    constructor.
  - Cleanup stays a function the app calls: `GUIApplication`'s destructor may run its
    `Cleanup` after the app's own members are gone.
- What it keeps in the saved UI state goes through `PersistJson`: what its `save` function
  gives is kept under a section and a key, and `RestoreUIState` hands it to its `restore`
  function. `views::PersistTable` is built on it.
- What a control inside `GUIApplication` uses that isn't otherwise public is in the
  "For controls outside GUIApplication" group of `gui_application.h`:
  - `ScheduleFrameAt`: a frame at a later time, for a control that changes by itself
  - `CloseOnPressOutside`: a popover that closes on a press elsewhere
  - `RetireWindow`: close a popup window whose state went
  - `AppColorStyle`: a color style of the control's own, for a color the app gives
  - `ButtonGroupItemStyle` and `NoteButtonGroupItem`: a button of its own inside
    `BeginButtonGroup`
  - `LastStatusBar`: where a window's status bar is
  - `StylesGeneration`: when to look the styles up again
  - `ReportMisuse`: an End without its Begin, and the like
  - `RegisterTabStop`: a control in the Tab order
  - `TitleBarCaption`: a strip in the title bar that drags the window
  - `ClaimCommandMode`: the command mode while the focus is in the control
  - `RebuildCachedScopesAbove`: a cached scope around the control built again
  - `ContextMenuScreenPos`: where the context menu opening was asked for
  - `PendingLabelText`: the label just before the control, for a popup's title
  - `BeginFieldBox` and `EndFieldBox`: a field with a caption or a unit
  - `SetFieldRowFill`: fields that fill their row (a node's property row)
  - `ClaimSwatchStyle`, `NoteSwatchClaim` and `ReplayedSwatches`: color swatches
  - `CollectPropagatedAncestors`: the elements around one that show its state
  - `ReorderDrag`, `CurrentTabBar`, `CurrentTab` and `CurrentWindowID`: the drag and the
    tab bar, tab and window being built
  - `OnFrameStage`, `OnInputDispatched` and `OnBeforeStylesCleared`: the hooks above
  - `PersistJson`, `SaveWindowPlace`, `ReadWindowPlace` and `RestoreWindowPlace`: saved UI state
- In `GUITheme`: `VariableColor`, a theme color looked up again after each load, and
  `RegisterDropdownParts`, a dropdown trigger's text and arrow parts.

## Decide for each control

Do it the same way as similar controls:

| Feature | When | How |
| --- | --- | --- |
| Drag to change | Numbers, sliders, colors | A `Gesture` (see Press and drag). Escape during the drag puts the value back. |
| Edit as text | A value that can also be typed, like a slider's number | A click starts typing. Enter keeps the text, Escape cancels. |
| Context menu | Actions besides the control's main one | `BeginContextMenu(id)`. It opens on a right-click, Shift+F10 or the Menu key. |
| Move in a list | Items the user puts in order: rows, tabs, columns | Drag the item, or press Alt + an arrow key on the focused item. A reorderable group does both. |
| Close | Items that can be closed, like tabs | A "Close" item in the context menu, and Ctrl+W / Ctrl+F4 on the focused item |
| Pan and zoom | A canvas the user moves around in: a graph, a plot, a timeline | `PanDragButton` for the middle button (or Alt + left) and `NavigateByWheel` with `GetWheelMode()` for the wheel and a pinch (see Panning and zooming in Common conventions). Never the right button: it opens menus. |
| Drag and drop | Values that move from one control to another | `MakeDragSourceHandler<T>` and `MakeDropTargetHandler<T>` with a payload type both know (see Drag and drop inside the application). Draw the element as the drop target while `DropTargetID` returns it. |
| Files dropped on it | Controls that import or open files | `FileDragOver` and `FileDrop` (see Files from other applications). Draw the element as the drop target while `DropTargetID` returns it. |
| Copy and paste | Values that can be written as text | Ctrl+C / Ctrl+V while the control has the focus |
| Placeholder text | Empty text fields | A hint in the hint style, shown while the field is empty |
| Validation | Text that must be a number, a name, ... | A validator on the editable text |
| Units and limits | Numbers | `NumericFieldConfig` (`minVal`, `maxVal`, `stepPerPixel`) and a label for the unit |
| Icon | Buttons, toggles, list items, menu items | A `GUIContent` with an icon. `-tachyon-icon-side` in CSS says on which side it goes. |
| Mixed value | Editors for several selected objects | Indeterminate (see States) |
| Read-only | Values that are shown, not edited | The control can be focused and its text selected, but not edited |
| Transition | State changes worth animating | Style states blend into each other. An on/off state such as Selected blends only with `ElementFlags::AnimatesSelected`. |
