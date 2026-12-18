# Tooltips and message dialogs

## Tooltips

A tooltip is a small box of text that appears next to a control when the pointer rests on
it, to say what the control does. The control it belongs to is its target.

```cpp
void SetTooltip(ID targetID, std::string_view text);
void SetTooltip(ID targetID, IconID icon, std::string_view text);
void SetTooltip(ID targetID, std::string_view text, std::string_view shortcut);
void SetTooltip(ID targetID, IconID icon, std::string_view text, std::string_view shortcut);
void SetTooltip(std::string_view text);           // the control just drawn
void SetTooltip(std::string_view text, std::string_view shortcut);
void SetTooltip(ID targetID, std::string_view text, std::string_view note, std::string_view shortcut);
void SetTooltip(ID targetID, IconID icon, std::string_view text, std::string_view note, std::string_view shortcut);
void SetTooltip(std::string_view text, std::string_view note, std::string_view shortcut);
void SetTooltip(ID targetID, const PropertyHelp& help);
void SetTooltip(const PropertyHelp& help);        // the control just drawn
void SetErrorTooltip(ID targetID, std::string_view message);
void SetErrorTooltip(std::string_view message);   // the control just drawn
bool BeginTooltip(ID targetID);
bool BeginTooltip();                              // the control just drawn
void EndTooltip();
```

- `SetTooltip` shows text, and an optional icon.
  - It shows when the pointer rests on the target.
  - It shows at once when Tab moves the keyboard focus to the target.
- `shortcut` is the key that does the same thing, shown in a small box after the text.
  - `CommandButton` fills it in from its command.
- `note` is a second, muted line under the text, left out when empty.
  - the shortcut chip stays after the text, on the first line
  - for example, why a disabled control is disabled
- A `GUIContent` with a tooltip also sets one.
- No tooltip shows while a mouse button is held down. A press, a key, scrolling or an
  open menu hides it.

```cpp
Button(saveIcon, [this] { Save(); });
SetTooltip("Save scene", "Ctrl S");
```

```cpp
Button({ saveIcon, "Save", "Write the file to disk" }, [this] { Save(); });   // the third part is the tooltip
```

`BeginTooltip` is for a tooltip with any content, not only text.

- It returns `true` while the tooltip is showing. Build the content only then.
- Always call `EndTooltip`.

```cpp
Image(preview, LayoutOverride::FixedSize(48, 48));
if (BeginTooltip())
{
    Text("forest_floor.png");
    Image(preview, LayoutOverride::FixedSize(256, 256));
}
EndTooltip();
```

Without a target, the tooltip belongs to the control just drawn:

- its outer element
- the parts drawn after it, such as a checkbox's label or a slider's value
- but not a popup it opened
- Controls made of several parts, such as a color field or a breadcrumb, show it over
  every part.

When the hovered element and a control around it both have a tooltip, the one declared
first wins. So a control's tooltip beats the tooltip of the row it's in.

```cpp
Button(gridIcon, [this] { showGrid = !showGrid; });
SetTooltip(showGrid ? "Grid on" : "Grid off");
```

Where it appears:

- below the target, or above it if there's no room below
- kept on screen, with its arrow still pointing at the target's text
- lined up sideways with the target's text:
  - start-aligned text: at the text's start
  - end-aligned text: at the text's end
  - centered text, no text, or a target on a canvas that is panned or zoomed: centered

It fades in over 100 ms and out over 80 ms, but not with reduced motion.

How long the tooltips wait is set on `tooltipManager`, a member of `GUIApplication`:

| `TooltipManager` (`tooltipManager`) | Default | Meaning |
| --- | --- | --- |
| `delaySeconds` | 0.5 | Rest time before a tooltip shows |
| `warmSeconds` | 0.5 | Moving to another target within this time shows its tooltip at once |
| `hideSeconds` | 0.1 | Time a tooltip stays after the pointer leaves, unless the next target has one |

```cpp
tooltipManager.delaySeconds = 0.25f;   // show tooltips sooner
```

The CSS classes:

- `tooltip-frame` for the see-through window that holds it
- `tooltip` for the box
- `tooltip-text`
- `tooltip-shortcut`

The colors: `--tooltip-bg`, `--tooltip-border`, `--tooltip-text`, `--tooltip-chip`,
`--tooltip-chip-text` and `--shadow-tooltip`.

### Property help

Property help is a larger tooltip that explains a setting, such as a field in an
inspector. A `PropertyHelp` has three parts, and empty ones are left out:

- `title`
- `description`
- `footer`, for the property's API path and type. It's in a monospace font, under a line.

It shows in a 268 px wide tooltip, on the popup surface.

A `Label` or `DragLabel` with help gets a dotted underline, unless you gave it your own
style.

- The underline sits a couple of pixels below the text, inside its line, so it shows however
  tall the label is: alone on its line, in a row, or in a label group.

The CSS classes:

- `tooltip-rich`, `tooltip-title`, `tooltip-description` and `tooltip-footer` for the
  tooltip
- `label-help`, `group-label-help`, `drag-label-help` and `group-drag-label-help` for the
  labels
- The shadow color is `--shadow-popup`.

```cpp
Label("Cast shadows");
SetTooltip(PropertyHelp{ "Cast shadows",
                         "Whether this mesh casts shadows from directional, spot and point lights.",
                         "MeshRenderer.castShadows (bool)" });
Checkbox(castShadows);
```

### A value that isn't accepted

`SetErrorTooltip` says why a value is rejected.

- It shows on the popup surface, with a 1 px border in the error color.
- Pair it with `BeginInvalid`, which gives the control an error border and a glow around
  it.
- Text and number fields also get an error icon at their end.
- The CSS classes: `tooltip-error` and `tooltip-error-text`.

```cpp
BeginInvalid();
Field(opacity);
SetErrorTooltip("Value must be between 0 and 1");
EndInvalid();
```

### A disabled control

- A disabled control still shows its tooltip.
  - Under the pointer it isn't hovered: it's `InteractionState::GetHoveredDisabledID`.
- Pass the reason it's disabled as `SetTooltip`'s `note`: a second, muted line.
  - The note shows whenever it's given, so pass it only while the control is disabled.
- A tooltip declared inside `BeginDisabled` isn't itself disabled. The same goes for
  `BeginSelected` and `BeginInvalid`.
- The CSS classes: `tooltip-lines` for the box with several lines, `tooltip-note` for the
  muted line, `tooltip-row` for the text and its shortcut chip when both lines show.
- The muted line's color is `--tooltip-muted`.

```cpp
if (!signedIn) BeginDisabled();
Button("Publish", [this] { Publish(); });
SetTooltip("Publish to asset store", signedIn ? "" : "Sign in to enable publishing", {});
if (!signedIn) EndDisabled();
```

Node pins have their own tooltips: see [Node view](node-view.md).

### Text cut short

When text doesn't fit and is cut short, hovering it shows the whole text. This is
automatic: there's nothing to declare.

- The text can be cut by its own ellipsis, or by a box around it, such as a narrow row.
- The full text shows right over the cut text, in the same font, position and alignment.
  - An icon beside the text is included.
  - Under or over an icon, like a grid item's name, it's just the text's line, without
    the icon.
- It works for the part under the pointer, and for the focused control after Tab.
- The target's own tooltip takes precedence.
- It's not shown for:
  - text in fields
  - wrapping text
  - text out of sight
  - text on a canvas that is panned or zoomed
- The CSS classes:
  - `tooltip-expand` for the box: tooltip colors, 4 px radius, 6 px on each side, no arrow
  - `tooltip-expand-text`, for the text color only


## Message dialogs

Message dialogs, toasts and banners are in the dialogs library, not in `GUIApplication`.
So are the progress controls and `BusyButton`.

- Link `TachyonUI::gui_dialogs` and include `<gui_dialogs/gui_dialogs.h>`.
- They're in namespace `tachyon::dialogs`, as are their types (`dialogs::ToastDesc`,
  `dialogs::MessageDialogDesc`).
- What they keep from frame to frame (the toasts shown, a dialog's dimmed windows, their
  styles) is a `dialogs::Context` your app owns, for example a member of your app class.
  - Each dialog function takes the app first, then the context:

    ```cpp
    dialogs::ShowToast(*this, dialogContext, dialogs::ToastDesc{ .title = "Saved" });   // in your app class
    dialogs::ShowToast(app, dialogContext, dialogs::ToastDesc{ .title = "Saved" });     // anywhere else
    ```

  - Call `dialogs::EndGUI` last in `OnGUI`, every frame. It brings the toasts over the rest
    of their window, dims the windows under a message dialog, and drops what dialogs no
    longer built held.
  - Call `dialogs::Cleanup` before the app's own cleanup, to give back what the dialogs
    hold.

    ```cpp
    class MyApp : public tachyon::GUIApplication
    {
        tachyon::dialogs::Context dialogContext;

        void OnGUI() override
        {
            // ... the windows, with their dialogs
            tachyon::dialogs::EndGUI(*this, dialogContext);
        }

        void Cleanup() override
        {
            tachyon::dialogs::Cleanup(*this, dialogContext);
            GUIApplication::Cleanup();
        }
    };
    ```

  - Don't name the context `dialogs`: it would hide the namespace, and `dialogs::ShowToast`
    would no longer compile.
  - Their styles are in `dialogs::GetStyles(app, dialogContext)`, looked up again after
    each theme load.

### MessageDialog

A message dialog asks the user a question, with a button for each answer, such as
"Cancel" and "Quit".

```cpp
int dialogs::MessageDialog(GUIApplication& app, Context& context, ID id, const dialogs::MessageDialogDesc& desc, StyleRef style);
```

- It's centered, and modal: the user can't use the rest of the app until they answer.
- Call it every frame for as long as you're asking.
- It returns the index of the chosen button once, in the frame after the click. Otherwise
  it returns -1.

Keyboard:

- Esc and the close button choose `cancelButton`.
- Alt plus a button's first letter chooses that button.
- The default button starts with the focus. Tab cycles through the dialog.

| `dialogs::MessageDialogDesc` field | Meaning |
| --- | --- |
| `icon` | `dialogs::MessageIcon::Warning`, `Quit`, `Question`, `Info` or `Error` |
| `title` | The question |
| `message` | One or two sentences on what happens; a long one wraps beside the icon |
| `buttons` | Span of `dialogs::MessageButton`: `label`, `kind` (`Secondary`, `Primary`, `Danger`), `alignLeft` |
| `defaultButton` | |
| `cancelButton` | -1 means the default button |
| `items` | Affected items, each with an optional color dot, note and checkbox |
| `dontAskAgain` | `bool*`; when set, the dialog shows the checkbox |
| `details` | Expandable technical text |
| `input` | `std::string*`; when set, a text field editing it, under the message. The keyboard starts in it, and Enter in it chooses the default button |

The CSS classes:

- `message-box`, and `message-box-*` for its parts
- `dialog-button`, `dialog-button-primary` and `dialog-button-danger` for the buttons

```cpp
static constexpr dialogs::MessageButton kButtons[] = {
    { .label = "Cancel" },
    { .label = "Quit", .kind = dialogs::MessageButtonKind::Danger },
};
const int choice = dialogs::MessageDialog(*this, dialogContext, quitDialogID, dialogs::MessageDialogDesc{
    .icon = dialogs::MessageIcon::Quit, .title = "Quit?", .message = "Unsaved edits will be lost.",
    .buttons = kButtons, .defaultButton = 0, .cancelButton = 0 });
if (choice == 1) applicationQuit = true;
if (choice >= 0) asking = false;
```

A dialog that lists the affected files and offers "Don't ask again":

```cpp
// members: bool asking; bool dontAskAgain; bool saveScene = true
const dialogs::MessageDialogItem affected[] = {
    { .name = "Forest.level", .meta = "12 edits", .checked = &saveScene },
};
static constexpr dialogs::MessageButton kSaveButtons[] = {
    { .label = "Don't save", .alignLeft = true },
    { .label = "Cancel" },
    { .label = "Save", .kind = dialogs::MessageButtonKind::Primary },
};
const int answer = dialogs::MessageDialog(*this, dialogContext, dialogs::MessageDialogDesc{
    .icon = dialogs::MessageIcon::Warning, .title = "Save changes before closing?",
    .buttons = kSaveButtons, .defaultButton = 2, .cancelButton = 1,
    .items = affected, .dontAskAgain = &dontAskAgain });
if (answer >= 0) asking = false;
```

A dialog that asks for a name:

```cpp
// members: bool naming; std::string layoutName
static constexpr dialogs::MessageButton kNameButtons[] = {
    { .label = "Cancel" },
    { .label = "Save", .kind = dialogs::MessageButtonKind::Primary },
};
const int answer = dialogs::MessageDialog(*this, dialogContext, dialogs::MessageDialogDesc{
    .icon = dialogs::MessageIcon::Question, .title = "Save this layout as?",
    .message = "Saved layouts can be picked for any document.",
    .buttons = kNameButtons, .defaultButton = 1, .cancelButton = 0, .input = &layoutName });
if (answer == 1) presets.Save(layoutName, docking::SaveDockLayout(document.layout));
if (answer >= 0) naming = false;
```

The color picker and gradient editor dialogs open from `ColorField` and `GradientField`.

### Toasts

A toast is a short message that pops up in a corner of the window and goes away by
itself, such as "Build succeeded". It doesn't interrupt the user.

```cpp
dialogs::ToastID    dialogs::ShowToast(GUIApplication& app, Context& context, dialogs::ToastDesc desc);
dialogs::ToastDesc* dialogs::FindToast(GUIApplication& app, Context& context, dialogs::ToastID toast);
void       dialogs::DismissToast(GUIApplication& app, Context& context, dialogs::ToastID toast);
void       dialogs::Toasts(GUIApplication& app, Context& context);
```

- `ShowToast` adds a toast.
- Call `dialogs::Toasts(app, dialogContext)` last in a window. It draws the toasts:
  - in the bottom-right corner, 16 px from the edges
  - or, in a window with a status bar (`BeginStatusBar`), 16 px above it, so it stays readable
  - over the content
  - with the newest nearest the corner
- Past four toasts, the older ones fold into a "+N earlier" pill.
- How long a toast stays:
  - An error toast stays until it's dismissed, by its close button or by `DismissToast`.
  - Others go after about 6 s, counted only while the pointer isn't over them.
  - A toast with a `progress` below 1 stays.
- `FindToast` returns the toast's `dialogs::ToastDesc`, to update its progress, body or title. It
  returns null once the toast is gone.
- Clicking an action runs it, and dismisses the toast.
- The body wraps. The title is one line, cut short with an ellipsis, with the full text in
  a tooltip.
- Set `age` to show how long ago it happened ("4 min").

| `dialogs::ToastDesc` field | Meaning |
| --- | --- |
| `severity` | `dialogs::Severity::Info`, `Success`, `Warning`, `Error`: icon and circle color |
| `title`, `body` | |
| `monospaceBody` | For code or file locations |
| `progress` | Optional bar, 0 to 1 |
| `actions` | `dialogs::ToastAction` list (`label`, `onClick`); the first uses the link color |
| `icon` | In place of the severity's icon, such as an up arrow for an upload; the circle keeps the severity's color |

The CSS classes:

- `toast-stack`
- `toast`
- `toast-circle-<severity>`
- `toast-title`, `toast-time`, `toast-body` and `toast-body-mono`
- `toast-progress` and `toast-progress-fill`
- `toast-action` and `toast-action-secondary`
- `toast-dismiss`
- `toast-earlier`

```cpp
dialogs::ShowToast(*this, dialogContext, dialogs::ToastDesc{ .severity = dialogs::Severity::Error, .title = "Shader compile failed",
                     .body = "Terrain.shader:118", .monospaceBody = true,
                     .actions = { { "Show log", [this] { ShowLog(); } } } });
```

A toast with a progress bar, updated every frame, and drawn last in the window:

```cpp
// Once: member dialogs::ToastID uploadToast
uploadToast = dialogs::ShowToast(*this, dialogContext, dialogs::ToastDesc{ .title = "Uploading build", .progress = 0.0f });

// Each frame, inside the window:
if (dialogs::ToastDesc* upload = dialogs::FindToast(*this, dialogContext, uploadToast))
{
    upload->progress = uploadDone;   // member: float uploadDone, 0 to 1
    if (uploadDone >= 1.0f)
        upload->title = "Uploaded build";
}
dialogs::Toasts(*this, dialogContext);
```

```cpp
Button("Cancel upload", [this] { dialogs::DismissToast(*this, dialogContext, uploadToast); });
```

### Banner

A banner is a message across the top of a panel, tinted in the color of its severity.

```cpp
void dialogs::Banner(GUIApplication& app, Context& context, ID id, dialogs::Severity severity, const GUIContent& message, std::span<const dialogs::BannerAction> actions = {},
            LayoutOverride&& constraints = {});
```

- Its icon is `message.icon`, or else the severity's icon.
- Its actions sit on the right. Each is one of:
  - `dialogs::BannerActionKind::Primary`: an accent button
  - `Secondary`: a plain button
  - `Link`
- The CSS classes:
  - `banner-<severity>`
  - `banner-message-<severity>`
  - `banner-primary`, `banner-secondary` and `banner-link`

```cpp
const dialogs::BannerAction actions[] = {
    { "Discard", [this] { Discard(); } },
    { "Save",    [this] { Save(); }, dialogs::BannerActionKind::Primary },
};
dialogs::Banner(*this, dialogContext, idManager.AllocateDynamicID("unsaved"), dialogs::Severity::Warning, "Scene has unsaved changes", actions);
```

```cpp
const dialogs::BannerAction links[] = { { "Learn more", [this] { showHelp = true; }, dialogs::BannerActionKind::Link } };
dialogs::Banner(*this, dialogContext, dialogs::Severity::Info, "This project uses an older file format.", links);
```

---

[Previous: Menus](menus.md) | [Controls](../controls.md) | [Next: Lists and reorderable groups](lists.md)
