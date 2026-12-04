#pragma once

// What the color picker and the gradient editor keep while they're open, and what a gradient
// field's swatch keeps: part of color::Context.

#include <gui_core/gui_id.h>
#include <gui_core/input/gui_gesture.h>
#include <gui_core/style/gui_style.h>
#include <gui_core/style/gui_style_gradient.h>
#include <gui_controls/subsystems/gui_swatch_styles.h>

#include <optional>
#include <string>
#include <vector>

namespace tachyon::color
{
    /// @addtogroup controls
    /// @{

    /// Persistent state of the color picker popup. The picker opens off a ColorField
    /// swatch (triggerID), edits a working copy, and writes the result back to the
    /// caller's color. It lives across frames so the popup keeps its tab, palette and
    /// drag state while the popup is rebuilt each frame.
    struct ColorPickerState
    {
        tachyon::ID triggerID = tachyon::ID::Invalid(); ///< swatch that opened the picker
        tachyon::ID windowID  = tachyon::ID::Invalid(); ///< popup window ID
        float h = 0, s = 0, v = 0, a = 1;       ///< working HSV+A copy
        /// The hue in the active space (HSL's, Lab's or Oklab's angle), 0-1. Kept apart: a
        /// grey has none, and the strip and square still need one to work with.
        float spaceHue = 0;
        tachyon::color4f originalColor {};           ///< color when picker was opened
        bool  allowHDR      = false;                 ///< the opening field accepts HDR colors
        float hdrBrightness = 1.0f;                  ///< HDR multiplier; > 1 brightens past 1
        std::string hexText;                     ///< hex input field text

        tachyon::ColorSpace activeSpace = tachyon::ColorSpace::HSV;

        /// Components of the active space (H/S/V, R/G/B, L/a/b, ...). Members, since
        /// the channel tracks' handlers keep pointers to them until dispatch.
        float comp[3]     = { 0, 0, 0 };
        /// comp as last built; a difference next frame means a slider edited it.
        float snapComp[3] = { 0, 0, 0 };
        bool  slidersInitialized = false;

        /// Channel values shown 0-255 (and hue in degrees, S/V/L in percent), or 0-1.
        bool byteRange = true;
        /// The eyedropper is held: the color follows the screen under the cursor.
        bool picking   = false;
        std::optional<bool> canPick;     ///< whether the platform reads the screen (asked once)
        std::string context;   ///< what's being edited (the field's label), after the title

        /// OK keeps the color (and adds it to the recent ones), Cancel and the close button
        /// restore the one the picker opened with. Handled by the ColorField on its next frame.
        enum class CloseRequest { None, Ok, Cancel } closeRequest = CloseRequest::None;
        std::vector<tachyon::color4f> recent;   ///< newest first

        tachyon::VisualColorStyleIndex svQuadColor   = tachyon::VisualColorStyleIndex::Invalid;
        tachyon::VisualColorStyleIndex hueStrip      = tachyon::VisualColorStyleIndex::Invalid;
        tachyon::VisualColorStyleIndex alphaStrip    = tachyon::VisualColorStyleIndex::Invalid;
        /// The pure hue, shown in the hue handle.
        tachyon::VisualColorStyleIndex hueColor      = tachyon::VisualColorStyleIndex::Invalid;
        tachyon::VisualColorStyleIndex whiteColor    = tachyon::VisualColorStyleIndex::Invalid;
        /// Outline around the cursors and handles.
        tachyon::VisualColorStyleIndex outlineColor  = tachyon::VisualColorStyleIndex::Invalid;
        /// The new color, with its alpha.
        tachyon::VisualColorStyleIndex newColor      = tachyon::VisualColorStyleIndex::Invalid;
        tachyon::VisualColorStyleIndex originalStyle = tachyon::VisualColorStyleIndex::Invalid;

        /// What a press on the square or a strip changes.
        enum class DragTarget { None, Square, Hue, Alpha };
        /// The working color as HSV+A, the part a press on the square or a strip changes.
        struct HSVA { float h = 0.0f, s = 0.0f, v = 0.0f, a = 1.0f; };
        /// The press on the square or a strip, a drag from the start; the color before it is
        /// put back by Escape.
        tachyon::Gesture<HSVA> press;

        static constexpr int kNumGradientSliders = 4;
        tachyon::VisualColorStyleIndex gradientStyles[kNumGradientSliders] = {};

        struct PaletteSwatch { tachyon::color4f color {}; };
        /// The design's palette: red, orange, amber, green, teal (half clear), blue, sky,
        /// violet (half clear), pink, white, black, black (half clear).
        std::vector<PaletteSwatch> palette = {
            {{ 0.937f, 0.408f, 0.408f, 1.0f }}, {{ 0.965f, 0.620f, 0.294f, 1.0f }}, {{ 0.910f, 0.718f, 0.322f, 1.0f }},
            {{ 0.290f, 0.761f, 0.549f, 1.0f }}, {{ 0.165f, 0.776f, 0.729f, 0.5f }}, {{ 0.231f, 0.510f, 0.965f, 1.0f }},
            {{ 0.420f, 0.608f, 1.000f, 1.0f }}, {{ 0.659f, 0.545f, 0.980f, 0.5f }}, {{ 0.957f, 0.447f, 0.714f, 1.0f }},
            {{ 1.000f, 1.000f, 1.000f, 1.0f }}, {{ 0.000f, 0.000f, 0.000f, 1.0f }}, {{ 0.000f, 0.000f, 0.000f, 0.5f }},
        };
    };

    /// What the gradient editor lets a field's gradient have: a Gradient's 8 stops of 8-bit
    /// colors, or a GradientF's 64 of HDR ones, each blending to the next its own way.
    struct GradientEditLimits
    {
        int  maxStops            = Gradient::kMaxStops;
        bool hdr                 = false;   ///< colors over 1
        bool perStopInterpolation = false;  ///< each stop's StopInterpolation
    };

    /// Gradient editor popup state: edits a working copy, written back each frame it's open.
    struct GradientEditorState
    {
        tachyon::ID       triggerID = tachyon::ID::Invalid(); ///< swatch that opened the editor
        tachyon::ID       windowID  = tachyon::ID::Invalid(); ///< popup window ID
        tachyon::GradientF workingCopy {};                 ///< the gradient being edited
        GradientEditLimits limits {};                       ///< what the field's gradient can have
        int           selectedStop          = 0;       ///< index into workingCopy.stops
        tachyon::color4f  selectedStopColor {};            ///< selected stop's color, for its ColorField
        float         selectedStopPosition  = 0.0f;    ///< selected stop's position, for its Field

        tachyon::GradientF originalGradient {};            ///< to restore on Cancel
        tachyon::Gradient  originalGradient8 {};           ///< a Gradient field's own, restored exactly
        std::string          context;                         ///< the field's label, shown after the title

        /// OK keeps the gradient, Cancel and the close button restore the original one.
        /// Handled by the GradientField on its next frame.
        enum class CloseRequest { None, Ok, Cancel } closeRequest = CloseRequest::None;
        std::vector<tachyon::GradientF> savedPresets;      ///< "Save preset", for the session

        /// What a stop's drag changes, as it was at the press; put back by Escape.
        struct DragSnapshot
        {
            tachyon::GradientF gradient {};
            int                selectedStop = 0;
        };
        tachyon::Gesture<DragSnapshot> press;           ///< the press on a stop, a drag from the start
        int           dragStopIndex          = -1;      ///< the dragged stop, or -1
        float         dragGrab               = 0.0f;    ///< cursor minus the stop's offset at the press, so it doesn't jump
        bool          dragOff                = false;   ///< dragged well below the bar: removed on release

        tachyon::VisualColorStyleIndex previewGradientStyle = tachyon::VisualColorStyleIndex::Invalid;
        tachyon::VisualColorStyleIndex stopEdgeColor        = tachyon::VisualColorStyleIndex::Invalid;
        tachyon::VisualColorStyleIndex stopOutlineColor     = tachyon::VisualColorStyleIndex::Invalid;
        tachyon::VisualColorStyleIndex stopHaloColor        = tachyon::VisualColorStyleIndex::Invalid;
    };

    /// What a GradientField's swatch keeps besides its style: the gradient it was drawn from,
    /// so an unchanged one isn't sampled again, and what a click opens the editor with.
    struct GradientFieldSwatch
    {
        tachyon::GradientF drawn {};       ///< the gradient as last drawn
        bool               drawnSet = false;
        tachyon::Gradient  original8 {};   ///< a Gradient field's own, restored exactly on Cancel
        GradientEditLimits limits {};
        std::string        context;        ///< the field's label
    };

    /// A gradient field's swatch: its style and what it keeps besides.
    using GradientSwatch = SwatchStyles<GradientFieldSwatch>::Entry;

    /// @}
}
