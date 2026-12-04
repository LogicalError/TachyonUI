#pragma once

// App-level controls the examples build on: a timeline and its editor, and a 3D viewport. They
// belong to one kind of app rather than to the library, and show how an app writes controls
// of its own on the library's public API: free functions that take the app and a Context the
// app owns. Their styles are in themes/app_controls.css, which an app adds to its style files.
//
//     app_controls::Context controlsContext;   // a member of the app class
//
//     app_controls::Timeline(*this, controlsContext, playback, options);

#include <gui_controls/gui_application.h>
#include <gui_docking/gui_docking.h>
#include <app_controls/gui_timeline_types.h>
#include <app_controls/gui_viewport_types.h>

#include <cstdint>
#include <source_location>
#include <string>
#include <string_view>

namespace tachyon::app_controls
{
    /// The controls' styles, icons and colors, looked up in the theme after each load.
    struct Styles
    {
        StyleRef timelineStyleRef {};   ///< Timeline: the row
        StyleRef timelineTransportStyleRef {};   ///< its buttons
        StyleRef timelineButtonStyleRef {};   ///< a transport button: start, step, end
        StyleRef timelinePlayStyleRef {};   ///< play / pause, in the accent
        StyleRef timelineLoopStyleRef {};   ///< the loop toggle; selected while looping
        StyleRef timelineTimeStyleRef {};   ///< the time's well
        StyleRef timelineTimeCurrentStyleRef {};   ///< the time now, monospace
        StyleRef timelineTimeTotalStyleRef {};   ///< "/ " and the length
        StyleRef timelineFrameStyleRef {};   ///< the frame chip
        StyleRef timelineScrubberStyleRef {};   ///< the scrubber
        StyleRef timelineReadyStyleRef {};   ///< drawn: the progress fill
        StyleRef timelineTickStyleRef {};   ///< drawn: a tick every quarter second (or the like)
        StyleRef timelineTickMajorStyleRef {};   ///< drawn: a tick every second (or the like)
        StyleRef timelineMarkerStyleRef {};   ///< drawn: a marker's line
        StyleRef timelinePlayheadStyleRef {};   ///< drawn: the playhead's line and its head
        StyleRef timelineEditorStyleRef {};   ///< TimelineEditor: the whole
        StyleRef timelineToolbarStyleRef {};   ///< its toolbar: transport, time, fps, snap, zoom
        StyleRef timelineDividerStyleRef {};   ///< a line between the toolbar's groups
        StyleRef timelineFpsStyleRef {};   ///< the fps dropdown
        StyleRef timelineSnapStyleRef {};   ///< the Snap toggle; selected while snapping
        StyleRef viewportStyleRef {};   ///< Viewport: the view
        StyleRef viewportToolsStyleRef {};   ///< the tools' strip down its left
        StyleRef viewportToolStyleRef {};   ///< a tool's button; selected for the one in use
        StyleRef viewportAxisLabelStyleRef {};   ///< drawn: an axis's letter at the top right
        StyleRef timelineZoomStyleRef {};   ///< the zoom slider and its icons
        StyleRef timelineZoomIconStyleRef {};   ///< a magnifier beside the zoom slider
        StyleRef timelineHeaderStyleRef {};   ///< the row over the track list and the ruler
        StyleRef timelineListHeaderStyleRef {};   ///< "Tracks", the filter and the add button
        StyleRef timelineListTitleStyleRef {};   ///< "Tracks"
        StyleRef timelineFilterStyleRef {};   ///< the filter field
        StyleRef timelineAddTrackStyleRef {};   ///< the add-track button
        StyleRef timelineBodyStyleRef {};   ///< the track list and lanes, scrolled together
        StyleRef timelineListStyleRef {};   ///< the track list
        StyleRef timelineRowStyleRef {};   ///< a track's row; selected while it's the selected track
        StyleRef timelineChevronStyleRef {};   ///< a group's expand / collapse
        StyleRef timelineChipStyleRef {};   ///< a group's color chip
        StyleRef timelineGroupNameStyleRef {};   ///< a group's name
        StyleRef timelineTrackNameStyleRef {};   ///< another track's name, with its icon
        StyleRef timelineMuteStyleRef {};   ///< an audio track's M; selected while muted
        StyleRef timelineSoloStyleRef {};   ///< an audio track's S; selected while solo
        StyleRef timelineRulerStyleRef {};   ///< the ruler over the lanes
        StyleRef timelineRulerLabelStyleRef {};   ///< drawn: a second's label on the ruler
        StyleRef timelinePlayheadLabelStyleRef {};   ///< drawn: the playhead's time on the ruler
        StyleRef timelineLanesStyleRef {};   ///< the lanes
        StyleRef timelineLaneSelectedStyleRef {};   ///< drawn: the selected track's lane
        StyleRef timelineRowLineStyleRef {};   ///< drawn: the line under a row
        StyleRef timelineOutsideStyleRef {};   ///< drawn: the lanes outside the loop range
        StyleRef timelineLoopRangeStyleRef {};   ///< drawn: the loop range on the ruler
        StyleRef timelineLoopEdgeStyleRef {};   ///< drawn: its ends
        StyleRef timelineClipStyleRef {};   ///< drawn: an audio clip
        StyleRef timelineEventStyleRef {};   ///< drawn: an event's line
        StyleRef timelineEventChipStyleRef {};   ///< drawn: the chip under an event's name
        StyleRef timelineEventLabelStyleRef {};   ///< drawn: an event's name
        StyleRef timelineBoxSelectStyleRef {};   ///< drawn: the box being dragged to select keys
        StyleRef timelineScrollStyleRef {};   ///< the scroll bar under the lanes
        StyleRef timelineScrollThumbStyleRef {};   ///< drawn: its thumb
        IconID timelineStartIcon {};   ///< Timeline: go to the start
        IconID timelineStepBackIcon {};   ///< Timeline: a frame back
        IconID timelineStepIcon {};   ///< Timeline: a frame on
        IconID timelineEndIcon {};   ///< Timeline: go to the end
        IconID timelineLoopIcon {};   ///< Timeline: loop
        IconID timelinePrevKeyIcon {};   ///< TimelineEditor: the previous key
        IconID timelineNextKeyIcon {};   ///< TimelineEditor: the next key
        IconID timelineSnapIcon {};   ///< TimelineEditor: snap (a magnet)
        IconID timelineZoomInIcon {};   ///< TimelineEditor: zoom in
        IconID timelineZoomOutIcon {};   ///< TimelineEditor: zoom out
        IconID timelineLockIcon {};   ///< TimelineEditor: a group locked
        IconID timelineUnlockIcon {};   ///< TimelineEditor: a group unlocked
        IconID timelineKeyIcon {};   ///< TimelineEditor: add a key (a diamond)
        IconID timelineAudioIcon {};   ///< TimelineEditor: an audio track
        IconID timelineEventsIcon {};   ///< TimelineEditor: an events track (a flag)
        IconID viewportSelectIcon {};   ///< Viewport's tools: select (a pointer)
        IconID viewportMoveIcon {};   ///< move (four arrows)
        IconID viewportRotateIcon {};   ///< rotate (a turning arrow)
        IconID viewportScaleIcon {};   ///< scale (a corner pulled out)
        /// TimelineEditor's keys: a key, its edge, a selected key and its edge, a group's
        /// summary key, and an audio clip's waveform.
        VisualColorStyleIndex timelineKeyColor {}, timelineKeyEdgeColor {}, timelineKeySelectedColor {},
                              timelineKeySelectedEdgeColor {}, timelineSummaryKeyColor {}, timelineWaveColor {};
        /// The viewport's axes: [0] the warning color an axis turns under the pointer, then x,
        /// y and z (--axis-x, --axis-y, --axis-z), and white; each faded for the far side.
        VisualColorStyleIndex axisColors[5] {}, axisFadedColors[5] {};
        VisualColorStyleIndex selectionColor {};   ///< --text-1: a selected object's dot

        /// Looks them all up in `app`'s theme, after it loads.
        void Load(GUIApplication& app);
    };

    /// What the controls keep from frame to frame, the app's to own and pass to each of them.
    struct Context
    {
        Styles   styles;
        uint32_t stylesGeneration = 0;   ///< the app's StylesGeneration the styles were looked up at
    };

    /// The controls' styles in `app`'s theme, looked up again after each theme load.
    const Styles& GetStyles(GUIApplication& app, Context& context);

    /// @name Timeline
    ///@{

    /// Playback on one row: go to the start, step back a frame, play or pause, step on a
    /// frame, go to the end and loop; the time and frame; and a scrubber with ticks (every
    /// second when there's room), the `progress` fill, a line per marker and the playhead.
    /// A press or drag on the scrubber moves the playhead there, onto a frame. Keys on the
    /// focused scrubber: Space plays or pauses, Left / Right step a frame, Page Down /
    /// Page Up go to the previous / next marker, Home / End to the ends; Escape during a
    /// drag puts the playhead back. A step is a frame, or a hundredth of the length
    /// without frames; stepping pauses.
    /// Edits `state`; the app moves it on while it plays (AdvanceTimeline). Returns true
    /// on the frame the user changed it.
    bool        Timeline(GUIApplication& app, Context& context, ID id, TimelineState& state, const TimelineOptions& options, LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline bool Timeline(GUIApplication& app, Context& context,        TimelineState& state, const TimelineOptions& options, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Timeline(app, context, app.idManager.AllocateDynamicID(site), state, options, std::move(constraints)); }

    /// A timeline editor over `view`: a toolbar (the transport, with the previous and next
    /// key in place of the frame steps; the time; the frame rate; Snap; zoom), the track
    /// list beside the ruler and the lanes, and a scroll bar under them.
    /// - The track list: groups (a chevron, a color chip, eye and lock), properties (a
    ///   button to key them at the playhead), audio (mute, solo) and events; a filter and
    ///   an add button (`onAddTrack`) over it; a right click opens `onTrackContextMenu`.
    /// - The ruler: a press or drag moves the playhead; Shift + drag sets the loop range,
    ///   its ends drag, Ctrl + click clears it.
    /// - The lanes: keys (a group's summed up), audio clips with their waveform, events.
    ///   A click selects a key (Shift adds, Ctrl toggles), a drag on the empty lanes
    ///   selects those in a box, and a drag on a selected key moves them all, onto frames
    ///   while Snap is on; Escape puts them back.
    /// - Over the ruler and the lanes, the wheel zooms round the pointer and Shift + the
    ///   wheel pans; a drag with the right button pans along the time and scrolls the
    ///   rows.
    /// - Keys on the focused lanes: Delete removes the selected keys, Left / Right move
    ///   them a frame, Ctrl+A selects them all, K keys the selected track at the playhead,
    ///   Space plays or pauses, Home / End go to the ends, Escape clears the selection.
    /// Every change to the tracks or the loop range is a TimelineEdit, handed to the data's
    /// `onEdit` for undo; the playhead and selection change directly. `view` is a
    /// TimelineView, or `{ data, state }` for one of several editors of the same tracks.
    void        TimelineEditor(GUIApplication& app, Context& context, ID id, TimelineViewRef view, LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline void TimelineEditor(GUIApplication& app, Context& context,        TimelineViewRef view, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { TimelineEditor(app, context, app.idManager.AllocateDynamicID(site), view, std::move(constraints)); }

    ///@}


    /// A 3D view: the app's scene, drawn by `view.onRender` into an image the library keeps
    /// at the view's size, a camera the mouse moves round it, the move, rotate and scale
    /// gizmos over the selection, the tools down the left and the axes at the top right.
    /// True on the frame after a gizmo's drag changed the selection.
    ///
    ///     ViewportView scene;   // a member
    ///     scene.onRender = [this](const ViewportRenderContext& ctx) { DrawScene(ctx); };
    ///     scene.onClick  = [this](const Ray& ray, KeyModifier) { Pick(ray); };
    ///     if (Viewport(app, context, app.idManager.AllocateDynamicID("scene"), scene, LayoutOverride{}.FlexGrow(1)))
    ///         MoveSelected(scene.selection);
    bool        Viewport(GUIApplication& app, Context& context, ID id, ViewportView& view, LayoutOverride&& constraints = {});
    /// As above, with the call site as the ID.
    inline bool Viewport(GUIApplication& app, Context& context,        ViewportView& view, LayoutOverride&& constraints = {}, std::source_location site = std::source_location::current()) { return Viewport(app, context, app.idManager.AllocateDynamicID(site), view, std::move(constraints)); }

    /// A view's own state as text, for a panel to keep with its layout, and back (docking::Panel::saveState and
    /// docking::Panel::restoreState).
    /// The part of a timeline in view and its zoom slider.
    std::string SaveViewState(const TimelineViewState& view);
    bool        RestoreViewState(TimelineViewState& view, std::string_view state);
    /// A viewport's camera: where it looks, from how far and which way, its field of view and
    /// whether it's orthographic.
    std::string SaveViewState(const ViewportCamera& camera);
    bool        RestoreViewState(ViewportCamera& camera, std::string_view state);
}
