#pragma once

// Curves: a curve field and its editor, and plots. A library of its own on gui_controls, in
// namespace tachyon::curves: each control is a free function that takes the application and
// a curves::Context, which the app owns.
//
//     curves::Context curvesContext;   // a member of the app class
//
//     curves::CurveField(*this, curvesContext, falloff);
//     curves::Plot(*this, curvesContext, histogram);

#include <gui_controls/gui_application.h>
#include <gui_curves/gui_curve_types.h>
#include <gui_curves/gui_plot_types.h>

#include <cstdint>
#include <source_location>
#include <string>
#include <string_view>

namespace tachyon::curves
{
    /// @addtogroup controls
    /// @{

    /// The curves' and plots' styles, icons and colors, looked up in the theme after each load.
    struct Styles
    {
        StyleRef curveFrameAllStyleRef {};   ///< CurveEditor: Frame all, a flat button
        StyleRef curveFieldStyleRef {};   ///< CurveField: the box the curve is drawn in
        StyleRef curveWindowStyleRef {};   ///< its editor's window
        StyleRef curveToolbarStyleRef {};   ///< the editor's rows over and under the plot
        StyleRef curveChannelStyleRef {};   ///< a channel's chip; selected for the active one
        StyleRef curvePlotStyleRef {};   ///< the plot; its padding holds the grid's labels
        StyleRef curveLabelStyleRef {};   ///< drawn: a grid line's number
        StyleRef curveReadoutStyleRef {};   ///< drawn: the selected key's time and value beside it
        StyleRef curveBoxSelectStyleRef {};   ///< drawn: the box a drag on the plot selects with
        StyleRef curvePresetStyleRef {};   ///< a preset's thumbnail button
        StyleRef curvePlotFramesStyleRef {};   ///< the plot with fps set: no time labels under it
        StyleRef curveTreeStyleRef {};   ///< the channel list down the left
        StyleRef curveTreeHeaderStyleRef {};   ///< its header: Channel, and the playhead's frame
        StyleRef curveTreeGroupStyleRef {};   ///< a group's row, its chevron before its name
        StyleRef curveTreeRowStyleRef {};   ///< a channel's row; selected for the active one
        StyleRef curveTreeRowHiddenStyleRef {};   ///< a hidden channel's row, faded
        StyleRef curveTreeSwatchStyleRef {};   ///< a channel's color square
        StyleRef curveTreeNameStyleRef {};   ///< a channel's name
        StyleRef curveTreeValueStyleRef {};   ///< its value at the playhead
        StyleRef curveRulerStyleRef {};   ///< the frame ruler over the plot
        StyleRef curveRulerLabelStyleRef {};   ///< drawn: a frame number on it
        StyleRef curvePlayheadStyleRef {};   ///< drawn: the playhead's frame, in its pill
        StyleRef plotToolbarStyleRef {};   ///< Plot: the row of series chips over it
        StyleRef plotChannelStyleRef {};   ///< a series' chip; selected for the one shown
        StyleRef plotStyleRef {};   ///< the plot; its padding holds the labels and the handles
        StyleRef plotLabelStyleRef {};   ///< drawn: a grid line's number
        StyleRef plotReadoutStyleRef {};   ///< drawn: the values under the pointer
        IconID curveFrameAllIcon {};   ///< CurveField's editor: show all the keys (four corners)
        IconID curveConstantIcon {};   ///< its interpolations: a step
        IconID curveLinearIcon {};   ///< straight lines
        IconID curveBezierIcon {};   ///< a smooth curve
        /// A curve editor's: the plot's grid, its major lines and its lines at zero; a key's edge
        /// (the plot's color); a selected key and its tangent handles.
        VisualColorStyleIndex curveGridColor {};
        VisualColorStyleIndex curveGridMajorColor {};
        VisualColorStyleIndex curveZeroColor {};
        VisualColorStyleIndex curveKeyEdgeColor {};
        VisualColorStyleIndex curveSelectedKeyColor {};
        VisualColorStyleIndex curveHandleColor {};
        /// A channel's color by CurveChannelColor, and the same at 55% for the channels not
        /// being edited.
        VisualColorStyleIndex curveChannelColors[5] {};
        VisualColorStyleIndex curveChannelFadedColors[5] {};

        /// Looks them all up in `app`'s theme, after it loads.
        void Load(GUIApplication& app);
    };

    /// What the curves keep from frame to frame, the app's to own and pass to each of them.
    struct Context
    {
        Styles   styles;
        uint32_t stylesGeneration = 0;   ///< the app's StylesGeneration the styles were looked up at
    };

    /// The curves' styles in `app`'s theme, looked up again after each theme load.
    const Styles& GetStyles(GUIApplication& app, Context& context);

    /// @name Curves
    ///@{

    /// A curve in a box, over the curves' range: a click opens the curve editor (CurveEditor)
    /// in a window under it. Every change comes to the curves' `onEdit`, already applied.
    /// True on the frame after a change made in it, as a field's is. `view` is a CurveView,
    /// or `{ data, state }` for one of several views of the same curves.
    ///     CurveView falloff;   // a member: one channel, keys over 0 to 1
    ///     Label("Falloff");
    ///     CurveField(app, context, app.idManager.AllocateDynamicID("falloff"), falloff);
    bool        CurveField(GUIApplication& app, Context& context, ID id, CurveViewRef view, LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline bool CurveField(GUIApplication& app, Context& context,        CurveViewRef view, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return CurveField(app, context, app.idManager.AllocateDynamicID(site), view, std::move(constraints)); }

    /// The curve editor a CurveField opens, as a control of its own: the channels and the
    /// selected key's time and value over the plot; the keys, their tangent handles and the
    /// grid on it; the presets and the wrap modes under it.
    void        CurveEditor(GUIApplication& app, Context& context, ID id, CurveViewRef view, LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline void CurveEditor(GUIApplication& app, Context& context,        CurveViewRef view, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { CurveEditor(app, context, app.idManager.AllocateDynamicID(site), view, std::move(constraints)); }

    /// Series of values as lines, bars or areas over the x range (a histogram's channels),
    /// with a chip per series to show one on its own, the values under the pointer, and
    /// handles dragged along x under the plot. True on the frame after a handle moved in
    /// it. `view` is a PlotView, or `{ data, state }` for one of several views of a plot.
    ///
    ///     PlotView levels;   // a member
    ///     levels.series  = { PlotSeries{ .name = "Luma", .values = HistogramBins(lumas, 256) } };
    ///     levels.handles = { { "Black", 0.0f }, { "White", 1.0f } };
    ///     if (Plot(app, context, app.idManager.AllocateDynamicID("levels"), levels))
    ///         ApplyLevels(levels.handles[0].x, levels.handles[1].x);
    bool        Plot(GUIApplication& app, Context& context, ID id, PlotViewRef view, LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline bool Plot(GUIApplication& app, Context& context,        PlotViewRef view, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Plot(app, context, app.idManager.AllocateDynamicID(site), view, std::move(constraints)); }


    ///@}

    /// A curve plot's own state as text, for a panel to keep with its layout, and back (Panel::saveState and
    /// Panel::restoreState).
    /// The part of a curve plot in view in its editor. Empty until the editor has shown it.
    std::string SaveViewState(const CurveViewState& view);
    bool        RestoreViewState(CurveViewState& view, std::string_view state);

    /// @}
}
