# Controls

Your application is a subclass of `tachyon::GUIApplication` and builds its whole UI again
each frame, in `OnGUI()`. The examples on these pages are written as if inside that
`OnGUI()`, with `using namespace tachyon;`.

- The basic controls (windows, buttons, fields, menus, tab bars, toolbars and more) are
  member functions of `GUIApplication`, in `gui_controls`.
- The others are in libraries of their own, built on `gui_controls`:
  - each library has a namespace: `views`, `nodes`, `docking`, `color`, `curves`, `dialogs`
  - its controls are free functions that take the app first, then a context your app owns
    (a member of your app class), for example `views::Cell(*this, viewsContext, name)`
  - link its target and include its header: `TachyonUI::gui_views` and
    `<gui_views/gui_views.h>`, say
  - each page says what its controls need: some libraries want a call at the end of
    `OnGUI` or before `Cleanup`

```cpp
class MyApp : public tachyon::GUIApplication
{
public:
    void OnGUI() override
    {
        using namespace tachyon;
        if (BeginWindow(windowID, "Tool"))
            Button("Save", [this] { Save(); });   // a control, called from OnGUI
        EndWindow();
    }

    // ...
};
```

Read [Common conventions](controls/conventions.md) first: it explains the parameters and
results all controls share.

| Page | Library | Covers |
| --- | --- | --- |
| [Common conventions](controls/conventions.md) |  | Parameter order, return values, callbacks, `LayoutOverride`, state scopes |
| [Windows and layout](controls/windows-and-layout.md) | `gui_controls` | Windows, horizontal and vertical groups, areas, scroll bars, caching, label and button groups, `Segmented` |
| [Text and images](controls/text-and-images.md) | `gui_controls` | `Text`, `Label`, `DragLabel`, `SelectableText`, `Image` |
| [Buttons and toggles](controls/buttons-and-toggles.md) | `gui_controls` | `Button`, `CommandButton`, `Toggle`, `Switch`, `Checkbox` |
| [Fields](controls/fields.md) | `gui_controls`; the shadow field `gui_color` | Text, search, numeric, vector and typed fields, edge, corner and shadow fields, dropdowns, lists, dictionaries |
| [Sliders](controls/sliders.md) | `gui_controls` | `SliderField`, `Slider`, `RangeField` |
| [Color and gradient fields](controls/color-and-gradient.md) | `gui_color` | `ColorField`, `GradientField` and their pickers |
| [Curves](controls/curves.md) | `gui_curves` | `CurveField` and its curve editor, `EvaluateCurve` |
| [Plots](controls/plots.md) | `gui_curves` | `Plot`: histograms and other series, with handles (Levels) |
| [Menus](controls/menus.md) | `gui_controls` | Menus, menu items, menu bar, title bar, context menus |
| [Tooltips and message dialogs](controls/tooltips-and-dialogs.md) | `gui_controls`; message dialogs `gui_dialogs` | Tooltips, modal `MessageDialog` |
| [Lists and reorderable groups](controls/lists.md) | `gui_views`; reorderable groups `gui_controls` | List views, drag-to-reorder groups |
| [Tables](controls/tables.md) | `gui_views` | Tables, virtual tables, tree cells |
| [Tree and grid views](controls/trees-and-grids.md) | `gui_views` | `VirtualTreeView`, grid views, virtual grid views |
| [Tabs, docking and toolbars](controls/tabs-docking-toolbars.md) | `gui_controls`; docking `gui_docking` | Tab bars, docking containers, toolbars, toolbar dock |
| [Node view](controls/node-view.md) | `gui_nodes` | `RenderNodeView` node graph editor |
| [Other controls](controls/other-controls.md) | `gui_controls`; progress and toasts `gui_dialogs`, the settings panel `gui_views` | Breadcrumb, status bar, progress bars, spinners and skeletons, task progress and background tasks, command search, settings panel |
| [Custom drawing](controls/custom-drawing.md) | `gui_controls` | Drawing shapes and text inside an element |
| [Default CSS classes](controls/css-classes.md) |  | Each control's class when you pass no style |

Two more controls are example code rather than the library. They're in `examples/app_controls`,
and show how an app writes controls of its own; copy them, or use them as a model:

| Page | Covers |
| --- | --- |
| [Viewport](controls/viewport.md) | `Viewport`: your 3D scene, its camera, and gizmos to move, rotate and scale |
| [Timeline](controls/timeline.md) | `Timeline` playback row, `TimelineEditor` animation editor, `AdvanceTimeline` |

<!--!
\htmlonly <div class="page-tree"> \endhtmlonly
\subpage md_docs_2controls_2conventions
\subpage md_docs_2controls_2windows-and-layout
\subpage md_docs_2controls_2text-and-images
\subpage md_docs_2controls_2buttons-and-toggles
\subpage md_docs_2controls_2fields
\subpage md_docs_2controls_2sliders
\subpage md_docs_2controls_2color-and-gradient
\subpage md_docs_2controls_2curves
\subpage md_docs_2controls_2plots
\subpage md_docs_2controls_2viewport
\subpage md_docs_2controls_2menus
\subpage md_docs_2controls_2tooltips-and-dialogs
\subpage md_docs_2controls_2lists
\subpage md_docs_2controls_2tables
\subpage md_docs_2controls_2trees-and-grids
\subpage md_docs_2controls_2tabs-docking-toolbars
\subpage md_docs_2controls_2node-view
\subpage md_docs_2controls_2timeline
\subpage md_docs_2controls_2other-controls
\subpage md_docs_2controls_2custom-drawing
\subpage md_docs_2controls_2css-classes
\htmlonly </div> \endhtmlonly
-->
