# Tabs, docking and toolbars

## Tabs

### BeginTabBar / Tab

A tab bar is a row of tabs. The user clicks a tab to show its content. Only one tab is
selected at a time.

- `*selectedIndex` is the index of the selected tab.
- The user changes it with a click or with the arrow keys.
- The content under the bar is yours to build, from `*selectedIndex`.

| Input | Effect |
| --- | --- |
| Drag a tab | Reorders; calls `onReorder(from, to)` |
| `onClose(index)` set | "Close Panel" context menu (Shift+F10), Ctrl+W / Ctrl+F4 close the focused tab |
| Alt+Left / Right | Moves the focused tab (clicking a tab focuses it) |

```cpp
// members: std::vector<std::string> openFiles; int selectedFile = 0
BeginTabBar(&selectedFile,
            [this](int from, int to) {
                std::string moved = std::move(openFiles[size_t(from)]);
                openFiles.erase(openFiles.begin() + from);
                openFiles.insert(openFiles.begin() + to, std::move(moved));
            },
            [this](int index) { openFiles.erase(openFiles.begin() + index); });
for (const std::string& file : openFiles)
    Tab(file);
EndTabBar();
```

When the tabs don't fit in the bar, its `TabBarLayout` decides what happens. The user
switches it per bar, from the context menu of the bar, of a tab or of the "+N" button:

- **One row** ("Collapse Rows", the default): the first tabs that fit, then a "+N" button
  that lists the rest.
  - The selected tab is always shown. It takes the place of the last tabs that fit, so
    the arrow keys and Home/End reach the listed tabs too.
  - A `Tab` that is in the list builds nothing and returns false.
  - What fits is worked out from the previous frame's sizes, so after a resize the bar
    settles one frame later.
- **Several rows** ("Multiple Rows"): all tabs, wrapping onto more rows.
  - Dragging a tab to another row moves it there.
  - The arrow keys and Alt+arrows continue across rows.

Where the choice is kept:

- Pass `layout` to keep the choice yourself.
- Otherwise the bar remembers it by its ID, for as long as the app runs.
- A docked tab group (see [Docking](#docking)) stores it on its dock node, so it's saved
  with the layout.

`onDragOut` and `dragVisualizer` work as in the
[reorderable group](lists.md#beginreorderablegroup--beginreorderableitem):

- `onDragOut` gets a tab released outside the bar.
- `dragVisualizer` runs every frame while a tab is dragged outside the bar, to draw it.

`TabBarOptions`:

| Field | Effect |
| --- | --- |
| `closeLabel` | Text of the close item ("Close Panel") |
| `listHidden = false` | No "+N" button, for listing hidden tabs yourself |
| `layoutMenu = false` | No "Collapse Rows" / "Multiple Rows" choice |
| `dropArea` | Element around the bar that counts as the bar while dragging: reorders inside, past the last tab goes to the end; only outside it drags out |

```cpp
bool BeginTabBar(ID id, int* selectedIndex, std::function<void(int, int)> onReorder,
                 std::function<void(int)> onClose = nullptr,
                 std::function<void(int, int2)> onDragOut = nullptr,
                 std::function<void(int, int2)> dragVisualizer = nullptr,
                 StyleRef style = {}, LayoutOverride&& constraints = {},
                 TabBarLayout* layout = nullptr, const TabBarOptions& options = {});
void EndTabBar();
bool Tab(ID id, const GUIContent& content, StyleRef style, LayoutOverride&& constraints = {});
bool BeginTab(ID id, const GUIContent& content, StyleRef style, StyleRef contentStyle,
              LayoutOverride&& constraints = {});
void EndTab();
```

A bar that keeps its layout in a member, always on several rows, with its own close label:

```cpp
// members: ID tabsID = idManager.CreateStaticID(); TabBarLayout tabLayout = TabBarLayout::Rows
BeginTabBar(tabsID, &selectedFile, nullptr,
            [this](int index) { openFiles.erase(openFiles.begin() + index); },
            nullptr, nullptr, {}, {}, &tabLayout,
            TabBarOptions{ .closeLabel = "Close File", .layoutMenu = false });
for (const std::string& file : openFiles)
    Tab(file);
EndTabBar();
```

`BeginTab` and `EndTab` are for tabs with more in them than an icon and text.

- `BeginTab` draws the icon and text, in `contentStyle` (default `tab-content`).
- Then comes what you add before `EndTab`.
- Always pair it with `EndTab`.
- If `BeginTab` returns false, the tab is in the "+N" list. Add nothing to it then.

```cpp
if (BeginTab(errorsTabID, "Errors", theme.tabStyleRef, theme.tabContentStyleRef))
    Text(std::to_string(errorCount));   // members: ID errorsTabID; int errorCount
EndTab();
```

- The forms without an ID make one from the place they're called from. See
  [IDs](../overview/ids.md).
- The CSS classes:
  - `tab-bar`
  - `tab`
  - `tab-content`
  - `tab-overflow` for the "+N" button. Its list uses the menu classes.
- In the several-rows layout the bar's style gets `flex-wrap: wrap`
  (`StyleManager::WithFlexWrap`). In the one-row layout it gets `nowrap`.

```cpp
BeginTabBar(idManager.AllocateDynamicID("tabs"), &selectedTab, nullptr);
Tab("First");
Tab("Second");
EndTabBar();
Text(selectedTab == 0 ? "Content of the first tab" : "Content of the second tab");
```


## Docking

- Docking is in the docking library, not in `GUIApplication`:
  - link `TachyonUI::gui_docking` and include `<gui_docking/gui_docking.h>`
  - it's in namespace `tachyon::docking`, as are its types and functions
    (`docking::DockingLayout`, `docking::MakeLeaf`)
  - each function takes the app first, then a `docking::Context` your app owns, for example
    a member of your app class
  - it works at points of the frame `OnGUI` doesn't reach, so the app installs it once,
    after `GUIApplication::Initialize`, and cleans it up before `GUIApplication::Cleanup`:

    ```cpp
    docking::Context dockingContext;   // a member of your app class

    docking::Install(*this, dockingContext);   // in Initialize
    docking::BeginDockingContainer(*this, dockingContext, dockID, &layout);
    docking::Cleanup(*this, dockingContext);   // in Cleanup
    ```

  - its styles are in `docking::GetStyles(app, dockingContext)`

### BeginDockingContainer / EndDockingContainer

Docking lets the user arrange the parts of a window, called panels, by dragging them
around. A panel is a part of the UI with a title, such as "Scene" or "Log".

- The panels sit in a tree of splits, stored in a `DockingLayout`.
  - A split divides its space between two children, side by side or one above the other.
  - Each node of the tree is a dock node: a split, or a leaf.
  - Each leaf is a tab group: a tab bar with one tab per panel, showing the selected one.
- The user drags a panel's tab to:
  - move it within its tab group
  - dock it on another leaf
  - float it outside the window, in a window of its own
- Create each panel once, with `CreatePanel`. Its callback builds the panel's content.

```cpp
ID   CreatePanel(GUIApplication& app, Context& context, std::unordered_map<ID, docking::Panel>& panels, std::string title, IconID icon,
                 std::function<void()> onPanelGUI, std::string panelType = {},
                 std::function<void()> onEnable = {}, std::function<void()> onDisable = {});
bool BeginDockingContainer(GUIApplication& app, Context& context, ID id, docking::DockingLayout* layout, StyleRef style, LayoutOverride&& constraints = {});
bool BeginDockingContainer(GUIApplication& app, Context& context, ID id, docking::DockingLayout* layout, LayoutOverride&& constraints = {});
void EndDockingContainer(GUIApplication& app, Context& context);
void EmitFloatingDockWindows(GUIApplication& app, Context& context);
```

- Build the tree with `MakeLeaf` and `MakeSplit` (`gui_dock_node.h`).
  - `MakeLeaf({ panelIDs... })` makes a tab group of those panels.
  - `MakeSplit(mode, size, first, second)` makes a split of two nodes.
  - `DockSplitMode` says which child keeps `size`: `LeftPinned`, `RightPinned`,
    `TopPinned` or `BottomPinned`.
- Call `EmitFloatingDockWindows()` after the container. It builds the windows of the
  floating panels.
- Closing a panel destroys it.
- The tab group holding the focus shows it: its shown tab is underlined in the accent.
  - The focus counts as held when it's in the group's panel or on one of its tabs.
  - For example, click into a field in the Log panel: Log's tab is underlined, while the
    Scene group's shown tab keeps its plain look.
  - A torn-off window's title-bar tabs do the same.
- The CSS classes:
  - `dock-container`
  - `dock-leaf`
  - `dock-content`
  - `tab` and `title-bar-tab` for the tabs; `tab-panel-focused` and
    `title-bar-tab-panel-focused` for those of the group holding the focus
  - `dock-split-horz` and `dock-split-vert`
  - `dock-sizer-horz` and `dock-sizer-vert` for the handles between the halves of a split
  - `dock-window` for a floating panel's window
  - `panel-drop-visualization` for the highlight where a dragged panel will land

```cpp
// Once:
const ID scene   = docking::CreatePanel(*this, dockingContext, layout.panels, "Scene",   IconID::Invalid, [this] { ScenePanel(); });
const ID details = docking::CreatePanel(*this, dockingContext, layout.panels, "Details", IconID::Invalid, [this] { DetailsPanel(); });
const ID log     = docking::CreatePanel(*this, dockingContext, layout.panels, "Log",     IconID::Invalid, [this] { Text("Nothing logged yet."); });
layout.root = docking::MakeSplit(docking::DockSplitMode::LeftPinned, 220,
    docking::MakeLeaf({ scene }),
    docking::MakeSplit(docking::DockSplitMode::BottomPinned, 150, docking::MakeLeaf({ details }), docking::MakeLeaf({ log })));

// Each frame:
if (BeginWindow(windowID, "Docking", theme.mainWindowStyleRef, LayoutOverride::FixedSize(900, 600).Centered()))
{
    docking::BeginDockingContainer(*this, dockingContext, dockID, &layout, LayoutOverride::Auto());
    docking::EndDockingContainer(*this, dockingContext);
    docking::EmitFloatingDockWindows(*this, dockingContext);
}
EndWindow();
```

`onEnable` and `onDisable` run when a panel becomes visible and when it's hidden. A
hidden panel isn't built, so it can let go of what it made:

```cpp
const ID previewPanel = docking::CreatePanel(*this, dockingContext, layout.panels, "Preview", IconID::Invalid, [this] { PreviewPanel(); }, {},
                                    [this] { LoadPreview(); },      // shown
                                    [this] { UnloadPreview(); });   // hidden
```

Docked panels are cached: their drawn output is kept and reused while nothing in them
changes (see [BeginCached](windows-and-layout.md#begincached--endcached)). A panel's
`cacheSignature` controls this:

- Return a value to also rebuild the panel whenever that value changes. Use it for data
  the cache can't see change.
- Return `std::nullopt` to not cache the panel this frame, for a panel that changes every
  frame.

```cpp
layout.panels[log].cacheSignature = [this] { return std::optional<uint64_t>(logLines.size()); };
```

A panel's `onChanged` runs after a frame in which the user acted in it, once its handlers
have run:

- It counts a press, a release or a drag of the mouse in the panel, the wheel over it, and
  keys or text typed into its focused element.
  - The pointer only passing over it doesn't count.
- Use it when other panels show the same data, such as two Inspectors of one object.
  - They're cached, so they don't see what changed in this one.
  - Rebuild the ones that need it with `InvalidatePanel`.
- Which panels need it is your app's to say: the library doesn't know what a panel shows.

```cpp
layout.panels[inspector].onChanged = [this, inspector] {
    for (const ID other : inspectorPanels)
        if (other != inspector)
            docking::InvalidatePanel(*this, dockingContext, other);   // built again next frame, with the new values
};
```

A tab group's "+" sits right after its last tab when the layout has a `newTabMenu`:

- `newTabMenu(layout, leafNodeID)` builds the menu's items: the panels that can be added.
- An item adds its panel with `AddPanelToLeaf(layout.root.get(), leafNodeID, panelID)`, which
  appends it as a tab and selects it.
- A torn-off window's layout takes its home layout's `newTabMenu`.
- With documents, set `DocumentSet::newTabMenu`: every document's layout gets it.

```cpp
layout.newTabMenu = [this](docking::DockingLayout& in, ID leafNodeID) {
    MenuItem("Log", [this, &in, leafNodeID] {
        const ID log = docking::CreatePanel(*this, dockingContext, in.panels, "Log", IconID::Invalid, [this] { LogPanel(); });
        docking::AddPanelToLeaf(in.root.get(), leafNodeID, log);
    });
};
```

To change the layout from code:

- `FloatPanel(layout, panelID, screenPos)` moves a panel into a window of its own.
- `CloseDockedPanel(layout, leaf, tabIndex)` closes a docked panel.
- `ClosePanel(layout, panelID)` closes a panel wherever it is in the layout.
- `CloseFloatingDockWindow(index)` closes a floating window and its panels.
- `DisableAllPanels(layout)` hides every panel, for example before a theme reload.
- `ReleaseDockingLayout(layout)` closes a whole layout for good: its panels, its torn-off
  windows, and its tree. Call it before you destroy a layout you made, or at exit.

A closed panel gives its ID back when `CreatePanel` made it (the overload without an ID).
One you gave `CreatePanel` stays yours to release.

A panel can be closed from an input handler, such as a button in it. It's out of the
layout at once, but its callbacks, and what they hold, are destroyed when the next frame
starts. Until then, what the frame queued to draw (a viewport's scene, a custom draw) can
still use them.

```cpp
(void)docking::FloatPanel(*this, dockingContext, layout, log, int2{ styleManager.Px(200), styleManager.Px(200) });
```

### Documents

Documents are the files the user edits, such as levels, prefabs or graphs. Each document
has its own `DockingLayout`, with its own panels.

- A document tab bar sits under the title bar, with one tab per open document.
- The active document's panels fill the window below it.
- Only the active document's panels are built and accept drops. The others get
  `onDisable`.

Each tab shows:

- the document's icon
- its name
- its extension, muted ("Forest" + ".level")
- on the active or hovered tab, a close button
- for a `dirty` document, a dot in place of the close button, meaning it has unsaved
  changes

The tab colors come from the document's `kind`:

| Class | Colors |
| --- | --- |
| `document-tab-<kind>` | Tab tint; solid fill when active |
| `document-name-<kind>` | Icon |
| `document-line-<kind>` | Line under the bar (active document's color) |

- The themes define the kinds `level`, `material`, `layout`, `prefab` and `animation`.
- Other kinds fall back to `document-tab`, `document-name` and `document-line`.

What the user can do:

- Drag a tab to reorder.
  - Tabs that don't fit are hidden. The "N open" list names them all.
- Click "+" to call `onNew`.
  - The "+" is hidden if `onNew` is unset.
- Close a document with its close button, "Close Document" in the context menu, or
  Ctrl+W.
  - This calls `onClose` first. The document then closes in the next frame.
  - If `onClose` returns false, the document stays open. Ask about unsaved changes there,
    and call `CloseDocument` yourself.
  - Closing a document destroys its panels and their torn-off windows.
- Drag a tab off the bar.
  - Dropped on another document bar, in any main window, the document moves there, at
    the spot of the placeholder tab shown during the drag.
  - Dropped elsewhere, `onTearOff` gets the document, already removed from its set, and
    the screen position. Use them to open a new main window.
  - Without `onTearOff`, the tab goes back.
- Document tabs drop only on document bars, panel tabs only on panel docks.
  - A document dropped on panels is torn off.
  - A panel dropped on a document bar floats.
  - Drops apply at the start of the next frame.

```cpp
documents.onNew = [this] {
    docking::Document& created = docking::CreateDocument(*this, dockingContext, documents, "Untitled", ".level", "level", levelIcon);
    created.layout.root = docking::MakeLeaf({ docking::CreatePanel(*this, dockingContext, created.layout.panels, "Scene", IconID::Invalid, [this] { ScenePanel(); }) });
    documents.active = int(documents.documents.size()) - 1;
};
documents.onClose = [this](docking::Document& document) {
    if (!document.dirty)
        return true;
    closingDocument = &document;   // member: docking::Document* closingDocument; ask in OnGUI, then CloseDocument
    return false;
};
```

Each main window is built by your app, in this order:

1. the title bar and its menus
2. `Documents`, for the window's `DocumentSet`
3. the status bar
4. `EmitFloatingDockWindows(set)`, which builds the windows of the panels torn off from
   that set. They belong to that main window, and follow a document that moves to
   another one.

The bar can also go in the title bar, with the menus under it, so the menus sit with the
document they act on:

- `DocumentBar(id, set, theme.titleBarDocumentsStyleRef)` draws only the bar: the tabs,
  "+" and "N open".
  - Put it in the title bar, after its other items.
  - The bar's empty space still drags the window.
- `DocumentLine(set)` draws the line in the active document's color. Call it right after
  `EndTitleBar`, so it runs under the whole title bar, not only under the tabs.
  - In its own style, `DocumentBar` draws the line itself, under its tabs.
- `DocumentPanels(set)` draws the active document's panels, after the bar.
- `Documents(id, set)` is the two together, the bar on top.

```cpp
BeginTitleBar(titleBarID);
Text(appIconID, "T", appIconStyle);
docking::DocumentBar(*this, dockingContext, documentsID, documents, docking::GetStyles(*this, dockingContext).titleBarDocumentsStyleRef);
EndTitleBar();
docking::DocumentLine(*this, dockingContext, documents);

BeginMenuBar(menuBarID);
// ... File, Edit, View ...
EndMenuBar();

docking::DocumentPanels(*this, dockingContext, documents);
```

- Close a main window when no documents are left in it.
- A set must stay alive until the end of the frame it was built in.

Saving:

- `PersistDocuments(key, windows)` takes a function that lists the main windows and their
  sets (`DocumentWindowRef`).
- `SaveUIState` then saves:
  - each window's position
  - the order of its documents
  - its active document
  - each document's name, extension, kind and dock tree

Restoring needs your app, since the library can't create your panels:

- After `RestoreUIState`, call `docking::TakeSavedDocuments(dockingContext, key)`.
- For each window:
  - create its documents with their panels
  - lay each one out with `RestoreDocumentLayout`
    - pass it a `makePanel`, as for `ApplyDockLayout`, to make the panels a document was
      saved with that it doesn't have now, such as a second Viewport the user opened
    - each of several panels of one kind gets its own place and its own state back
  - set `active`
- For extra windows, call `RestoreWindowPlace` before declaring them.

```cpp
// Initialize:
docking::PersistDocuments(*this, dockingContext, "documents", [this] { return std::vector<docking::DocumentWindowRef>{ { mainWindowID, &documents } }; });
(void)RestoreUIState(savedText);

// The first frame:
for (const docking::SavedDocumentWindow& window : docking::TakeSavedDocuments(dockingContext, "documents"))
{
    for (const docking::SavedDocument& saved : window.documents)
    {
        docking::Document& document = MakeMyDocument(documents, saved.name, saved.extension, saved.kind);
        (void)docking::RestoreDocumentLayout(*this, dockingContext, document, saved, [this, &document](std::string_view type) -> std::optional<ID> {
            return MakeMyPanel(document.layout, type);   // CreatePanel by type
        });
    }
    documents.active = window.active;
}
```

```cpp
docking::Document& CreateDocument(GUIApplication& app, Context& context, docking::DocumentSet& set, std::string name, std::string extension,
                         std::string kind, IconID icon);
void      CloseDocument(GUIApplication& app, Context& context, docking::DocumentSet& set, int index);
void      CloseAllDocuments(GUIApplication& app, Context& context, docking::DocumentSet& set);   // at exit, say
void      Documents(GUIApplication& app, Context& context, ID id, docking::DocumentSet& set, LayoutOverride&& constraints = {});
void      DocumentBar(GUIApplication& app, Context& context, ID id, docking::DocumentSet& set, StyleRef style, LayoutOverride&& constraints = LayoutOverride::Auto());
void      DocumentLine(GUIApplication& app, Context& context, const docking::DocumentSet& set, LayoutOverride&& constraints = LayoutOverride::Auto());
void      DocumentPanels(GUIApplication& app, Context& context, docking::DocumentSet& set, LayoutOverride&& constraints = LayoutOverride::Auto());
void      EmitFloatingDockWindows(GUIApplication& app, Context& context, const docking::DocumentSet& documents);
```

- `DocumentSet` holds:
  - the documents, in tab order
  - `active`, the index of the shown document
  - `onNew`, `onClose` and `onTearOff`
- `Active()` returns the shown document.
- The other CSS classes:
  - `documents`
  - `document-bar`
  - `document-row`
  - `document-tab-bar`
  - `document-extension`
  - `document-mark`
  - `document-close`
  - `document-dirty`
  - `document-new`
  - `document-list`
  - `title-bar-documents`, for a bar in a title bar

```cpp
// Once:
docking::Document& forest = docking::CreateDocument(*this, dockingContext, documents, "Forest", ".level", "level", levelIcon);
forest.layout.root = docking::MakeLeaf({ docking::CreatePanel(*this, dockingContext, forest.layout.panels, "Scene", IconID::Invalid, [this] { ScenePanel(); }) });
docking::Document& terrain = docking::CreateDocument(*this, dockingContext, documents, "Terrain", ".mat", "material", materialIcon);
terrain.layout.root = docking::MakeLeaf({ docking::CreatePanel(*this, dockingContext, terrain.layout.panels, "Graph", IconID::Invalid, [this] { GraphPanel(); }) });

// Each frame, under the title bar:
docking::Documents(*this, dockingContext, documentsID, documents);
docking::EmitFloatingDockWindows(*this, dockingContext, documents);

// A tab dropped off the bars: a window of its own, built like the first one.
documents.onTearOff = [this](std::unique_ptr<docking::Document> document, int2 at) {
    auto& window = windows.emplace_back(std::make_unique<MyDocumentWindow>());
    window->windowID = idManager.CreateStaticID();
    window->position = at;
    window->documents.onTearOff = documents.onTearOff;
    window->documents.documents.push_back(std::move(document));
};
```

### Layout presets

A layout preset is a named arrangement of a document's panels, such as "Scene" or
"Graph". The user picks one for the document they're in, and the panels move to where the
preset puts them.

- A preset is a dock tree as text.
  - `SaveDockLayout(layout)` writes a layout's tree.
  - Panels are named in it by their `panelType`, or by their title when they have none.
  - Floating panels aren't in it.
- `ApplyDockLayout(layout, tree, makePanel)` lays a layout out as a tree says.
  - A panel the tree names that the layout already has stays, and moves to its new place.
  - A panel the tree names that the layout lacks is made by `makePanel`. It gets the
    panel's type or title, creates the panel in `layout.panels`, and returns its ID.
  - With several panels of one kind in the tree, each is a panel of its own.
    - For example, a tree with two Viewports applied to a layout with one keeps that one
      in the first place and makes a second for the other.
  - A panel the layout has that the tree doesn't name is closed, as closing its tab does.
  - It returns false, and changes nothing, when the tree can't be read or no panel is left.
  - Call it outside the layout's `Docking`, for example at the start of the frame.

```cpp
const std::string tree = docking::SaveDockLayout(document.layout);

// Later, on any document:
(void)docking::ApplyDockLayout(*this, dockingContext, other.layout, tree, [this, &other](std::string_view title) -> std::optional<ID> {
    return MakeMyPanel(other.layout, title);   // CreatePanel by title
});
```

`LayoutPresets` keeps the presets:

- Built-in presets are the app's own.
  - Add them with `AddBuiltIn(name, tree)`.
  - They come first, and can't be replaced or deleted.
- Saved presets are the user's.
  - `Save(name, tree)` adds one, or replaces the saved one of that name.
  - It returns false for an empty name, or the name of a built-in preset.
  - `Remove(name)` deletes one.
- `All()` lists them all, built-in ones first, each in the order added.
- `Find(name)` returns the preset of that name, or null.

```cpp
docking::LayoutPresets presets;
presets.AddBuiltIn("Graph", graphTree);
presets.Save("My layout", docking::SaveDockLayout(document.layout));
for (const docking::LayoutPreset& preset : presets.All())
    MenuItem(preset.name, [this, name = preset.name] { pendingPreset = name; });
```

A file type can open with a preset, so a file the user opens (a `.mat` file
double-clicked in a file view, say) gets its type's layout:

- `SetForFileType(".mat", "Graph")` makes `.mat` documents open with "Graph".
  - The extension's case doesn't matter.
  - An empty name stops it.
  - Deleting a saved preset stops the file types that used it.
- `ForFileType(extension)` returns that type's preset, or null when it has none.

```cpp
// A file opened: a document with its type's layout.
docking::Document& document = docking::CreateDocument(*this, dockingContext, documents, name, ".mat", "material", materialIcon);
if (const docking::LayoutPreset* preset = presets.ForFileType(document.extension))
    (void)docking::ApplyDockLayout(*this, dockingContext, document.layout, preset->tree, makePanel);
```

`docking::PersistLayoutPresets(*this, key, presets)` keeps the saved presets and the file types in the
saved UI state. Add the built-in presets yourself, before or after `RestoreUIState`.

The showcase:

- Has a "Layouts" dropdown in its title bar (`BeginDropdownMenu`, see [Menus](menus.md)).
  - It lists the presets; picking one lays out the active document.
  - "Save layout as..." asks for a name with a `MessageDialog` text field (see
    [Tooltips and dialogs](tooltips-and-dialogs.md)).
  - "Delete layout" deletes a saved preset.
- Opens `.level` files with "Scene" and `.mat` files with "Graph": double-click one in the
  Files panel's `documents` folder (see `GridViewVirtualState::onOpen` in
  [Trees and grids](trees-and-grids.md#virtualgridview)).

```cpp
// docking::LayoutPresets (gui_layout_presets.h)
void                AddBuiltIn(std::string name, std::string tree);
bool                Save(std::string name, std::string tree);
bool                Remove(std::string_view name);
const docking::LayoutPreset* Find(std::string_view name) const;
const std::vector<docking::LayoutPreset>& All() const;
void                SetForFileType(std::string_view extension, std::string name);
const docking::LayoutPreset* ForFileType(std::string_view extension) const;

// docking::
std::string SaveDockLayout(const docking::DockingLayout& layout);
bool        ApplyDockLayout(GUIApplication& app, Context& context, docking::DockingLayout& layout, std::string_view tree,
                            const std::function<std::optional<ID>(std::string_view key)>& makePanel = {});
void        PersistLayoutPresets(GUIApplication& app, std::string key, docking::LayoutPresets& presets);
```


## Toolbars

### BeginToolbar / EndToolbar

A toolbar is a row of small buttons and fields for frequent actions. It wraps onto more
rows when it runs out of room, or it can be a column.

Controls with their default style use their toolbar versions inside it:

- `toolbar-button`
- `toolbar-toggle`
- `toolbar-textbox`
- `toolbar-number-field`
- `toolbar-menu-trigger`

```cpp
bool BeginToolbar(bool horizontal = true);
void EndToolbar();
```

```cpp
BeginToolbar();
Button(saveIcon, [this] { Save(); });
SetTooltip("Save", "Ctrl S");
Toggle(snapToGrid, "Snap");
EndToolbar();
```

A toolbar standing as a column:

```cpp
BeginToolbar(false);
Button(moveIcon, [this] { tool = Tool::Move; });
Button(rotateIcon, [this] { tool = Tool::Rotate; });
EndToolbar();
```

### RenderToolbarDock

A free function, not a member of `GUIApplication` (`controls_toolbar_dock.h`). It places
toolbars on the four sides of some content.

- The user drags toolbars between the sides, or tears them off into floating windows.
- Your app owns the lists of toolbars, and moves them in the callbacks. The dock never
  changes them itself.

```cpp
void InitializeToolbarDockState(ToolbarDockState& state, GUIApplication& app);
void ReleaseToolbarDockState(ToolbarDockState& state, GUIApplication& app);
void RenderToolbarDock(GUIApplication& app, ToolbarDockState& state,
                       const std::vector<ToolbarItem> (&itemsPerSide)[kToolbarSideCount],
                       const ToolbarDockCallbacks& callbacks, std::function<void()> renderContent);
```

```cpp
// Once, after InitializeToolbarDockState(dockState, *this):
sides[int(ToolbarSide::Top)].push_back(ToolbarItem{ .id = idManager.CreateStaticID(), .debugName = "File",
    .renderBody = [this] { Button(saveIcon, [this] { Save(); }); } });

// Each frame (members: std::vector<ToolbarItem> sides[kToolbarSideCount]; ToolbarDockCallbacks callbacks):
RenderToolbarDock(*this, dockState, sides, callbacks, [this] { ViewportPanel(); });
```

- `ToolbarItem` is one toolbar:
  - `id`
  - `debugName`, a stable name. Saved UI state places the toolbars by it.
  - `renderBody`, which emits its controls. It's wrapped in `BeginToolbar` for you.
- `ToolbarDockCallbacks` has three callbacks:
  - `onReorder`: a toolbar moved within its side
  - `onCrossSideDrop`: a toolbar was dropped on another side
  - `onTearOff`: a toolbar was released outside every side
- Show the torn-off toolbars with `EmitFloatingToolbarWindows(floatingItems, &options)`.
- `state.overlay = true` floats the toolbars over the content's edges instead of beside it,
  for a 3D view that should fill the panel.
  - Each side is as big as its toolbars; the rest of the content still takes the mouse.
  - A side takes a drop anywhere along its edge, and runs the whole edge while one of its
    own toolbars is dragged along it.

  ```cpp
  dockState.overlay = true;
  RenderToolbarDock(*this, dockState, sides, callbacks, [this] { app_controls::Viewport(*this, controlsContext, scene); });
  ```
- The CSS classes:
  - `toolbar-side-horz` and `toolbar-side-vert`
  - `toolbar-item-horz` and `toolbar-item-vert`
  - `toolbar-thumb-horz` and `toolbar-thumb-vert` for the handle the user drags
  - `toolbar-floating-window`

```cpp
callbacks.onReorder = [this](ToolbarSide side, int from, int to) {
    std::vector<ToolbarItem>& items = sides[int(side)];
    ToolbarItem moved = std::move(items[size_t(from)]);
    items.erase(items.begin() + from);
    items.insert(items.begin() + to, std::move(moved));
};
callbacks.onCrossSideDrop = [this](ToolbarSide from, int index, ToolbarSide to) {
    sides[int(to)].push_back(std::move(sides[int(from)][size_t(index)]));
    sides[int(from)].erase(sides[int(from)].begin() + index);
};
callbacks.onTearOff = [this](ToolbarSide from, int index, int2 at) {
    // member: std::vector<FloatingToolbarItem> floatingToolbars
    floatingToolbars.push_back(FloatingToolbarItem{ .item = std::move(sides[int(from)][size_t(index)]),
        .windowID = idManager.CreateStaticID(), .spawnPosition = at, .homeSide = from });
    sides[int(from)].erase(sides[int(from)].begin() + index);
};

// Each frame, inside the main window:
EmitFloatingToolbarWindows(floatingToolbars);
```

---

[Previous: Tree and grid views](trees-and-grids.md) | [Controls](../controls.md) | [Next: Node view](node-view.md)
