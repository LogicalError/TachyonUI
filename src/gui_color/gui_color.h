#pragma once

// Color: the color field and its picker, the gradient field and its editor, and the shadow
// field. A library of its own on gui_controls, in namespace tachyon::color: each control is a
// free function that takes the application and a color::Context, which the app owns.
//
//     color::Context colorContext;   // a member of the app class
//
//     color::ColorField(*this, colorContext, tint);
//     color::EndGUI(*this, colorContext);   // last in OnGUI
//     color::Cleanup(*this, colorContext);  // before GUIApplication::Cleanup

#include <gui_controls/gui_application.h>
#include <gui_color/gui_color_state.h>

#include <cstdint>
#include <source_location>
#include <span>
#include <vector>

namespace tachyon::color
{
    /// @addtogroup controls
    /// @{

    /// The color controls' styles, looked up in the theme after each load.
    struct Styles
    {
        StyleRef colorSwatchStyleRef {};   ///< ColorField: the swatch
        StyleRef colorFieldStyleRef {};   ///< ColorField: swatch, hex and alpha in a row
        StyleRef colorHexStyleRef {};   ///< ColorField: the hex field
        StyleRef colorAlphaStyleRef {};   ///< ColorField: the alpha box (value and %)
        StyleRef colorAlphaInputStyleRef {};   ///< ColorField: the alpha value in its box
        StyleRef colorAlphaUnitStyleRef {};   ///< ColorField: the % after it
        StyleRef colorAlphaCaptionStyleRef {};   ///< ColorField: the "A" before it
        StyleRef colorPickerStyleRef {};   ///< color picker: the window
        StyleRef colorPickerHdrValueStyleRef {};   ///< color picker: the intensity value
        StyleRef colorPickerBodyStyleRef {};   ///< color picker: planes and controls
        StyleRef colorPickerPlanesStyleRef {};   ///< color picker: square and strips
        StyleRef colorPickerSquareStyleRef {};   ///< color picker: the saturation/value square
        StyleRef colorPickerStripStyleRef {};   ///< color picker: the hue and alpha strips
        StyleRef colorPickerControlsStyleRef {};   ///< color picker: the right column
        StyleRef colorPickerPreviewGroupStyleRef {};   ///< color picker: preview and captions
        StyleRef colorPickerCaptionsStyleRef {};   ///< color picker: New / Original
        StyleRef colorPickerCaptionStyleRef {};   ///< color picker: a small caption
        StyleRef colorPickerModeRowStyleRef {};   ///< color picker: space, Linear, range
        StyleRef colorPickerRangeStyleRef {};   ///< color picker: the 0-255 / 0-1 toggle
        StyleRef colorPickerChannelsStyleRef {};   ///< color picker: the channel rows
        StyleRef colorPickerChannelStyleRef {};   ///< color picker: one channel row
        StyleRef colorPickerChannelLabelStyleRef {};   ///< color picker: R, G, B, A ...
        StyleRef colorPickerTrackStyleRef {};   ///< color picker: a channel's track
        StyleRef colorPickerChannelValueStyleRef {};   ///< color picker: a channel's value
        StyleRef colorPickerFieldRowStyleRef {};   ///< color picker: Hex / HDR rows
        StyleRef colorPickerRowLabelStyleRef {};   ///< color picker: Hex, HDR
        StyleRef colorPickerHdrStyleRef {};   ///< color picker: the intensity box
        StyleRef colorPickerSwatchesStyleRef {};   ///< color picker: swatches and recent
        StyleRef colorPickerSwatchRowStyleRef {};   ///< color picker: one swatch row
        StyleRef colorPickerSectionLabelStyleRef {};   ///< color picker: Swatches, Recent
        StyleRef colorPickerSwatchStyleRef {};   ///< color picker: a swatch
        StyleRef colorPickerRecentStyleRef {};   ///< color picker: a recent color
        StyleRef colorPickerPreviewStyleRef {};   ///< color picker: the color preview
        StyleRef colorPickerNewStyleRef {};   ///< color picker: the add-swatch button
        StyleRef gradientSwatchStyleRef {};   ///< GradientField: the swatch
        StyleRef gradientEditorStyleRef {};   ///< gradient editor: the window
        StyleRef gradientEditorBarStyleRef {};   ///< gradient editor: the gradient bar with its stops
        StyleRef gradientEditorPresetsStyleRef {};   ///< gradient editor: the presets row
        StyleRef gradientEditorSectionLabelStyleRef {};   ///< gradient editor: Presets
        StyleRef gradientEditorPresetStyleRef {};   ///< gradient editor: a preset chip
        StyleRef gradientEditorBadgeStyleRef {};   ///< gradient editor: the selected stop's location
        StyleRef gradientEditorColumnsStyleRef {};   ///< gradient editor: the two columns
        StyleRef gradientEditorColumnStyleRef {};   ///< gradient editor: the left column
        StyleRef gradientEditorRowStyleRef {};   ///< gradient editor: a labeled row
        StyleRef gradientEditorHeadingStyleRef {};   ///< gradient editor: Color stop
        StyleRef gradientEditorCountStyleRef {};   ///< gradient editor: 2 / 3
        StyleRef gradientEditorLabelStyleRef {};   ///< gradient editor: a row's label
        StyleRef gradientEditorLocationStyleRef {};   ///< gradient editor: the location box
        StyleRef gradientEditorLocationInputStyleRef {};   ///< gradient editor: its value
        StyleRef gradientEditorLocationUnitStyleRef {};   ///< gradient editor: its %
        StyleRef gradientEditorDividerStyleRef {};   ///< gradient editor: a divider line
        StyleRef gradientEditorActionsStyleRef {};   ///< gradient editor: Reverse, Distribute
        StyleRef gradientEditorTableStyleRef {};   ///< gradient editor: the stops table
        StyleRef gradientEditorTableHeadStyleRef {};   ///< gradient editor: its header row
        StyleRef gradientEditorTableRowStyleRef {};   ///< gradient editor: a stop's row
        StyleRef gradientEditorTypeCellStyleRef {};   ///< gradient editor: Type
        StyleRef gradientEditorSwatchCellStyleRef {};   ///< gradient editor: the stop's color
        StyleRef gradientEditorHeadCellStyleRef {};   ///< gradient editor: a header caption
        StyleRef gradientEditorHeadLocationStyleRef {};   ///< gradient editor: Location
        StyleRef gradientEditorValueCellStyleRef {};   ///< gradient editor: the stop's hex
        StyleRef gradientEditorLocationCellStyleRef {};   ///< gradient editor: the stop's location

        /// Looks them all up in `app`'s theme, after it loads.
        void Load(GUIApplication& app);
    };

    /// What the color controls keep from frame to frame, the app's to own and pass to each of
    /// them. It holds no pointer to the app.
    struct Context
    {
        Styles   styles;
        uint32_t stylesGeneration = 0;   ///< the app's StylesGeneration the styles were looked up at
        ColorPickerState    picker;          ///< the color picker, while a ColorField has it open
        GradientEditorState gradientEditor;  ///< the gradient editor, while a GradientField has it open
        SwatchStyles<GradientFieldSwatch> gradientSwatches;   ///< each GradientField's swatch
        /// GradientField(Gradient&)'s gradient as given and as edited, kept for their storage.
        GradientF gradientFieldGiven, gradientFieldEdited;
    };

    /// The color controls' styles in `app`'s theme, looked up again after each theme load.
    const Styles& GetStyles(GUIApplication& app, Context& context);

    /// After everything the frame builds: lets the gradient fields' swatches no longer built
    /// go. Call it last in OnGUI, every frame.
    void EndGUI(GUIApplication& app, Context& context);

    /// Gives back what the color controls hold (their popup windows' IDs). Call it before
    /// GUIApplication::Cleanup.
    void Cleanup(GUIApplication& app, Context& context);

    /// A shadow: its color over its offsets (X, Y), blur and spread. A transparent color
    /// is no shadow. True when the value changed.
    ///     BoxShadow shadow{ .y = 4, .blur = 12, .color = { 0, 0, 0, 90 } };
    ///     ShadowField(app, context, app.idManager.AllocateDynamicID("shadow"), shadow);
    bool ShadowField(GUIApplication& app, Context& context, ID id, BoxShadow& value, LayoutOverride&& constraints = {});

    /// @name Color and gradient fields
    ///@{

    // ---- ColorField: swatch + color picker popup ----
    /// A color swatch that opens a color picker; true when the color changed. allowHDR lets
    /// the picker take brightness over 1.
    bool        ColorField(GUIApplication& app, Context& context, ID id, tachyon::color4f& value, bool allowHDR, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, in the theme's color field style.
    inline bool ColorField(GUIApplication& app, Context& context, ID id, tachyon::color4f& value, bool allowHDR = false, LayoutOverride&& constraints = {}) { return ColorField(app, context, id, value, allowHDR, GetStyles(app, context).colorFieldStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline bool ColorField(GUIApplication& app, Context& context,        tachyon::color4f& value, bool allowHDR, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return ColorField(app, context, app.idManager.AllocateDynamicID(site), value, allowHDR, style, std::move(constraints)); }
    /// As above, with the call site as the ID, in the theme's color field style.
    inline bool ColorField(GUIApplication& app, Context& context,        tachyon::color4f& value, bool allowHDR = false, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return ColorField(app, context, app.idManager.AllocateDynamicID(site), value, allowHDR, GetStyles(app, context).colorFieldStyleRef, std::move(constraints)); }
    /// As above, for an 8-bit color.
    bool        ColorField(GUIApplication& app, Context& context, ID id, tachyon::color4b& value, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, in the theme's color field style.
    inline bool ColorField(GUIApplication& app, Context& context, ID id, tachyon::color4b& value, LayoutOverride&& constraints = {}) { return ColorField(app, context, id, value, GetStyles(app, context).colorFieldStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline bool ColorField(GUIApplication& app, Context& context,        tachyon::color4b& value, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return ColorField(app, context, app.idManager.AllocateDynamicID(site), value, style, std::move(constraints)); }
    /// As above, with the call site as the ID, in the theme's color field style.
    inline bool ColorField(GUIApplication& app, Context& context,        tachyon::color4b& value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current())                        { return ColorField(app, context, app.idManager.AllocateDynamicID(site), value, GetStyles(app, context).colorFieldStyleRef, std::move(constraints)); }
    /// The color picker's swatches, which the user adds to and removes from; set them to
    /// start from the app's palette, read them to keep it. A palette of twelve to begin with.
    void        SetColorSwatches(GUIApplication& app, Context& context, std::span<const tachyon::color4f> colors);
    std::vector<tachyon::color4f> ColorSwatches(GUIApplication& app, Context& context);
    /// Adds a color to the picker's recent ones, as OK does: newest first, each once, at
    /// most 8. For colors the app restores from a previous run.
    void        AddRecentColor(GUIApplication& app, Context& context, tachyon::color4f color);

    // ---- GradientField: gradient swatch + editor popup ----
    /// A gradient swatch that opens a gradient editor; true when the gradient changed.
    bool        GradientField(GUIApplication& app, Context& context, ID id, tachyon::Gradient& value, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, in the theme's gradient swatch style.
    inline bool GradientField(GUIApplication& app, Context& context, ID id, tachyon::Gradient& value, LayoutOverride&& constraints = {}) { return GradientField(app, context, id, value, GetStyles(app, context).gradientSwatchStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline bool GradientField(GUIApplication& app, Context& context,        tachyon::Gradient& value, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return GradientField(app, context, app.idManager.AllocateDynamicID(site), value, style, std::move(constraints)); }
    /// As above, with the call site as the ID, in the theme's gradient swatch style.
    inline bool GradientField(GUIApplication& app, Context& context,        tachyon::Gradient& value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return GradientField(app, context, app.idManager.AllocateDynamicID(site), value, GetStyles(app, context).gradientSwatchStyleRef, std::move(constraints)); }
    /// As above, for a GradientF: up to GradientF::kMaxStops stops, colors over 1 (HDR),
    /// and each stop's interpolation to the next. The swatch shows it clamped to 0..1.
    bool        GradientField(GUIApplication& app, Context& context, ID id, tachyon::GradientF& value, StyleRef style, LayoutOverride&& constraints = {});
    /// As above, in the theme's gradient swatch style.
    inline bool GradientField(GUIApplication& app, Context& context, ID id, tachyon::GradientF& value, LayoutOverride&& constraints = {}) { return GradientField(app, context, id, value, GetStyles(app, context).gradientSwatchStyleRef, std::move(constraints)); }
    /// As above, with the call site as the ID.
    inline bool GradientField(GUIApplication& app, Context& context,        tachyon::GradientF& value, StyleRef style, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return GradientField(app, context, app.idManager.AllocateDynamicID(site), value, style, std::move(constraints)); }
    /// As above, with the call site as the ID, in the theme's gradient swatch style.
    inline bool GradientField(GUIApplication& app, Context& context,        tachyon::GradientF& value, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return GradientField(app, context, app.idManager.AllocateDynamicID(site), value, GetStyles(app, context).gradientSwatchStyleRef, std::move(constraints)); }

    ///@}

    /// @}
}
