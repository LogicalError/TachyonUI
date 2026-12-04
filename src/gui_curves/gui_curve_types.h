#pragma once

#include <gui_core/gui_base_types.h>
#include <gui_core/gui_id.h>
#include <gui_core/input/gui_gesture.h>
#include <gui_controls/gui_widget_state_types.h>   // DoubleClickTracker
#include <gui_controls/gui_view_ref.h>

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <unordered_set>
#include <vector>

namespace tachyon { class IDManager; }

namespace tachyon::curves
{

    /// @addtogroup app
    /// @{

    // =========================================================================
    // Curves
    // =========================================================================

    /// How a key's slopes are set: worked out from its neighbors, or by the user.
    enum class CurveTangentMode : uint8_t
    {
        Auto,     ///< smooth through the key, without overshooting its neighbors (the default)
        Aligned,  ///< one slope the user sets, the same on both sides
        Free,     ///< each side its own slope, the user's
        Flat,     ///< level on both sides
    };

    /// How a curve runs from a key to the next.
    enum class CurveInterpolation : uint8_t
    {
        Bezier,    ///< a curve shaped by the two keys' slopes (the default)
        Linear,    ///< straight to the next key
        Constant,  ///< holds the key's value up to the next key: a step
    };

    /// What a curve does before its first key or after its last.
    enum class CurveWrapMode : uint8_t
    {
        Clamp,     ///< holds the end key's value
        Loop,      ///< repeats the curve
        PingPong,  ///< repeats it, every other time backwards
    };

    /// A key: a time where the curve has a value, its slopes on either side, and how the
    /// curve runs on to the next key.
    struct CurveKey
    {
        ID                 stableID = ID::Invalid();   ///< assigned once on creation, for its selection
        float              time     = 0.0f;
        float              value    = 0.0f;
        float              inSlope  = 0.0f;   ///< the slope arriving, value per time
        float              outSlope = 0.0f;   ///< the slope leaving
        CurveTangentMode   tangents = CurveTangentMode::Auto;
        CurveInterpolation interpolation = CurveInterpolation::Bezier;   ///< to the next key

        bool operator==(const CurveKey&) const = default;
    };

    /// A curve: keys in time order, joined by segments as each key's interpolation says: a
    /// cubic (Hermite) one taking the keys' slopes, as an animation curve does, a straight
    /// line or a step.
    struct Curve
    {
        std::vector<CurveKey> keys;
        CurveWrapMode         preWrap  = CurveWrapMode::Clamp;   ///< before the first key
        CurveWrapMode         postWrap = CurveWrapMode::Clamp;   ///< after the last

        bool operator==(const Curve&) const = default;
    };

    /// The curve's value at `time`; 0 without keys. NaN or infinite times count as 0.
    ///     const float falloff = EvaluateCurve(curve, distance / radius);
    float EvaluateCurve(const Curve& curve, float time);

    /// Works out the slopes their mode sets: Auto from the neighbors, Flat level, Aligned the
    /// leaving slope on both sides. The edits call it; call it after changing keys yourself.
    void UpdateCurveTangents(Curve& curve);

    /// A curve, with its keys' tangents worked out: one key at each `points` (time, value).
    Curve MakeCurve(std::span<const float2> points, CurveTangentMode mode = CurveTangentMode::Auto,
                    CurveInterpolation interpolation = CurveInterpolation::Bezier);

    /// The color a channel is drawn in.
    enum class CurveChannelColor : uint8_t
    {
        Value,   ///< one value: the warning color, as a scalar channel in the design
        Red,     ///< the X axis color
        Green,   ///< the Y axis color
        Blue,    ///< the Z axis color
        Alpha,   ///< the primary text color
    };

    /// One of a CurveView's curves, such as the red one of a color's.
    struct CurveChannel
    {
        std::string       name;   ///< shown in the editor when there are several: "R", "Alpha"
        /// The groups it's in, outermost first, split by '/': "Sphere/Position". With paths,
        /// the editor lists the channels as a tree; channels in a group go together.
        std::string       path;
        CurveChannelColor color = CurveChannelColor::Value;
        bool              visible = true;   ///< drawn; a hidden channel's keys can't be picked
        Curve             curve;

        bool operator==(const CurveChannel&) const = default;
    };

    /// The span a CurveField shows, from timeMin to timeMax and valueMin to valueMax.
    struct CurveRange
    {
        float timeMin  = 0.0f;
        float timeMax  = 1.0f;
        float valueMin = 0.0f;
        float valueMax = 1.0f;

        bool operator==(const CurveRange&) const = default;
    };

    /// A named curve the editor offers to start from, as a thumbnail under the plot.
    struct CurvePreset
    {
        std::string name;    ///< its tooltip
        Curve       curve;   ///< over 0 to 1, both ways; stretched to the range when used
    };

    /// The built-in presets: constant, linear, ease in, ease out, ease in and out, and their
    /// mirror images.
    std::span<const CurvePreset> DefaultCurvePresets();

    /// A change to a CurveView, for undo: what each changed channel's curve was before and
    /// after. Every change the editor makes is one; ApplyCurveEdit does or undoes it.
    struct CurveEdit
    {
        struct Change { int channel = -1; Curve from, to; };
        std::vector<Change> changes;

        bool empty() const { return changes.empty(); }
    };

    /// A CurveField's curves, kept by the app from frame to frame. Everything the user changes
    /// comes to the app as a CurveEdit (onEdit), already applied, for its undo history. Show
    /// them with CurveField or CurveEditor: a CurveView for one place, or this and a
    /// CurveViewState per view to show them in several.
    struct CurveData
    {
        std::vector<CurveChannel> channels;   ///< one for a plain curve; four for a color's R, G, B and A
        /// What the field shows, and where the editor opens. Keys stay in its time span; in
        /// its value span too with clampValues.
        CurveRange                range;
        bool                      clampValues = false;
        /// The thumbnails under the plot; empty: DefaultCurvePresets().
        std::vector<CurvePreset>  presets;

        /// Frames a second, for animation curves: times show as frames, keys land on them,
        /// and the editor lays out as an animation editor: the interpolation and tangents over
        /// the plot, a frame ruler with the playhead, no presets. 0: plain times.
        float                     fps = 0.0f;
        /// The playhead, in seconds, with fps set: on the ruler and through the plot, and each
        /// channel's value there in the tree.
        float                     playhead = 0.0f;
        /// The user moved the playhead on the ruler (already set): sync your timeline.
        std::function<void(float time)> onPlayheadChanged;

        /// A change the user made, already applied: put it in the undo history.
        std::function<void(const CurveEdit&)> onEdit;

        /// Raised by each edit applied, so every view of the curves can tell they changed.
        uint32_t                  revision = 0;
    };

    /// How one CurveField or CurveEditor shows a CurveData: the channel worked on, the
    /// selection, the part in view, and what the user is doing in it. Keep one per view, from
    /// frame to frame.
    struct CurveViewState
    {
        int                       activeChannel = 0;   ///< the one whose keys can be picked and added to
        std::unordered_set<ID>    selectedKeys;        ///< by stableID

        /// @name Internal: kept between frames while the user works
        ///@{
        CurveRange        shown;                ///< the part of the plot in view
        bool              shownSet = false;     ///< false until the editor first opens: then `range`
        std::unordered_set<std::string> collapsedGroups;   ///< the tree's closed groups, by path
        Gesture<>         playheadDrag;         ///< the ruler pressed
        bool              popupOpen = false;    ///< the field's editor window is open
        ID                popupID = ID::Invalid();
        Gesture<std::vector<Curve>> keyDrag;    ///< moving the selected keys; the curves as they were
        float2            keyDragFrom {};       ///< the time and value under the press
        bool              keyMoved = false;
        Gesture<std::vector<Curve>> tangentDrag;   ///< a handle; the curves as they were
        ID                tangentKey = ID::Invalid();
        bool              tangentOut = false;   ///< the leaving side's handle
        /// What's under the pointer, for its hover look: a key, else a handle, else a curve.
        struct HoverTarget
        {
            ID   key       = ID::Invalid();     ///< a key
            ID   handleKey = ID::Invalid();     ///< the key whose handle it is ...
            bool handleOut = false;             ///< ... and which side
            int  channel   = -1;                ///< the channel whose curve it is, away from keys and handles
            bool operator==(const HoverTarget&) const = default;
        };
        HoverPart<HoverTarget> hover;
        Gesture<std::unordered_set<ID>> boxSelect;   ///< the selection to go back to: before a Shift / Ctrl box, else none
        float2            boxFrom {}, boxTo {};  ///< in time and value
        Gesture<CurveRange> pan;                ///< the middle button (or Alt + left) held over the plot; the view as it was
        ID                menuKey = ID::Invalid();   ///< the key a right click opened the menu for
        float2            menuAt {};             ///< where the right click was, in time and value
        uint32_t          menuOpening = 0;       ///< the context menu opening the menu was built for
        IntRect           plotRect {};           ///< the plot's grid last frame, in screen pixels
        DoubleClickTracker plotClicks;          ///< a double click on the plot adds a key
        float2            lastClick {};          ///< where the last click on the plot was, in pixels
        uint32_t          edits = 0;             ///< counts the edits committed through this view, for CurveField's return
        uint32_t          editsSeen = 0;         ///< the count CurveField last saw
        uint32_t          seenRevision = 0;      ///< the curves' revision this view last built
        ///@}
    };

    /// Curves shown in one place: the curves and the one view of them together.
    struct CurveView : CurveData, CurveViewState
    {
    };

    /// Curves and one view of them, as CurveField, CurveEditor and the helpers take them.
    using CurveViewRef      = BasicViewRef<CurveData, CurveViewState>;
    using ConstCurveViewRef = BasicViewRef<const CurveData, const CurveViewState>;

    /// Does (or with `undo`, undoes) `edit` on the curves, and raises their revision.
    void ApplyCurveEdit(CurveData& data, const CurveEdit& edit, bool undo = false);
    /// Applies `edit`, lets go of what it took from the view's selection, and hands it to
    /// `view.data.onEdit`; does nothing for an empty one.
    void CommitCurveEdit(CurveViewRef view, const CurveEdit& edit);
    /// Releases the static IDs of the keys only the side of `edit` not in effect holds: done,
    /// what its undo would bring back; `undone`, what its redo would add. For the edit's step
    /// leaving the undo history (UndoHistory::Step::drop).
    void ReleaseCurveEditIDs(IDManager& ids, const CurveEdit& edit, bool undone);
    /// After an edit (through this view or another): lets go of the selected keys that are
    /// gone, and of what the view kept of them. The curve controls do it as they build;
    /// returns whether the curves had changed since.
    bool PruneCurveSelection(CurveViewRef view);

    /// A key on `channel` at `time` with `value`, kept in the curves' range; none on a hidden
    /// channel, or where the channel has a key at that time already.
    CurveEdit AddCurveKeyEdit(const CurveData& data, int channel, float time, float value, ID keyID);
    /// With fps set, `time` on the nearest frame; as it is without.
    float SnapToFrame(const CurveData& data, float time);
    /// The view's selected keys gone, from every channel.
    CurveEdit DeleteSelectedCurveKeysEdit(ConstCurveViewRef view);
    /// The selected keys' tangent mode set; to Free or Aligned, each side keeps its slope.
    CurveEdit SetCurveTangentModeEdit(ConstCurveViewRef view, CurveTangentMode mode);
    /// The selected keys' interpolation to the next key set.
    CurveEdit SetCurveInterpolationEdit(ConstCurveViewRef view, CurveInterpolation interpolation);
    /// `channel`'s curve made `preset` stretched over the curves' range, with new key IDs from
    /// `makeID`.
    CurveEdit ApplyCurvePresetEdit(const CurveData& data, int channel, const CurvePreset& preset,
                                   const std::function<ID()>& makeID);
    /// A channel's wrap modes set.
    CurveEdit SetCurveWrapEdit(const CurveData& data, int channel, CurveWrapMode pre, CurveWrapMode post);

    /// @}
}
