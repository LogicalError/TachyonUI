#include <gui_color/gui_color.h>
#include <gui_color/controls_color_internal.h>

#include <string>

namespace tachyon::color
{
    void Styles::Load(GUIApplication& app)
    {
        GUITheme& theme = app.theme;
        colorSwatchStyleRef = theme.GetStyle("color-swatch");
        colorFieldStyleRef = theme.GetStyle("color-field");
        colorHexStyleRef = theme.GetStyle("color-hex");
        colorAlphaStyleRef = theme.GetStyle("color-alpha");
        colorAlphaInputStyleRef = theme.GetStyle("color-alpha-input");
        colorAlphaUnitStyleRef = theme.GetStyle("color-alpha-unit");
        colorAlphaCaptionStyleRef = theme.GetStyle("color-alpha-caption");
        colorPickerStyleRef = theme.GetStyle("color-picker");
        colorPickerHdrValueStyleRef = theme.GetStyle("color-picker-hdr-value");
        colorPickerBodyStyleRef = theme.GetStyle("color-picker-body");
        colorPickerPlanesStyleRef = theme.GetStyle("color-picker-planes");
        colorPickerSquareStyleRef = theme.GetStyle("color-picker-square");
        colorPickerStripStyleRef = theme.GetStyle("color-picker-strip");
        colorPickerControlsStyleRef = theme.GetStyle("color-picker-controls");
        colorPickerPreviewGroupStyleRef = theme.GetStyle("color-picker-preview-group");
        colorPickerCaptionsStyleRef = theme.GetStyle("color-picker-captions");
        colorPickerCaptionStyleRef = theme.GetStyle("color-picker-caption");
        colorPickerModeRowStyleRef = theme.GetStyle("color-picker-mode-row");
        colorPickerRangeStyleRef = theme.GetStyle("color-picker-range");
        colorPickerChannelsStyleRef = theme.GetStyle("color-picker-channels");
        colorPickerChannelStyleRef = theme.GetStyle("color-picker-channel");
        colorPickerChannelLabelStyleRef = theme.GetStyle("color-picker-channel-label");
        colorPickerTrackStyleRef = theme.GetStyle("color-picker-track");
        colorPickerChannelValueStyleRef = theme.GetStyle("color-picker-channel-value");
        colorPickerFieldRowStyleRef = theme.GetStyle("color-picker-field-row");
        colorPickerRowLabelStyleRef = theme.GetStyle("color-picker-row-label");
        colorPickerHdrStyleRef = theme.GetStyle("color-picker-hdr");
        colorPickerSwatchesStyleRef = theme.GetStyle("color-picker-swatches");
        colorPickerSwatchRowStyleRef = theme.GetStyle("color-picker-swatch-row");
        colorPickerSectionLabelStyleRef = theme.GetStyle("color-picker-section-label");
        colorPickerSwatchStyleRef = theme.GetStyle("color-picker-swatch");
        colorPickerRecentStyleRef = theme.GetStyle("color-picker-recent");
        colorPickerPreviewStyleRef = theme.GetStyle("color-picker-preview");
        colorPickerNewStyleRef = theme.GetStyle("color-picker-new");
        gradientSwatchStyleRef = theme.GetStyle("gradient-swatch");
        gradientEditorStyleRef = theme.GetStyle("gradient-editor");
        gradientEditorBarStyleRef = theme.GetStyle("gradient-editor-bar");
        gradientEditorPresetsStyleRef = theme.GetStyle("gradient-editor-presets");
        gradientEditorSectionLabelStyleRef = theme.GetStyle("gradient-editor-section-label");
        gradientEditorPresetStyleRef = theme.GetStyle("gradient-editor-preset");
        gradientEditorBadgeStyleRef = theme.GetStyle("gradient-editor-badge");
        gradientEditorColumnsStyleRef = theme.GetStyle("gradient-editor-columns");
        gradientEditorColumnStyleRef = theme.GetStyle("gradient-editor-column");
        gradientEditorRowStyleRef = theme.GetStyle("gradient-editor-row");
        gradientEditorHeadingStyleRef = theme.GetStyle("gradient-editor-heading");
        gradientEditorCountStyleRef = theme.GetStyle("gradient-editor-count");
        gradientEditorLabelStyleRef = theme.GetStyle("gradient-editor-label");
        gradientEditorLocationStyleRef = theme.GetStyle("gradient-editor-location");
        gradientEditorLocationInputStyleRef = theme.GetStyle("gradient-editor-location-input");
        gradientEditorLocationUnitStyleRef = theme.GetStyle("gradient-editor-location-unit");
        gradientEditorDividerStyleRef = theme.GetStyle("gradient-editor-divider");
        gradientEditorActionsStyleRef = theme.GetStyle("gradient-editor-actions");
        gradientEditorTableStyleRef = theme.GetStyle("gradient-editor-table");
        gradientEditorTableHeadStyleRef = theme.GetStyle("gradient-editor-table-head");
        gradientEditorTableRowStyleRef = theme.GetStyle("gradient-editor-table-row");
        gradientEditorTypeCellStyleRef = theme.GetStyle("gradient-editor-type-cell");
        gradientEditorSwatchCellStyleRef = theme.GetStyle("gradient-editor-swatch-cell");
        gradientEditorHeadCellStyleRef = theme.GetStyle("gradient-editor-head-cell");
        gradientEditorHeadLocationStyleRef = theme.GetStyle("gradient-editor-head-location");
        gradientEditorValueCellStyleRef = theme.GetStyle("gradient-editor-value-cell");
        gradientEditorLocationCellStyleRef = theme.GetStyle("gradient-editor-location-cell");
    }

    Context& Prepare(GUIApplication& app, Context& context)
    {
        if (context.stylesGeneration == app.StylesGeneration())
            return context;
        context.styles.Load(app);
        context.stylesGeneration = app.StylesGeneration();
        // The load cleared every color style: drop the indices (without destroying them) so
        // they're made anew.
        context.gradientSwatches.Forget();
        ColorPickerState& p = context.picker;
        for (auto* index : { &p.svQuadColor, &p.hueStrip, &p.alphaStrip, &p.hueColor, &p.whiteColor,
                              &p.outlineColor, &p.newColor, &p.originalStyle })
            *index = VisualColorStyleIndex::Invalid;
        for (auto& index : p.gradientStyles)
            index = VisualColorStyleIndex::Invalid;
        GradientEditorState& e = context.gradientEditor;
        for (auto* index : { &e.previewGradientStyle, &e.stopEdgeColor, &e.stopOutlineColor, &e.stopHaloColor })
            *index = VisualColorStyleIndex::Invalid;
        return context;
    }

    const Styles& GetStyles(GUIApplication& app, Context& context) { return Prepare(app, context).styles; }

    void EndGUI(GUIApplication& app, Context& context)
    {
        Prepare(app, context);
        // A cached scope drawn from its capture didn't claim its swatches, but draws with them.
        for (const ID id : app.ReplayedSwatches())
            context.gradientSwatches.KeepAlive(id);
        context.gradientSwatches.NextFrame(app.styleManager);
    }

    void Cleanup(GUIApplication& app, Context& context)
    {
        for (ID* id : { &context.picker.windowID, &context.gradientEditor.windowID })
        {
            if (*id != ID::Invalid() && id->GetMode() == IDMode::Static)
                app.idManager.ReleaseStaticID(*id);
            *id = ID::Invalid();
        }
    }
}
