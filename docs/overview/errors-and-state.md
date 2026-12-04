# Errors and saved state

## Errors

Functions that can fail return `Result<T>`:

- It holds either the value or an `Error`.
- An `Error` has an `ErrorCode` and a message.
- It converts to true when it holds the value.

```cpp
if (tachyon::Result<void> result = app.Initialize(); !result)
    std::fprintf(stderr, "%s\n", result.GetError().message.c_str());
```

- Value access: `Value()`, `operator*`, `operator->`, `ValueOr(fallback)`.
- Error codes: `Failed`, `InvalidArgument`, `NotFound`, `ParseFailed`, `Unsupported`,
  `OutOfMemory`, `DeviceLost`.
- These return a `Result`:
  - `Initialize`
  - `Run`
  - `RecordFrame`
  - `ReadWindowPixels`
  - `RestoreUIState`
- `ThemeReloadResult()` gives the outcome of the last `RequestReloadTheme`:

  ```cpp
  if (const Result<void>& reload = ThemeReloadResult(); !reload)
      Text(reload.GetError().message);
  ```


## Saved UI state

The library saves UI state as JSON text, and you store that text where you like. Register
once what to keep:

- Each thing is registered under a key, a string you choose. Keys must stay the same
  between runs.
- The objects you name must outlive the call.

```cpp
PersistWindow("main", mainWindowID);         // position, size, mode and monitor
docking::PersistDocking(*this, dockingContext, "dock", dockingLayout);   // panels by type, else title
PersistValue("zoom", zoom);                  // an app setting (bool, int, float, string)
views::PersistTable(*this, "assets", tableState, columns); // column widths and order
```

There is also:

- `PersistToolbars`
- `PersistJson`, for a library's own state: what its `save` function gives is kept under a
  section and a key, and `RestoreUIState` gives it back to its `restore` function.
  - `views::PersistTable` is built on it, in the `"tables"` section:

  ```cpp
  PersistJson("tables", "assets", save, restore);   // save: JsonValue(), restore: void(const JsonValue&)
  ```

- `PersistThemeVariables`, for the changes made to each palette with `SetThemeVariable`:

  ```cpp
  PersistThemeVariables("themeVariables");
  ```

- `PersistShortcuts`, for the shortcuts the user changed. Register the commands before
  `RestoreUIState`; the others keep the shortcuts the app gives them:

  ```cpp
  PersistShortcuts("shortcuts", commandManager);
  ```

- `docking::PersistDocuments`, for each main window's documents (see Documents in
  [Tabs, docking and toolbars](../controls/tabs-docking-toolbars.md))
- `docking::PersistLayoutPresets`, for the layout presets the user saved and the file types' presets
  (see Layout presets in [Tabs, docking and toolbars](../controls/tabs-docking-toolbars.md)):

  ```cpp
  docking::PersistLayoutPresets(*this, "layouts", presets);
  ```

### A panel's own view

A panel can keep its own view with its layout: a pan and zoom, a camera, the page open.

- Give the panel `saveState` and `restoreState`.
  - `saveState` returns the view as text; an empty string keeps nothing.
  - `restoreState` gets that text back when the layout comes back.
- It's saved with the layout of a `docking::PersistDocking` layout or a `docking::PersistDocuments` document.
- It comes back to the panel of the same key (its type, else its title):
  - in `RestoreUIState`, for a `docking::PersistDocking` layout;
  - in `docking::RestoreDocumentLayout`, for a document.
- Several panels of one kind each keep their own: they're matched in the order they're in
  in the dock tree.
  - For example, of two Viewports side by side, the left one gets the left one's camera
    back.
- Each library has `SaveViewState` and `RestoreViewState` for its own views:
  - a node view's pan and zoom (`nodes::NodeViewState`, in `<gui_nodes/gui_nodes.h>`);
  - the part of a curve plot in view (`curves::CurveViewState`, in `<gui_curves/gui_curves.h>`);
  - the settings page open (`views::SettingsPanelState`, in `<gui_views/gui_views.h>`), by its name;
  - and in the examples, the part of a timeline in view (`app_controls::TimelineViewState`) and
    a viewport's camera (`app_controls::ViewportCamera`), in `<app_controls/gui_app_controls.h>`.

```cpp
const ID graphPanel = docking::CreatePanel(*this, dockingContext, layout.panels, "Graph", IconID::Invalid, [this] { GraphPanel(); });
layout.panels[graphPanel].saveState    = [this] { return nodes::SaveViewState(graph); };
layout.panels[graphPanel].restoreState = [this](std::string_view state) { nodes::RestoreViewState(graph, state); };
```

Set up a view's defaults before its state is restored, not the first time it's drawn, or
they replace what came back.

Save and restore:

```cpp
std::string json = app.SaveUIState();                        // e.g. after Run()

if (tachyon::Result<void> restored = RestoreUIState(json); !restored)
    std::fprintf(stderr, "UI state not restored: %s\n", restored.GetError().message.c_str());
```

- `RestoreUIState` applies everything at once, except windows. Those apply the next time
  you declare them.
- Unknown keys, panels and columns are skipped.

Window placement on restore, in order:

1. The monitor it was saved on.
2. If that is gone, the same place on a monitor of the same size.
3. Otherwise the primary monitor, resized to fit its work area.
4. If the top edge would still be off every monitor, only the size is restored.

The demo calls the `Persist*` functions and `RestoreUIState` at the end of `Initialize`,
and `SaveUIState` after `Run()` returns.

---

[Previous: Return values, content and units](values.md) | [Overview](../overview.md)
