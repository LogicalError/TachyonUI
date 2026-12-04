#include "application.h"
#include <gui_dialogs/gui_dialogs.h>

#include <gui_core/diagnostics/gui_logging.h>
#include <gui_curves/gui_curves.h>
#include <gui_color/gui_color.h>
#include <gui_docking/gui_docking.h>

#include <algorithm>
#include <memory>

static constexpr tachyon::Diagnostics::LogCategory kLogShowcase = tachyon::Diagnostics::MakeLogCategory("showcase");

//
// This file is for testing and prototyping various GUI features related to inspector-like panels, such as field layouts, context menus, etc.
//
// Rows live in a label-keyed table so the search box can filter them by label;
// the visible list is rebuilt only when the query changes. Rows are grouped in
// collapsible sections under the inspected object's header.
//

namespace tachyon
{
    // An Inspector panel's data: built by EnableInspectorPanel, torn down by DisableInspectorPanel.
    struct InspectorPanel
    {
        enum Section { Controls, Numbers, ColorAndVectors, Lists, Menus, SectionCount };
        static constexpr const char* kSectionTitles[SectionCount] = { "Controls", "Numbers", "Color & vectors", "Lists", "Menus" };

        struct InspectorRow
        {
            const char*           label;   // search key, shown by the row itself
            Section               section;
            std::function<void()> emit;    // emits the whole row (label + field + extras)
        };
        std::vector<InspectorRow> inspectorRows;
        std::vector<int>          inspectorVisible;
        std::string               inspectorSearch;
        bool                      inspectorFilterDirty = true;
        bool                      inspectorSectionOpen[SectionCount] = { true, true, true, true, true };

        // Its views of the demo curves and levels: its own zoom, selection and editor windows.
        curves::CurveViewState curve, colorCurves;
        curves::PlotViewState  levels;

        // Its lists' and menus' static IDs, its own so another Inspector's don't share them.
        IDManager* ids = nullptr;
        ID stringListID, floatListID, smallMenuID, bigMenuID;

        explicit InspectorPanel(IDManager& manager)
            : ids(&manager), stringListID(manager.CreateStaticID()), floatListID(manager.CreateStaticID()),
              smallMenuID(manager.CreateStaticID()), bigMenuID(manager.CreateStaticID()) {}
        ~InspectorPanel()
        {
            for (const ID id : { stringListID, floatListID, smallMenuID, bigMenuID })
                ids->ReleaseStaticID(id);
            // The curve fields' editor windows, once opened.
            for (const ID id : { curve.popupID, colorCurves.popupID })
                if (id != ID::Invalid())
                    ids->ReleaseStaticID(id);
        }
    };

    ID Application::CreateInspectorPanel(std::unordered_map<ID, docking::Panel>& panels, std::string title)
    {
        auto panel = std::make_shared<InspectorPanel>(idManager);
        return docking::CreatePanel(*this, dockingContext, panels, std::move(title), showcase.panelInspectorIcon, [this, panel] { RenderInspectorPanel(*panel); }, {},
                           [this, panel] { EnableInspectorPanel(*panel); }, [this, panel] { DisableInspectorPanel(*panel); });
    }

    void Application::SeedCurves()
    {
        if (showcase.curvesSeeded)
            return;
        showcase.curvesSeeded = true;
        auto withIDs = [this](curves::Curve curve) {
            for (curves::CurveKey& k : curve.keys)
                k.stableID = idManager.CreateStaticID();
            return curve;
        };
        auto onEdit = [this](curves::CurveData* view, const char* what) {
            return [this, view, what](const curves::CurveEdit& edit) {
                const auto shared = std::make_shared<const curves::CurveEdit>(edit);
                commandManager.History().Push({ .description = what,
                    .undo = [view, shared] { curves::ApplyCurveEdit(*view, *shared, /*undo*/ true); },
                    .redo = [view, shared] { curves::ApplyCurveEdit(*view, *shared, /*undo*/ false); },
                    .drop = [this, shared](bool undone) { curves::ReleaseCurveEditIDs(idManager, *shared, undone); } });
                commandManager.History().EndMerge();
            };
        };

        // A falloff: full at the center, easing out to nothing at the edge.
        static constexpr float2 kFalloff[] = { { 0.0f, 1.0f }, { 0.35f, 0.85f }, { 1.0f, 0.0f } };
        curves::CurveData& falloff = showcase.demoCurve;
        falloff.channels = { curves::CurveChannel{ .name = "Falloff", .curve = withIDs(curves::MakeCurve(kFalloff)) } };
        falloff.channels[0].curve.keys.back().tangents = curves::CurveTangentMode::Flat;
        curves::UpdateCurveTangents(falloff.channels[0].curve);
        falloff.clampValues = true;
        falloff.onEdit = onEdit(&falloff, "Edit curve");

        // A grade's red, green and blue: the red lifted, the green with more contrast, the blue
        // lifted in the shadows.
        curves::CurveData& color = showcase.demoColorCurves;
        static constexpr float2 kRed[]   = { { 0.0f, 0.0f }, { 0.5f, 0.62f }, { 1.0f, 1.0f } };
        static constexpr float2 kGreen[] = { { 0.0f, 0.0f }, { 0.3f, 0.16f }, { 0.7f, 0.86f }, { 1.0f, 1.0f } };
        static constexpr float2 kBlue[]  = { { 0.0f, 0.0f }, { 0.25f, 0.36f }, { 1.0f, 1.0f } };
        color.channels = { curves::CurveChannel{ .name = "R", .color = curves::CurveChannelColor::Red,   .curve = withIDs(curves::MakeCurve(kRed)) },
                           curves::CurveChannel{ .name = "G", .color = curves::CurveChannelColor::Green, .curve = withIDs(curves::MakeCurve(kGreen)) },
                           curves::CurveChannel{ .name = "B", .color = curves::CurveChannelColor::Blue,  .curve = withIDs(curves::MakeCurve(kBlue)) } };
        color.clampValues = true;
        color.onEdit = onEdit(&color, "Edit color curves");
    }

    void Application::SeedLevels()
    {
        curves::PlotData& levels = showcase.demoLevels;
        if (!levels.series.empty() || demoImagePixels.empty())
            return;
        // The demo image's channels, each counted into 64 bins over 0 to 255.
        const std::pair<const char*, curves::CurveChannelColor> channels[] = {
            { "R", curves::CurveChannelColor::Red }, { "G", curves::CurveChannelColor::Green }, { "B", curves::CurveChannelColor::Blue } };
        for (int c = 0; c < 3; ++c)
        {
            std::vector<float> samples;
            for (size_t i = size_t(c); i < demoImagePixels.size(); i += 4)
                samples.push_back(float(demoImagePixels[i]));
            levels.series.push_back(curves::PlotSeries{ .name = channels[c].first, .kind = curves::PlotSeriesKind::Area,
                                                .color = channels[c].second, .values = curves::HistogramBins(samples, 64, 0.0f, 255.0f) });
        }
        levels.xMax = 255.0f;
        levels.handles = { { "Black", 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } }, { "Gray", 128.0f, { 0.5f, 0.5f, 0.5f, 1.0f } },
                           { "White", 255.0f, { 1.0f, 1.0f, 1.0f, 1.0f } } };
        levels.onEdit = [this](const curves::PlotEdit& edit) {
            commandManager.History().Push({ .description = "Move a level",
                .undo = [this, edit] { curves::ApplyPlotEdit(showcase.demoLevels, edit, /*undo*/ true); },
                .redo = [this, edit] { curves::ApplyPlotEdit(showcase.demoLevels, edit, /*undo*/ false); } });
            commandManager.History().EndMerge();
        };
    }

    void Application::EnableInspectorPanel(InspectorPanel& p)
    {
        p.inspectorRows.clear();
        InspectorPanel::Section section = InspectorPanel::Controls;
        auto add = [&p, &section](const char* label, std::function<void()> emit) {
            p.inspectorRows.push_back({ label, section, std::move(emit) });
        };

        // ---- Controls -------------------------------------------------------
        section = InspectorPanel::Controls;
        add("Button", [this]() {
            Label("Button");
            BeginHorizontal(idManager.AllocateDynamicID("buttonRow"), inspectorPairHalfStyleRef, LayoutOverride{}.FlexGrow(1));
            Button("Click me", [this]() { showcase.buttonClickCount++; }, LayoutOverride{}.NoGrow().NoShrink());
            SetTooltip("Click to increment the counter");
            if (BeginContextMenu())
            {
                MenuItem("Reset counter", [this]() { showcase.buttonClickCount = 0; });
            }
            EndContextMenu();
            Text(idManager.AllocateDynamicID("buttonClicks"), "Clicks: " + std::to_string(showcase.buttonClickCount),
                 inspectorCaptionStyleRef);
            EndHorizontal();
        });

        add("Toggle", [this]() {
            Label("Toggle");
            if (Switch(showcase.toggleValue, showcase.toggleValue ? "On" : "Off"))
            {
                TACHYON_LOG_INFO(kLogShowcase, "toggle");
            }
            SetTooltip("Switch on or off");
        });

        // The kinds of tooltip: a property's help on its label, why a control is disabled,
        // why a value isn't accepted.
        add("Cast shadows", [this]() {
            Label("Cast shadows");
            SetTooltip(PropertyHelp{ "Cast shadows",
                                     "Whether this mesh casts shadows from directional, spot and point lights.",
                                     "MeshRenderer.castShadows \xC2\xB7 bool" });
            Checkbox(showcase.castShadows, showcase.castShadows ? "On" : "Off");
        });
        add("Disabled", [this]() {
            Label("Disabled");
            BeginDisabled();
            Button("Publish", [] {}, LayoutOverride{}.NoGrow().NoShrink());
            SetDisabledTooltip("Publish to asset store", "Sign in to enable publishing");
            EndDisabled();
        });
        add("Opacity", [this]() {
            DragLabel("Opacity");
            const bool outOfRange = showcase.opacity < 0.0f || showcase.opacity > 1.0f;
            if (outOfRange) BeginInvalid();
            Field(showcase.opacity);
            if (outOfRange) SetErrorTooltip("Value must be between 0 and 1");
            if (outOfRange) EndInvalid();
        });

        // Segmented alignment picker: the current choice is selected.
        add("Alignment", [this]() {
            Label("Alignment");
            static constexpr std::string_view kAlignments[] = { "Left", "Center", "Right" };
            Segmented(showcase.alignment, kAlignments);
        });

        // Independent style flags: each toggles on its own.
        add("Style", [this]() {
            Label("Style");
            BeginToggleGroup(LayoutOverride{}.NoGrow());
            {
                Toggle(showcase.bold,      "B");
                Toggle(showcase.italic,    "I");
                Toggle(showcase.underline, "U");
            }
            EndToggleGroup();
        });

        add("Text box", [this]() {
            Label("Text box");
            Field(showcase.textBox1, TextEditBehavior::None);
            SetTooltip("Single-line text field");
            if (BeginContextMenu())
            {
                MenuItem("Cut",        "Ctrl X", []() { TACHYON_LOG_INFO(kLogShowcase, "Cut"); });
                MenuItem("Copy",       "Ctrl C", []() { TACHYON_LOG_INFO(kLogShowcase, "Copy"); });
                MenuItem("Paste",      "Ctrl V", []() { TACHYON_LOG_INFO(kLogShowcase, "Paste"); });
                MenuItem("Select All", "Ctrl A", []() { TACHYON_LOG_INFO(kLogShowcase, "Select All"); });
            }
            EndContextMenu();
        });

        add("Text box 2", [this]() {
            Label("Text box 2");
            Field(showcase.textBox2, TextEditBehavior::ContinuousUpdate | TextEditBehavior::Multiline);
        });

        add("Autocomplete", [this]() {
            Label("Autocomplete");
            static constexpr std::string_view kFruits[] = {
                "Apple", "Apricot", "Banana", "Blackberry", "Blueberry", "Cherry", "Grape",
                "Kiwi", "Lemon", "Lime", "Mango", "Orange", "Peach", "Pear", "Pineapple", "Plum" };
            AutocompleteField(showcase.fruit, kFruits);
            SetTooltip("Type to see matching fruit; Up / Down and Enter pick one");
        });

        add("Indeterminate", [this]() {
            BeginIndeterminate();
            DragLabel("Indeterminate");
            Field(showcase.floatValue);
            EndIndeterminate();
        });

        // ---- Numbers --------------------------------------------------------
        section = InspectorPanel::Numbers;
        // One per row: drag the label to scrub the value, or type into the field.
        add("Float",  [this]() { DragLabel("Float"); TypedField(showcase.floatValue); });
        add("Double", [this]() { DragLabel("Double"); TypedField(showcase.doubleValue); });
        add("Int64",  [this]() { DragLabel("Int64"); TypedField(showcase.int64Value); });
        add("Int32",  [this]() { DragLabel("Int32"); TypedField(showcase.int32Value); });
        add("Int16",  [this]() { DragLabel("Int16"); TypedField(showcase.int16Value); });
        add("Int8",   [this]() { DragLabel("Int8"); TypedField(showcase.int8Value); });
        add("UInt64", [this]() { DragLabel("UInt64"); TypedField(showcase.uint64Value); });
        add("UInt32", [this]() { DragLabel("UInt32"); TypedField(showcase.uint32Value); });
        add("UInt16", [this]() { DragLabel("UInt16"); TypedField(showcase.uint16Value); });
        add("UInt8",  [this]() { DragLabel("UInt8"); TypedField(showcase.uint8Value); });

        add("Float [0.25, 1]", [this]() {
            DragLabel("Float [0.25, 1]");
            RangeField(showcase.clampedFloat, 0.25f, 1.0f);
        });
        add("UInt8 [50, 100]", [this]() {
            DragLabel("UInt8 [50, 100]");
            RangeField(showcase.clampedUInt8, 50, 100);
        });

        add("Volume", [this]() {
            DragLabel("Volume");
            SliderField(showcase.sliderFieldValue, 0.0f, 100.0f, "Volume");
        });

        // NaN and the infinities, side by side.
        add("Special NaN Inf", [this]() {
            Label("Special");
            BeginHorizontal(idManager.AllocateDynamicID("specialRow"), inspectorPairHalfStyleRef, LayoutOverride{}.FlexGrow(1));
            Field(showcase.nanFloat,    LayoutOverride{}.FlexGrow(1));
            Field(showcase.posInfFloat, LayoutOverride{}.FlexGrow(1));
            Field(showcase.negInfFloat, LayoutOverride{}.FlexGrow(1));
            EndHorizontal();
        });

        // ---- Color & vectors ------------------------------------------------
        section = InspectorPanel::ColorAndVectors;
        // Named as a material's are: the picker and the editor name what they edit after their title.
        add("Tint",     [this]() { DragLabel("Tint");     color::ColorField(*this, colorContext, showcase.demoColor);       });
        add("Sky ramp", [this]() { DragLabel("Sky ramp"); color::GradientField(*this, colorContext, showcase.demoGradient); });
        add("HDR gradient", [this]() { DragLabel("HDR gradient"); color::GradientField(*this, colorContext, showcase.demoGradientF); });
        SeedCurves();
        add("Curve", [this, &p]() { DragLabel("Curve"); curves::CurveField(*this, curvesContext, { showcase.demoCurve, p.curve }); });
        add("Color curves", [this, &p]() { DragLabel("Color curves"); curves::CurveField(*this, curvesContext, { showcase.demoColorCurves, p.colorCurves }); });
        add("Levels", [this, &p]() {
            SeedLevels();   // once the demo image is made
            Label("Levels", "of the image");
            BeginVertical(idManager.AllocateDynamicID("levelsColumn"), theme.emptyVertStyleRef, LayoutOverride{}.FlexGrow(1));
            curves::Plot(*this, curvesContext, { showcase.demoLevels, p.levels }, LayoutOverride{}.Height(190));
            BeginHorizontal(idManager.AllocateDynamicID("levelsOptions"), inspectorPairHalfStyleRef, LayoutOverride{}.FlexGrow(1));
            // The image whose colors the plot counts.
            Image(demoImageIndex, LayoutOverride::FixedSize(32, 32));
            static constexpr std::string_view kKinds[] = { "Bars", "Area", "Line" };
            if (Dropdown(showcase.demoLevelsKind, kKinds))
                for (curves::PlotSeries& series : showcase.demoLevels.series)
                    series.kind = curves::PlotSeriesKind(showcase.demoLevelsKind);
            if (Checkbox(showcase.demoLevelsLog, "Log scale"))
                showcase.demoLevels.yScale = showcase.demoLevelsLog ? curves::PlotScale::Log : curves::PlotScale::Linear;
            EndHorizontal();
            EndVertical();
        });
        add("Int2", [this]() { DragLabel("Int2"); Field(showcase.int2Value); });
        add("Int3", [this]() { DragLabel("Int3"); Field(showcase.int3Value); });
        add("Int4", [this]() { DragLabel("Int4"); Field(showcase.int4Value); });

        // ---- Lists ----------------------------------------------------------
        section = InspectorPanel::Lists;
        add("String list", [this, &p]() {
            Label("String list", std::to_string(showcase.stringList.size()) + " items");
            Field(p.stringListID, showcase.stringList, tachyon::LayoutOverride{}.FlexGrow(1));
        });
        add("Float list", [this, &p]() {
            Label("Float list", std::to_string(showcase.floatList.size()) + " items");
            Field(p.floatListID, showcase.floatList, tachyon::LayoutOverride{}.FlexGrow(1));
        });
        add("Dictionary", [this]() {
            Label("Dictionary", std::to_string(showcase.dictionary.size()) + " entries");
            Field(showcase.dictionary, tachyon::LayoutOverride{}.FlexGrow(1));
        });

        // ---- Menus ----------------------------------------------------------
        // The triggers size to their text, no grow or shrink.
        section = InspectorPanel::Menus;
        add("Small menu", [this, &p]() {
            Label("Small menu");
            if (BeginMenu(p.smallMenuID, "Open",
                          tachyon::LayoutOverride{}.NoGrow().NoShrink()))
            {
                ID item1ID = idManager.AllocateDynamicID();
                ID item2ID = idManager.AllocateDynamicID();
                ID more1ID = idManager.AllocateDynamicID();
                ID more2ID = idManager.AllocateDynamicID();

                ID subItem1ID = idManager.AllocateDynamicID();
                ID subItem2ID = idManager.AllocateDynamicID();
                ID subItem3ID = idManager.AllocateDynamicID();
                ID subItem4ID = idManager.AllocateDynamicID();

                MenuItem(item1ID, "Item 1", []() { TACHYON_LOG_INFO(kLogShowcase, "Item 1 selected"); });
                MenuItem(item2ID, "Item 2", []() { TACHYON_LOG_INFO(kLogShowcase, "Item 2 selected"); });
                if (BeginMenu(more1ID, "More 1..."))
                {
                    MenuItem(subItem1ID, "Sub 1", []() { TACHYON_LOG_INFO(kLogShowcase, "Sub 1"); });
                    MenuItem(subItem2ID, "Sub 2", []() { TACHYON_LOG_INFO(kLogShowcase, "Sub 2"); });
                }
                EndMenu();
                if (BeginMenu(more2ID, "More 2..."))
                {
                    MenuItem(subItem3ID, "Sub 3", []() { TACHYON_LOG_INFO(kLogShowcase, "Sub 3"); });
                    MenuItem(subItem4ID, "Sub 4", []() { TACHYON_LOG_INFO(kLogShowcase, "Sub 4"); });
                }
                EndMenu();
            }
            EndMenu();
        });

        // Scroll test: menu with 100 items
        add("Big menu", [this, &p]() {
            Label("Big menu");
            if (BeginMenu(p.bigMenuID, "Open",
                          tachyon::LayoutOverride{}.NoGrow().NoShrink()))
            {
                for (int i = 0; i < 100; i++)
                {
                    char label[32];
                    snprintf(label, sizeof(label), "Item %d", i + 1);
                    int idx = i;
                    MenuItem(label, [idx]() { TACHYON_LOG_INFO(kLogShowcase, "Selected item {}", idx + 1); });
                }
            }
            EndMenu();
        });

        add("Dropdown", [this]() {
            Label("Dropdown");
            if (Dropdown(showcase.quality, { "Low", "Medium", "High", "Ultra" }))
                TACHYON_LOG_INFO(kLogShowcase, "Quality {}", showcase.quality);
        });

        // A long list: it scrolls, and opens on the current option.
        add("Long dropdown", [this]() {
            Label("Long dropdown");
            static const std::vector<std::string> names = [] {
                std::vector<std::string> list;
                for (int i = 1; i <= 40; ++i)
                    list.push_back("Font " + std::to_string(i));
                return list;
            }();
            static const std::vector<std::string_view> options(names.begin(), names.end());
            Dropdown(showcase.fontIndex, options);
        });

        p.inspectorFilterDirty = true;
    }

    void Application::DisableInspectorPanel(InspectorPanel& p)
    {
        p.inspectorRows.clear();
        p.inspectorVisible.clear();
    }

    void Application::RenderInspectorPanel(InspectorPanel& p)
    {
        // ---- Banners: what the user should know about the object -------------
        if (showcase.inspectorUnsaved)
        {
            const dialogs::BannerAction actions[] = {
                { "Discard", [this] { showcase.inspectorUnsaved = false; } },
                { "Save",    [this] { showcase.inspectorUnsaved = false; }, dialogs::BannerActionKind::Primary },
            };
            dialogs::Banner(*this, dialogContext, idManager.AllocateDynamicID("inspectorUnsaved"), dialogs::Severity::Warning, "Scene has unsaved changes", actions,
                   tachyon::LayoutOverride::Auto().NoShrink());
        }
        if (showcase.inspectorReadOnly)
        {
            const dialogs::BannerAction actions[] = {
                { "Make editable", [this] { showcase.inspectorReadOnly = false; }, dialogs::BannerActionKind::Link },
            };
            dialogs::Banner(*this, dialogContext, idManager.AllocateDynamicID("inspectorReadOnly"), dialogs::Severity::Info,
                   { showcase.visibilityLockIcon, "Read-only \u2014 this asset comes from a package" }, actions,
                   tachyon::LayoutOverride::Auto().NoShrink());
        }

        // ---- The inspected object: icon, name and where it is ----------------
        BeginHorizontal(idManager.AllocateDynamicID("inspectorHeader"), inspectorHeaderStyleRef,
                        tachyon::LayoutOverride::Auto().NoShrink());
        {
            tachyon::Element icon{};
            icon.id       = idManager.AllocateDynamicID("inspectorObjectIcon");
            icon.iconID   = showcase.boxIcon;
            icon.flags    = tachyon::ElementFlags::NoInput;
            icon.state    = guiStateManager.GetCurrentState(icon.id);
            icon.styleRef = inspectorObjectIconStyleRef;
            RegisterElement(std::move(icon), LayoutOverride{});

            BeginVertical(idManager.AllocateDynamicID("inspectorObjectNames"), inspectorObjectNamesStyleRef,
                          LayoutOverride{}.FlexGrow(1));
            Text(idManager.AllocateDynamicID("inspectorObjectName"), "Sphere", inspectorObjectTitleStyleRef);
            Text(idManager.AllocateDynamicID("inspectorObjectPath"), "Mesh · Scene / Meshes / Meshes", inspectorObjectPathStyleRef);
            EndVertical();

            Button(idManager.AllocateDynamicID("inspectorObjectMore"), { showcase.moreIcon, {}, "Object options" }, []() {}, iconToggleStyleRef);
        }
        EndHorizontal();

        // Search box: filters the rows by label.
        BeginHorizontal(idManager.AllocateDynamicID("inspectorSearchRow"),
                        inspectorSearchRowStyleRef, tachyon::LayoutOverride::Auto().NoShrink());
        if (SearchField(p.inspectorSearch, showcase.findIcon, TextEditBehavior::ContinuousUpdate,
                        tachyon::LayoutOverride{}.FlexGrow(1)))
            p.inspectorFilterDirty = true;
        EndHorizontal();

        // Refilter on demand: match row labels only when the query changed.
        if (p.inspectorFilterDirty)
        {
            const std::string q = SearchToLower(p.inspectorSearch);
            p.inspectorVisible.clear();
            for (int i = 0; i < int(p.inspectorRows.size()); ++i)
                if (SearchMatches(p.inspectorRows[i].label, q))
                    p.inspectorVisible.push_back(i);
            p.inspectorFilterDirty = false;
        }

        // ---- Sections: a header that folds it, then its rows ------------------
        bool firstSection = true;
        const ID labelGroupID = idManager.AllocateDynamicID("inspectorLabelGroup");   // one for all the sections
        for (int s = 0; s < InspectorPanel::SectionCount; ++s)
        {
            const auto rowInSection = [&p, s](int i) { return p.inspectorRows[size_t(i)].section == s; };
            if (std::none_of(p.inspectorVisible.begin(), p.inspectorVisible.end(), rowInSection))
                continue;

            const bool open = p.inspectorSectionOpen[s];
            Button(idManager.AllocateDynamicID("inspectorSection"),
                   { open ? showcase.chevronDownIcon : showcase.chevronRightIcon, InspectorPanel::kSectionTitles[s] },
                   [&p, s]() { p.inspectorSectionOpen[s] = !p.inspectorSectionOpen[s]; },
                   firstSection ? inspectorSectionFirstStyleRef : inspectorSectionStyleRef,
                   LayoutOverride{}.NoGrow().NoShrink());
            firstSection = false;
            if (!open)
                continue;

            BeginVertical(idManager.AllocateDynamicID("inspectorSectionBody"), inspectorSectionBodyStyleRef,
                          LayoutOverride::Auto().NoShrink());
            BeginLabelGroup(labelGroupID, /*defaultWidth=*/116, /*minWidth=*/40, /*maxWidth=*/300);
            for (int i : p.inspectorVisible)
                if (rowInSection(i))
                    p.inspectorRows[size_t(i)].emit();
            EndLabelGroup();
            EndVertical();
        }
    }

}
