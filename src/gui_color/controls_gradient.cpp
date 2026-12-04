#include <gui_color/gui_color.h>
#include <array>
#include <string>
#include <cstdio>
#include <gui_color/controls_color_internal.h>   // SetColorStyle (shared with controls_color.cpp)

#include <algorithm>
#include <cmath>

// Gradient controls: GradientField, EmitGradientEditor.

namespace
{
    // Create/update a VisualColorStyleIndex that draws a gradient horizontally, from its
    // samples (a GradientF's colors clamped for display); `opaque` drops the alpha.
    void SetGradientPreviewStyle(tachyon::StyleManager& sm, tachyon::VisualColorStyleIndex& idx,
                                 const tachyon::GradientF& gradient, bool opaque = false)
    {
        std::array<tachyon::color4b, 256> row{};
        gradient.WriteTo(std::span<tachyon::color4b>(row));
        if (opaque)
        {
            // A fully see-through sample's color counts for nothing in the blend (the colors
            // are weighted by alpha), so it takes its nearest visible neighbour's: a gradient
            // fading in from a transparent stop is that first visible color right to its end.
            const auto first = std::find_if(row.begin(), row.end(), [](tachyon::color4b c) { return c.a > 0; });
            if (first != row.end())
            {
                tachyon::color4b last = *first;
                for (tachyon::color4b& c : row)
                {
                    if (c.a > 0) last = c;
                    else c = last;
                    c.a = 255;
                }
            }
            else
                for (tachyon::color4b& c : row)
                    c.a = 255;
        }
        tachyon::ColorStyle cs;
        cs.type = tachyon::ColorType::LinearGradient;
        cs.SetTransformation(tachyon::float3(0, 1, 0), tachyon::float3(1, 0, 0)); // horizontal
        if (idx == tachyon::VisualColorStyleIndex::Invalid)
            idx = sm.CreateColorStyle(cs, row);
        else
            sm.UpdateColorStyle(idx, cs, row);
    }

    tachyon::color4f Clamp01(tachyon::color4f c)
    {
        return { std::clamp(c.r, 0.0f, 1.0f), std::clamp(c.g, 0.0f, 1.0f), std::clamp(c.b, 0.0f, 1.0f), std::clamp(c.a, 0.0f, 1.0f) };
    }

    float Brightest(tachyon::color4f c) { return std::max({ c.r, c.g, c.b }); }

    // The gradient where it's brighter than 1, see-through elsewhere (in the same color, so
    // the edges don't darken): the band over an HDR gradient's bar.
    void SetHdrBandStyle(tachyon::StyleManager& sm, tachyon::VisualColorStyleIndex& idx, const tachyon::GradientF& gradient)
    {
        std::array<tachyon::color4b, 256> row{};
        for (size_t i = 0; i < row.size(); ++i)
        {
            const tachyon::color4f c = gradient.Sample(float(i) / float(row.size() - 1));
            const tachyon::color4f k = Clamp01(c);
            row[i] = tachyon::color4b{ uint8_t(std::lround(k.r * 255.0f)), uint8_t(std::lround(k.g * 255.0f)),
                                       uint8_t(std::lround(k.b * 255.0f)), uint8_t(Brightest(c) > 1.0f ? 255 : 0) };
        }
        tachyon::ColorStyle cs;
        cs.type = tachyon::ColorType::LinearGradient;
        cs.SetTransformation(tachyon::float3(0, 1, 0), tachyon::float3(1, 0, 0)); // horizontal
        if (idx == tachyon::VisualColorStyleIndex::Invalid)
            idx = sm.CreateColorStyle(cs, row);
        else
            sm.UpdateColorStyle(idx, cs, row);
    }
}


namespace tachyon::color
{
    // ---------------------------------------------------------------------------
    // GradientField - gradient swatch + editor popup
    // ---------------------------------------------------------------------------

    bool GradientField(GUIApplication& app, Context& context, ID id, Gradient& value, StyleRef style, LayoutOverride&& constraints)
    {
        if (value.stopCount > Gradient::kMaxStops)
        {
            app.ReportMisuse("GUIApplication: a gradient with more stops than Gradient::kMaxStops (clamped)");
            value.stopCount = Gradient::kMaxStops;
        }
        const Gradient before = value;
        // The core edits a copy, not `value`: both in the application's buffers, which keep
        // their storage from field to field.
        GradientF& given  = context.gradientFieldGiven;
        GradientF& edited = context.gradientFieldEdited;
        given.Assign(value);
        edited = given;
        bool cancelled = false;
        (void)GradientFieldCore(app, context, id, edited, &value, cancelled, style, std::move(constraints));
        if (cancelled)
            value = context.gradientEditor.originalGradient8;   // exactly as it was
        else if (!(edited == given))
        {
            // Only an edit writes back: the stops and the blend space, the rest kept.
            Gradient out = edited.ToGradient();
            out.type  = value.type == GradientType::None ? GradientType::Linear : value.type;
            out.value = value.value;
            value = out;
        }
        const bool changed = !(value == before);
        app.guiStateManager.SetModified(changed);
        return changed;
    }

    bool GradientField(GUIApplication& app, Context& context, ID id, GradientF& value, StyleRef style, LayoutOverride&& constraints)
    {
        if (value.stops.size() > size_t(GradientF::kMaxStops))
        {
            app.ReportMisuse("GUIApplication: a gradient with more stops than GradientF::kMaxStops (clamped)");
            value.stops.resize(size_t(GradientF::kMaxStops));
        }
        const GradientF before = value;
        bool cancelled = false;
        (void)GradientFieldCore(app, context, id, value, nullptr, cancelled, style, std::move(constraints));
        const bool changed = !(value == before);
        app.guiStateManager.SetModified(changed);
        return changed;
    }

    bool GradientFieldCore(GUIApplication& app, Context& context, ID id, GradientF& value, const Gradient* gradient8, bool& cancelled,
                                           StyleRef style, LayoutOverride&& constraints)
    {
        const Styles& styles = GetStyles(app, context);
        cancelled = false;
        const GradientEditLimits limits = gradient8 ? GradientEditLimits{ Gradient::kMaxStops, false, false }
                                                    : GradientEditLimits{ GradientF::kMaxStops, true, true };

        // ---- Gradient swatch (inline preview bar) ----
        const ID swatchID = id;
        auto& ge = context.gradientEditor;
        // Escape is Cancel, and the keyboard goes back to the swatch.
        if (ge.triggerID == swatchID && ge.closeRequest == GradientEditorState::CloseRequest::None && app.TakeEscapeFor(ge.windowID, swatchID))
        {
            ge.closeRequest = GradientEditorState::CloseRequest::Cancel;
            app.guiStateManager.Interaction().SetFocusID(swatchID);
        }
        // OK keeps the gradient; Cancel and the close button restore the original.
        if (ge.triggerID == swatchID && ge.closeRequest != GradientEditorState::CloseRequest::None)
        {
            if (ge.closeRequest == GradientEditorState::CloseRequest::Cancel)
            {
                value = ge.originalGradient;
                cancelled = true;
            }
            ge.closeRequest = GradientEditorState::CloseRequest::None;
            ge.triggerID = ID::Invalid();
        }
        const bool editorIsOpen = (ge.triggerID == swatchID); // this field's editor, not just any

        // Persistent style indices for this swatch: the gradient as it is, and opaque. The bar
        // is sampled again only when the gradient changed. Copied out, as a later claim can
        // add entries.
        app.NoteSwatchClaim(swatchID);
        GradientSwatch& field = context.gradientSwatches.Claim(swatchID);
        const ID opaqueID = app.idManager.AllocateDynamicID("gradient_opaque");
        app.NoteSwatchClaim(opaqueID);
        auto& opaqueStyle = context.gradientSwatches.Claim(opaqueID).index;
        const bool redraw = field.index == VisualColorStyleIndex::Invalid || opaqueStyle == VisualColorStyleIndex::Invalid
                         || !field.data.drawnSet || !(field.data.drawn == value);
        if (redraw)
        {
            SetGradientPreviewStyle(app.styleManager, field.index, value);
            SetGradientPreviewStyle(app.styleManager, opaqueStyle, value, /*opaque*/ true);
            field.data.drawn    = value;   // into the storage it has
            field.data.drawnSet = true;
        }
        const VisualColorStyleIndex withAlpha = field.index;
        const VisualColorStyleIndex opaque    = opaqueStyle;
        // What a click opens the editor with: the gradient as drawn, whatever becomes of the
        // caller's, kept in the swatch rather than copied into the handler each frame.
        field.data.original8 = gradient8 ? *gradient8 : Gradient{};
        field.data.limits    = limits;
        field.data.context.assign(app.PendingLabelTextView());

        Element swatch {};
        swatch.id              = swatchID;
        swatch.styleRef        = style;
        swatch.state           = app.guiStateManager.GetCurrentState(swatchID);
        swatch.eventHandler = app.MakeButtonHandler([&context, &app, swatchID, editorIsOpen]()
        {
            auto& ge = context.gradientEditor;
            if (editorIsOpen)
            {
                ge.triggerID = ID::Invalid();
                return;
            }
            const GradientSwatch* drawn = context.gradientSwatches.Find(swatchID);
            if (drawn == nullptr || !drawn->data.drawnSet)
                return;
            ge.triggerID = swatchID;
            if (ge.windowID == ID::Invalid())
                ge.windowID = app.idManager.CreateStaticID();
            ge.workingCopy = drawn->data.drawn;
            ge.originalGradient = drawn->data.drawn;
            ge.originalGradient8 = drawn->data.original8;
            ge.limits = drawn->data.limits;
            ge.context = drawn->data.context;
            ge.selectedStop = 0;
            ge.press.Reset();
            ge.dragOff = false;
        });

        float brightest = 0.0f;
        for (const GradientStop& stop : value.stops)
            brightest = std::max(brightest, Brightest(stop.color));
        const bool hdr = brightest > 1.0f;
        const ElementRef swatchRef = app.RegisterControl(std::move(swatch), std::move(constraints));
        // How bright a gradient brighter than 1 gets, which the bar can't show.
        if (hdr)
        {
            char tip[48];
            std::snprintf(tip, sizeof(tip), "Up to %.1f \xC3\x97 white", double(brightest));
            app.SetTooltip(tip);
        }

        // A band over the bar where the gradient is brighter than 1.
        VisualColorStyleIndex band = VisualColorStyleIndex::Invalid;
        if (hdr)
        {
            const ID bandID = app.idManager.AllocateDynamicID("gradient_hdr_band");
            app.NoteSwatchClaim(bandID);
            auto& bandStyle = context.gradientSwatches.Claim(bandID).index;
            if (redraw || bandStyle == VisualColorStyleIndex::Invalid)
                SetHdrBandStyle(app.styleManager, bandStyle, value);
            band = bandStyle;
        }

        // The gradient's colors opaque in the top half, and in the bottom half as they are over a
        // checkerboard, as a color swatch shows its alpha. The stops are the editor's to show.
        {
            ColorSwatchLook look = SwatchLook(app, context);
            look.radius = float(app.styleManager.Px(2));
            VERIFY(app.elementStorage.AddCustomDraw(swatchRef,
                [look, withAlpha, opaque, band, bandH = app.styleManager.Px(3), bandGap = app.styleManager.Px(2)](CustomDrawContext& ctx)
                {
                    const IntRect outer = ctx.ElementRect();
                    const IntRect inner = ctx.ElementInnerRect();
                    if (inner.w <= 0 || inner.h <= 0) return;
                    const int topH = inner.h / 2;
                    const IntRect top{ .position = inner.position, .size = { inner.w, topH } };
                    const IntRect bottom{ .position = { inner.x, inner.y + topH }, .size = { inner.w, inner.h - topH } };
                    ColorSwatchLook checker = look;
                    checker.checkerSize = std::max(2, bottom.h / 2);   // two rows of squares
                    DrawCheckerboard(ctx, inner, bottom, checker);
                    ctx.RenderQuad(inner, bottom, withAlpha, look.radius);
                    ctx.RenderQuad(inner, top, opaque, look.radius);
                    if (band != VisualColorStyleIndex::Invalid)
                        ctx.RenderQuad(IntRect{ .position = { outer.x, outer.y - bandGap - bandH }, .size = { outer.w, bandH } }, band, float(bandH) * 0.5f);
                }));
        }

        // ---- Editor popup ----
        if (editorIsOpen && ge.windowID != ID::Invalid())
        {
            auto popupPos = LayoutOverride{}.Anchored(swatchID,
                AnchorPlacement::OutsideBottom | AnchorPlacement::InsideLeft,
                {0, int16_t(app.styleManager.Px(4))}, AutoFlipMode::FlipAvoidTarget);

            if (app.BeginWindow(ge.windowID, "Gradient Editor", styles.gradientEditorStyleRef, std::move(popupPos),
                            ElementFlags::WindowCanMove | ElementFlags::WindowNoCaption | ElementFlags::Shadows))
            {
                EmitGradientEditor(app, context, value);
            }
            else
            {
                ge.triggerID = ID::Invalid();
            }
            app.EndWindow();
        }
        return editorIsOpen;
    }

    // ---------------------------------------------------------------------------
    // Gradient editor dialog: presets, the bar with its stops, the selected stop,
    // blend space and actions at the left, a stops table at the right; Cancel / OK.
    // ---------------------------------------------------------------------------

    namespace
    {
        // Built-in presets, as stop colors spread evenly.
        struct GradientPreset { std::string_view name; std::initializer_list<uint32_t> colors; bool fade = false; };
        constexpr uint32_t Rgb(uint32_t hex) { return hex; }
        const GradientPreset kGradientPresets[] = {
            { "Grayscale", { Rgb(0x000000), Rgb(0xFFFFFF) } },
            { "Sky",       { Rgb(0x0B1D51), Rgb(0x3B82F6), Rgb(0xA5F3FC) } },
            { "Heat",      { Rgb(0x1A0B00), Rgb(0xB85C10), Rgb(0xFFD27A), Rgb(0xFFFFFF) } },
            { "Viridis",   { Rgb(0x440154), Rgb(0x3B528B), Rgb(0x21918C), Rgb(0x5EC962), Rgb(0xFDE725) } },
            { "Hue",       { Rgb(0xFF0000), Rgb(0xFFFF00), Rgb(0x00FF00), Rgb(0x00FFFF), Rgb(0x0000FF), Rgb(0xFF00FF), Rgb(0xFF0000) } },
            { "Fade",      { Rgb(0x2D3BFF), Rgb(0x2D3BFF) }, true },
        };

        // Whether `g` is `preset`, whatever space it blends in. An 8-bit gradient keeps its
        // colors in bytes and its stops in 1/65535ths, so each may be that much off.
        bool SameAsPreset(const GradientF& g, const GradientF& preset)
        {
            if (g.stops.size() != preset.stops.size())
                return false;
            constexpr float kColorSlack  = 0.6f / 255.0f;
            constexpr float kOffsetSlack = 1.0f / 65535.0f;
            for (size_t i = 0; i < g.stops.size(); ++i)
            {
                const GradientStop& a = g.stops[i];
                const GradientStop& b = preset.stops[i];
                if (std::abs(a.offset - b.offset) > kOffsetSlack || a.interpolation != b.interpolation
                    || std::abs(a.color.r - b.color.r) > kColorSlack || std::abs(a.color.g - b.color.g) > kColorSlack
                    || std::abs(a.color.b - b.color.b) > kColorSlack || std::abs(a.color.a - b.color.a) > kColorSlack)
                    return false;
            }
            return true;
        }

        GradientF MakePreset(const GradientPreset& preset, ColorSpace space)
        {
            GradientF g;
            g.colorSpace = space;
            const int n = int(preset.colors.size());
            int i = 0;
            for (uint32_t hex : preset.colors)
            {
                const float a = (preset.fade && i == n - 1) ? 0.0f : 1.0f;
                g.AddStop(color4f{ float((hex >> 16) & 0xFF) / 255.0f, float((hex >> 8) & 0xFF) / 255.0f, float(hex & 0xFF) / 255.0f, a },
                          n > 1 ? float(i) / float(n - 1) : 0.0f);
                ++i;
            }
            return g;
        }

        // Keeps the stops sorted by location; returns where the one that was at `index` went.
        int SortStops(GradientF& g, int index)
        {
            const int count = int(g.stops.size());
            if (index < 0 || index >= count) return index;
            const GradientStop tracked = g.stops[size_t(index)];
            std::stable_sort(g.stops.begin(), g.stops.end(),
                             [](const GradientStop& a, const GradientStop& b) { return a.offset < b.offset; });
            for (int i = 0; i < count; i++)
                if (g.stops[size_t(i)] == tracked) return i;
            return index;
        }

        void RemoveStop(GradientF& g, int index)
        {
            if (g.stops.size() <= 2 || index < 0 || index >= int(g.stops.size())) return;
            g.stops.erase(g.stops.begin() + index);
        }

        // A stop's color as hex, or its numbers when it's brighter than 1; with its alpha
        // when it isn't opaque.
        // A stop's color as the table shows it: hex, or its channels when brighter than 1.
        std::string StopColorText(const GradientStop& stop)
        {
            const color4f c = stop.color;
            char buf[64];
            if (c.r > 1.0f || c.g > 1.0f || c.b > 1.0f)
                std::snprintf(buf, sizeof(buf), "%.2f %.2f %.2f", double(c.r), double(c.g), double(c.b));
            else
            {
                const color4f k = Clamp01(c);
                std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", int(std::lround(k.r * 255.0f)), int(std::lround(k.g * 255.0f)), int(std::lround(k.b * 255.0f)));
            }
            return buf;
        }

        // Its alpha in whole percent.
        std::string StopAlphaText(const GradientStop& stop)
        {
            return std::to_string(int(std::lround(std::clamp(stop.color.a, 0.0f, 1.0f) * 100.0f))) + "%";
        }

        std::string Percent(float t)
        {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%.1f%%", double(t) * 100.0);
            return buf;
        }

        constexpr std::string_view kInterpolationNames[] = { "Linear", "Smooth", "Constant" };
    }

    void EmitGradientEditor(GUIApplication& app, Context& context, GradientF& outGradient)
    {
        const Styles& styles = GetStyles(app, context);
        auto& ge = context.gradientEditor;
        auto& g  = ge.workingCopy;
        if (int(g.stops.size()) > ge.limits.maxStops)
        {
            app.ReportMisuse("GUIApplication: a gradient with more stops than its field takes (clamped)");
            g.stops.resize(size_t(ge.limits.maxStops));
        }
        const int stopCount = int(g.stops.size());
        if (ge.selectedStop >= stopCount)
            ge.selectedStop = stopCount > 0 ? stopCount - 1 : 0;

        SetGradientPreviewStyle(app.styleManager, ge.previewGradientStyle, g);
        SetColorStyle(app.styleManager, ge.stopEdgeColor, app.theme.GetColor("--text-1", color4f{ 0.91f, 0.92f, 0.94f, 1.0f }));
        SetColorStyle(app.styleManager, ge.stopOutlineColor, color4f{ 0.0f, 0.0f, 0.0f, 0.5f });
        SetColorStyle(app.styleManager, ge.stopHaloColor, app.theme.GetColor("--accent-soft", color4f{ 0.42f, 0.61f, 1.0f, 0.16f }));

        const ColorSwatchLook look = SwatchLook(app, context);
        const auto requestClose = [&context, &app](GradientEditorState::CloseRequest request) {
            return [&app, request, &context]() { context.gradientEditor.closeRequest = request; };
        };

        // ---- Header ----
        // The header is the dialog's title bar: it drags the window.
        app.BeginTitleBar(app.idManager.AllocateDynamicID("ge_header"), app.theme.dialogHeaderStyleRef, LayoutOverride{}.NoShrink());
        app.Text(app.idManager.AllocateDynamicID("ge_title"), "Gradient", app.theme.dialogTitleStyleRef);
        app.Text(app.idManager.AllocateDynamicID("ge_context"), DialogContext(ge.context, "Gradient"), app.theme.dialogContextStyleRef, LayoutOverride{}.FlexGrow(1));
        app.Button(app.idManager.AllocateDynamicID("ge_close"), app.theme.tabCloseIcon, requestClose(GradientEditorState::CloseRequest::Cancel),
               app.theme.dialogCloseStyleRef);
        app.SetTooltip("Close without changing the gradient");
        app.EndTitleBar();

        // ---- Presets ----
        app.BeginHorizontal(app.idManager.AllocateDynamicID("ge_presets"), styles.gradientEditorPresetsStyleRef, LayoutOverride{}.NoShrink());
        {
            app.Text(app.idManager.AllocateDynamicID("ge_presets_label"), "Presets", styles.gradientEditorSectionLabelStyleRef);
            // A chip draws its gradient over the checkerboard; the one matching the gradient is ringed.
            auto chip = [&](ID id, const GradientF& preset, std::string_view name)
            {
                app.NoteSwatchClaim(id);
                auto& style = context.gradientSwatches.Claim(id).index;
                SetGradientPreviewStyle(app.styleManager, style, preset);
                const bool current = SameAsPreset(g, preset);
                const ElementRef ref = app.RegisterControl(Element{ .id = id,
                    .eventHandler = app.MakeButtonHandler([&context, &app, preset]() {
                        auto& ge = context.gradientEditor;
                        const ColorSpace space = ge.workingCopy.colorSpace;
                        ge.workingCopy = preset;
                        ge.workingCopy.colorSpace = space;
                        if (int(ge.workingCopy.stops.size()) > ge.limits.maxStops)
                            ge.workingCopy.stops.resize(size_t(ge.limits.maxStops));
                        ge.selectedStop = 0;
                    }),
                    .styleRef = styles.gradientEditorPresetStyleRef }, LayoutOverride{});
                app.SetTooltip(name);
                VERIFY(app.elementStorage.AddCustomDraw(ref,
                    [look, style, current, accent = app.theme.accentColor, panel = app.theme.panelColor,
                     radius = float(app.styleManager.Px(4)), gap = app.styleManager.Px(2)](CustomDrawContext& ctx)
                    {
                        const IntRect r = ctx.ElementRect();
                        if (current)
                        {
                            const IntRect ring{ .position = { r.x - 2 * gap, r.y - 2 * gap }, .size = { r.w + 4 * gap, r.h + 4 * gap } };
                            const IntRect gapRect{ .position = { r.x - gap, r.y - gap }, .size = { r.w + 2 * gap, r.h + 2 * gap } };
                            ctx.RenderQuad(ring, accent, radius + float(2 * gap));
                            ctx.RenderQuad(gapRect, panel, radius + float(gap));
                        }
                        ColorSwatchLook chipLook = look;
                        chipLook.radius = radius;
                        DrawCheckerboard(ctx, r, r, chipLook);
                        ctx.RenderQuad(r, style, radius);
                    }));
            };
            const ID builtInRange = app.idManager.AllocateRangedID(uint32_t(std::size(kGradientPresets)), "ge_preset");
            for (uint32_t i = 0; i < uint32_t(std::size(kGradientPresets)); ++i)
                chip(app.idManager.GetSubID(builtInRange, i), MakePreset(kGradientPresets[i], g.colorSpace), kGradientPresets[i].name);
            if (!ge.savedPresets.empty())
            {
                const ID savedRange = app.idManager.AllocateRangedID(uint32_t(ge.savedPresets.size()), "ge_saved_preset");
                for (uint32_t i = 0; i < uint32_t(ge.savedPresets.size()); ++i)
                    chip(app.idManager.GetSubID(savedRange, i), ge.savedPresets[i], "Saved preset");
            }

            Element spacer{ .id = app.idManager.AllocateDynamicID("ge_presets_spacer"), .styleRef = app.theme.emptyHorzStyleRef, .flags = ElementFlags::NoInput };
            app.RegisterElement(std::move(spacer), LayoutOverride{}.FlexGrow(1));
            app.Button(app.idManager.AllocateDynamicID("ge_save_preset"), { app.theme.addIcon, "Save preset" }, [&context, &app]() {
                auto& ge = context.gradientEditor;
                ge.savedPresets.push_back(ge.workingCopy);
            }, app.theme.dialogSmallButtonStyleRef);
            app.SetTooltip("Keep this gradient as a preset");
        }
        app.EndHorizontal();

        // ---- The bar and its stops ----
        {
            const ID barID = app.idManager.AllocateDynamicID("ge_bar");
            const int barH    = app.styleManager.Px(44);
            const int stopBox = app.styleManager.Px(18);
            const int pointer = app.styleManager.Px(6);
            const int inset   = app.styleManager.Px(24);   // the bar's side inset, so the end stops fit
            const int removeDistance = app.styleManager.Px(40);

            Element bar{};
            bar.id       = barID;
            bar.styleRef = styles.gradientEditorBarStyleRef;
            bar.state    = app.guiStateManager.GetCurrentState(barID);
            bar.eventHandler = [&context, &app, barID, barH, stopBox, pointer, inset, removeDistance](ElementEvent&& event) -> bool
            {
                auto& ge = context.gradientEditor;
                auto& g  = ge.workingCopy;
                if (!event.rect) return false;
                const IntRect& r = event.rect->rect;
                const int barW = r.w - 2 * inset;
                if (barW <= 0) return false;
                const int2 c = event.LocalCursor(app.elementStorage);
                const float t = std::clamp(float(c.x - r.x - inset) / float(barW), 0.0f, 1.0f);
                const int top = r.y + (r.h - (barH + pointer + stopBox)) / 2;
                const bool belowBar = c.y >= top + barH;
                const int count = int(g.stops.size());

                auto hitStop = [&]() -> int {
                    if (!belowBar || c.y > top + barH + pointer + stopBox) return -1;
                    for (int i = 0; i < count; i++)
                    {
                        const int sx = r.x + inset + int(std::lround(g.stops[size_t(i)].offset * float(barW)));
                        if (std::abs(c.x - sx) <= stopBox / 2) return i;
                    }
                    return -1;
                };

                switch (event.type)
                {
                    case EventType::MouseDown:
                    {
                        if (!event.state.LeftPressed()) break;
                        app.guiStateManager.Interaction().SetFocusID(barID);
                        const int hit = hitStop();
                        if (hit >= 0)
                        {
                            // Focused above already; the text editor keeps its own focus.
                            ge.press.Press(event, app.elementStorage, app.guiStateManager, { g, ge.selectedStop },
                                           { .atOnce = true, .focus = false });
                            ge.selectedStop  = hit;
                            ge.dragStopIndex = hit;
                            ge.dragGrab      = t - g.stops[size_t(hit)].offset;
                            ge.dragOff       = false;
                            return true;
                        }
                        // A click on the bar adds a stop with the gradient's color there, blending on
                        // as the stop before it did.
                        if (!belowBar && c.y >= top && count < ge.limits.maxStops)
                        {
                            StopInterpolation blend = StopInterpolation::Linear;
                            for (const GradientStop& stop : g.stops)
                                if (stop.offset <= t) blend = stop.interpolation;
                            g.AddStop(g.Sample(t), t, blend);
                            ge.selectedStop = SortStops(g, int(g.stops.size()) - 1);
                            return true;
                        }
                        break;
                    }
                    case EventType::MouseMove:
                        if (ge.dragStopIndex >= 0 && ge.dragStopIndex < count && ge.press.Move(event, 0))
                        {
                            // The cursor in the bar's own units, without the barW clamp's dead zone.
                            const float cursorT = float(c.x - r.x - inset) / float(barW);
                            g.stops[size_t(ge.dragStopIndex)].offset = std::clamp(cursorT - ge.dragGrab, 0.0f, 1.0f);
                            ge.dragStopIndex = ge.selectedStop = SortStops(g, ge.dragStopIndex);
                            ge.dragOff = (c.y > top + barH + pointer + stopBox + removeDistance) && count > 2;
                            return true;
                        }
                        break;
                    case EventType::MouseUp:
                        if (ge.press.Release(event) != PointerDrag::Ended::No)
                        {
                            // Dragged well below the bar: the stop goes.
                            if (ge.dragOff)
                            {
                                RemoveStop(g, ge.dragStopIndex);
                                ge.selectedStop = std::min(ge.dragStopIndex, int(g.stops.size()) - 1);
                            }
                            ge.dragStopIndex = -1;
                            ge.dragOff = false;
                            app.guiStateManager.Interaction().ReleaseCaptureID();
                            return true;
                        }
                        break;
                    case EventType::KeyDown:
                        // Escape during a drag puts the gradient back.
                        if (ge.press.Cancel(event, app.guiStateManager))
                        {
                            g = ge.press.before.gradient;
                            ge.selectedStop  = ge.press.before.selectedStop;
                            ge.dragStopIndex = -1;
                            ge.dragOff       = false;
                            return true;
                        }
                        if (event.state.lastKey == KeyCode::Delete && count > 2)
                        {
                            RemoveStop(g, ge.selectedStop);
                            ge.selectedStop = std::min(ge.selectedStop, int(g.stops.size()) - 1);
                            return true;
                        }
                        break;
                    default: break;
                }
                return false;
            };
            const ElementRef barRef = app.RegisterControl(std::move(bar), LayoutOverride{});

            struct StopDraw { float t; VisualColorStyleIndex color; };
            std::vector<StopDraw> stops;
            for (int i = 0; i < stopCount; i++)
            {
                const ID stopStyleID = app.idManager.AllocateDynamicID("ge_stop_color");
                app.NoteSwatchClaim(stopStyleID);
                auto& stopStyle = context.gradientSwatches.Claim(stopStyleID).index;
                SetColorStyle(app.styleManager, stopStyle, Clamp01(g.stops[size_t(i)].color));
                stops.push_back({ std::clamp(g.stops[size_t(i)].offset, 0.0f, 1.0f), stopStyle });
            }
            const int selected = ge.selectedStop;
            const bool hideSelected = ge.dragOff;
            const TextID badgeText = app.textSystem->RegisterText(app.idManager.AllocateDynamicID("ge_badge_text"),
                Percent(selected < stopCount ? stops[size_t(selected)].t : 0.0f), styles.gradientEditorBadgeStyleRef, ElementState::None);
            const auto badgeSize = app.textSystem->GetTextMeasurement(badgeText);
            VERIFY(app.elementStorage.AddCustomDraw(barRef,
                [look, preview = ge.previewGradientStyle, stops = std::move(stops), selected, hideSelected, badgeText,
                 badgeW = badgeSize.maxWidth, badgeH = badgeSize.minHeight,
                 edgeColor = ge.stopEdgeColor, outline = ge.stopOutlineColor, halo = ge.stopHaloColor,
                 accent = app.theme.accentColor, barH, stopBox, pointer, inset,
                 radius = float(app.styleManager.Px(4)), border = app.styleManager.Px(2), haloW = app.styleManager.Px(3),
                 badgePadX = app.styleManager.Px(6), badgePadY = app.styleManager.Px(1), badgeGap = app.styleManager.Px(2)](CustomDrawContext& ctx)
                {
                    const IntRect r = ctx.ElementRect();
                    const int top = r.y + (r.h - (barH + pointer + stopBox)) / 2;
                    const IntRect barRect{ .position = { r.x + inset, top }, .size = { r.w - 2 * inset, barH } };
                    if (barRect.w <= 0) return;
                    ColorSwatchLook barLook = look;
                    barLook.radius = radius;
                    DrawCheckerboard(ctx, barRect, barRect, barLook);
                    ctx.RenderQuad(barRect, preview, radius);

                    // A stop: a pointer up to the bar and a square of its color, edged; the
                    // selected one in accent with a soft halo and its location under it.
                    auto drawStop = [&](int i) {
                        const bool sel = (i == selected);
                        const int x = barRect.x + int(std::lround(stops[size_t(i)].t * float(barRect.w)));
                        const int y = barRect.y + barRect.h;
                        const VisualColorStyleIndex edge = sel ? accent : edgeColor;
                        ctx.RenderTriangle({ float(x), float(y) }, { float(x + pointer), float(y + pointer) }, { float(x - pointer), float(y + pointer) }, edge);
                        const IntRect box{ .position = { x - stopBox / 2, y + pointer }, .size = { stopBox, stopBox } };
                        const IntRect around{ .position = { box.x - (sel ? haloW : 1), box.y - (sel ? haloW : 1) },
                                              .size = { box.w + 2 * (sel ? haloW : 1), box.h + 2 * (sel ? haloW : 1) } };
                        ctx.RenderQuad(around, sel ? halo : outline, radius + float(sel ? haloW : 1));
                        ctx.RenderQuad(box, edge, radius);
                        const IntRect fill{ .position = { box.x + border, box.y + border }, .size = { box.w - 2 * border, box.h - 2 * border } };
                        ColorSwatchLook stopLook = look;
                        stopLook.radius = radius - float(border);
                        stopLook.checkerSize = fill.w / 2;
                        DrawCheckerboard(ctx, fill, fill, stopLook);
                        ctx.RenderQuad(fill, stops[size_t(i)].color, radius - float(border));
                        if (sel)
                        {
                            const IntRect badge{ .position = { x - badgeW / 2 - badgePadX, box.y + box.h + badgeGap },
                                                 .size = { badgeW + 2 * badgePadX, badgeH + 2 * badgePadY } };
                            ctx.RenderQuad(badge, accent, radius);
                            ctx.RenderText(badgeText, IntRect{ .position = { badge.x + badgePadX, badge.y + badgePadY }, .size = { badgeW, badgeH } });
                        }
                    };
                    const int stopCount = int(stops.size());
                    for (int i = 0; i < stopCount; i++)
                        if (i != selected) drawStop(i);
                    if (selected >= 0 && selected < stopCount && !hideSelected) drawStop(selected);
                }));
        }

        // ---- Below: the selected stop and options at the left, the stops at the right ----
        app.BeginHorizontal(app.idManager.AllocateDynamicID("ge_columns"), styles.gradientEditorColumnsStyleRef, LayoutOverride{}.NoShrink());

        app.BeginVertical(app.idManager.AllocateDynamicID("ge_left"), styles.gradientEditorColumnStyleRef, LayoutOverride{}.FlexGrow(3));   // room for the six blend spaces
        if (ge.selectedStop >= 0 && ge.selectedStop < int(g.stops.size()))
        {
            // "Color stop  2 / 3", previous, next.
            app.BeginHorizontal(app.idManager.AllocateDynamicID("ge_stop_head"), styles.gradientEditorRowStyleRef, LayoutOverride{}.NoShrink());
            app.Text(app.idManager.AllocateDynamicID("ge_stop_title"), "Color stop", styles.gradientEditorHeadingStyleRef);
            char count[32];
            std::snprintf(count, sizeof(count), "%d / %d", ge.selectedStop + 1, int(g.stops.size()));
            app.Text(app.idManager.AllocateDynamicID("ge_stop_count"), count, styles.gradientEditorCountStyleRef, LayoutOverride{}.FlexGrow(1));
            app.Button(app.idManager.AllocateDynamicID("ge_prev"), app.theme.chevronLeftIcon, [&context, &app]() {
                auto& ge = context.gradientEditor;
                ge.selectedStop = std::max(0, ge.selectedStop - 1);
            }, app.theme.dialogIconButtonStyleRef);
            app.SetTooltip("Previous stop");
            app.Button(app.idManager.AllocateDynamicID("ge_next"), app.theme.treeArrowRight, [&context, &app]() {
                auto& ge = context.gradientEditor;
                ge.selectedStop = std::min(int(ge.workingCopy.stops.size()) - 1, ge.selectedStop + 1);
            }, app.theme.dialogIconButtonStyleRef);
            app.SetTooltip("Next stop");
            app.EndHorizontal();

            // Color, then location with duplicate and delete.
            app.BeginHorizontal(app.idManager.AllocateDynamicID("ge_color_row"), styles.gradientEditorRowStyleRef, LayoutOverride{}.NoShrink());
            app.Text(app.idManager.AllocateDynamicID("ge_color_label"), "Color", styles.gradientEditorLabelStyleRef);
            ge.selectedStopColor = g.stops[size_t(ge.selectedStop)].color;
            if (ColorField(app, context, ge.selectedStopColor, ge.limits.hdr, LayoutOverride{}.FlexGrow(1)))
                g.stops[size_t(ge.selectedStop)].color = ge.limits.hdr ? ge.selectedStopColor : Clamp01(ge.selectedStopColor);
            app.EndHorizontal();

            app.BeginHorizontal(app.idManager.AllocateDynamicID("ge_location_row"), styles.gradientEditorRowStyleRef, LayoutOverride{}.NoShrink());
            app.Text(app.idManager.AllocateDynamicID("ge_location_label"), "Location", styles.gradientEditorLabelStyleRef);
            app.BeginFieldBox(app.idManager.AllocateDynamicID("ge_location_box"), styles.gradientEditorLocationStyleRef, LayoutOverride{}.FlexGrow(1));
            float percent = std::round(g.stops[size_t(ge.selectedStop)].offset * 1000.0f) / 10.0f;
            if (app.Field(app.idManager.AllocateDynamicID("ge_location_value"), percent, TextEditBehavior::None, styles.gradientEditorLocationInputStyleRef,
                      NumericFieldConfig<float>{ .stepPerPixel = 0.1, .minVal = 0.0f, .maxVal = 100.0f }, LayoutOverride{}.FlexGrow(1)))
            {
                g.stops[size_t(ge.selectedStop)].offset = std::clamp(percent / 100.0f, 0.0f, 1.0f);
                ge.selectedStop = SortStops(g, ge.selectedStop);
            }
            app.Text(app.idManager.AllocateDynamicID("ge_location_unit"), "%", styles.gradientEditorLocationUnitStyleRef);
            app.EndFieldBox();
            app.Button(app.idManager.AllocateDynamicID("ge_duplicate"), app.theme.duplicateIcon, [&context, &app]() {
                auto& ge = context.gradientEditor;
                auto& g = ge.workingCopy;
                const int count = int(g.stops.size());
                if (count >= ge.limits.maxStops || ge.selectedStop >= count) return;
                // A copy halfway to the next stop (or the previous one at the end).
                const GradientStop stop = g.stops[size_t(ge.selectedStop)];
                const float there = (ge.selectedStop + 1 < count) ? g.stops[size_t(ge.selectedStop + 1)].offset
                                  : (ge.selectedStop > 0 ? g.stops[size_t(ge.selectedStop - 1)].offset : 1.0f);
                g.AddStop(stop.color, (stop.offset + there) * 0.5f, stop.interpolation);
                ge.selectedStop = SortStops(g, int(g.stops.size()) - 1);
            }, app.theme.dialogSquareButtonStyleRef);
            app.SetTooltip("Duplicate the stop");
            app.Button(app.idManager.AllocateDynamicID("ge_delete"), app.theme.deleteIcon, [&context, &app]() {
                auto& ge = context.gradientEditor;
                RemoveStop(ge.workingCopy, ge.selectedStop);
                ge.selectedStop = std::min(ge.selectedStop, int(ge.workingCopy.stops.size()) - 1);
            }, app.theme.dialogDeleteButtonStyleRef);
            app.SetTooltip("Delete the stop");
            app.EndHorizontal();

            // How it blends to the next stop (a GradientF's; the last stop has no next).
            if (ge.limits.perStopInterpolation)
            {
                app.BeginHorizontal(app.idManager.AllocateDynamicID("ge_blend_row"), styles.gradientEditorRowStyleRef, LayoutOverride{}.NoShrink());
                app.Text(app.idManager.AllocateDynamicID("ge_blend_label"), "To next", styles.gradientEditorLabelStyleRef);
                const bool last = ge.selectedStop == int(g.stops.size()) - 1;
                int blend = int(g.stops[size_t(ge.selectedStop)].interpolation);
                if (last) app.BeginDisabled();
                if (app.Dropdown(app.idManager.AllocateDynamicID("ge_blend"), blend, std::span<const std::string_view>(kInterpolationNames),
                             LayoutOverride{}.FlexGrow(1)))
                    g.stops[size_t(ge.selectedStop)].interpolation = StopInterpolation(std::clamp(blend, 0, 2));
                if (last) app.EndDisabled();
                app.SetTooltip(last ? "The last stop has no next stop to blend to" : "How the color goes from this stop to the next");
                app.EndHorizontal();
            }
        }

        Element divider{ .id = app.idManager.AllocateDynamicID("ge_divider"), .styleRef = styles.gradientEditorDividerStyleRef, .flags = ElementFlags::NoInput };
        app.RegisterElement(std::move(divider), LayoutOverride{});

        // Blend space.
        app.BeginHorizontal(app.idManager.AllocateDynamicID("ge_space_row"), styles.gradientEditorRowStyleRef, LayoutOverride{}.NoShrink());
        app.Text(app.idManager.AllocateDynamicID("ge_space_label"), "Blend space", styles.gradientEditorLabelStyleRef);
        {
            struct SpaceTab { ColorSpace space; std::string_view label; };
            constexpr SpaceTab tabs[] = {
                { ColorSpace::sRGB, "sRGB" }, { ColorSpace::LinearRGB, "Linear" }, { ColorSpace::HSL, "HSL" },
                { ColorSpace::HSV, "HSV" }, { ColorSpace::Lab, "Lab" }, { ColorSpace::Oklab, "Oklab" },
            };
            app.BeginButtonGroup(LayoutOverride{}.NoGrow().NoShrink());
            for (const SpaceTab& tab : tabs)
            {
                const bool active = (g.colorSpace == tab.space);
                if (active) app.guiStateManager.Construction().PushSelected();
                const ColorSpace target = tab.space;
                app.Button(tab.label, [&app, target, &context]() { context.gradientEditor.workingCopy.colorSpace = target; });
                if (active) app.guiStateManager.Construction().PopSelected();
            }
            app.EndButtonGroup();
        }
        app.EndHorizontal();

        // Reverse, distribute evenly.
        app.BeginHorizontal(app.idManager.AllocateDynamicID("ge_actions"), styles.gradientEditorActionsStyleRef, LayoutOverride{}.NoShrink());
        app.Button(app.idManager.AllocateDynamicID("ge_reverse"), { app.theme.reverseIcon, "Reverse" }, [&context, &app]() {
            auto& ge = context.gradientEditor;
            auto& g = ge.workingCopy;
            const int count = int(g.stops.size());
            // Each stretch keeps its blend: it's now the other stop's to give.
            std::vector<StopInterpolation> blends;
            for (const GradientStop& stop : g.stops)
                blends.push_back(stop.interpolation);
            for (GradientStop& stop : g.stops)
                stop.offset = 1.0f - stop.offset;
            std::reverse(g.stops.begin(), g.stops.end());
            for (int i = 0; i < count; i++)
                g.stops[size_t(i)].interpolation = i + 1 < count ? blends[size_t(count - 2 - i)] : StopInterpolation::Linear;
            ge.selectedStop = count - 1 - ge.selectedStop;
        }, app.theme.dialogSmallButtonStyleRef);
        app.Button(app.idManager.AllocateDynamicID("ge_distribute"), { app.theme.distributeIcon, "Distribute evenly" }, [&context, &app]() {
            auto& g = context.gradientEditor.workingCopy;
            const int count = int(g.stops.size());
            for (int i = 0; i < count; i++)
                g.stops[size_t(i)].offset = count > 1 ? float(i) / float(count - 1) : 0.0f;
        }, app.theme.dialogSmallButtonStyleRef);
        app.EndHorizontal();
        app.EndVertical();   // left

        // The stops table: swatch and color, alpha, (each stop's blend to the next,) location;
        // a click selects.
        const bool blendColumn = ge.limits.perStopInterpolation;
        app.BeginVertical(app.idManager.AllocateDynamicID("ge_table"), styles.gradientEditorTableStyleRef, LayoutOverride{}.FlexGrow(2));
        {
            app.BeginHorizontal(app.idManager.AllocateDynamicID("ge_table_head"), styles.gradientEditorTableHeadStyleRef, LayoutOverride{}.NoShrink());
            Element blank{ .id = app.idManager.AllocateDynamicID("ge_th_swatch"), .styleRef = styles.gradientEditorSwatchCellStyleRef, .flags = ElementFlags::NoInput };
            app.RegisterElement(std::move(blank), LayoutOverride{});
            app.Text(app.idManager.AllocateDynamicID("ge_th_color"), "Color", styles.gradientEditorHeadCellStyleRef, LayoutOverride{}.FlexGrow(1));
            app.Text(app.idManager.AllocateDynamicID("ge_th_alpha"), "Alpha", styles.gradientEditorHeadLocationStyleRef);
            if (blendColumn)
                app.Text(app.idManager.AllocateDynamicID("ge_th_blend"), "Blend", styles.gradientEditorTypeCellStyleRef);
            app.Text(app.idManager.AllocateDynamicID("ge_th_location"), "Location", styles.gradientEditorHeadLocationStyleRef);
            app.EndHorizontal();

            const int rows = int(g.stops.size());
            const ID rowRange = app.idManager.AllocateRangedID(uint32_t(std::max<int>(1, rows)), "ge_table_row");
            for (int i = 0; i < rows; i++)
            {
                const ID rowID = app.idManager.GetSubID(rowRange, uint32_t(i));
                const bool sel = (i == ge.selectedStop);
                if (sel) app.guiStateManager.Construction().PushSelected();
                app.RegisterElement(Element{ .id = rowID,
                    .eventHandler = app.MakeButtonHandler([&app, i, &context]() { context.gradientEditor.selectedStop = i; }),
                    .styleRef = styles.gradientEditorTableRowStyleRef, .state = app.guiStateManager.GetCurrentState(rowID) },
                    LayoutOverride{}.NoShrink());
                VERIFY(app.elementStorage.BeginChildren());
                const ID swID = app.idManager.AllocateDynamicID("ge_td_swatch");
                app.NoteSwatchClaim(swID);
                auto& swStyle = context.gradientSwatches.Claim(swID).index;
                SetColorStyle(app.styleManager, swStyle, Clamp01(g.stops[size_t(i)].color));
                Element sw{ .id = swID, .styleRef = styles.gradientEditorSwatchCellStyleRef, .flags = ElementFlags::NoInput };
                const ElementRef swRef = app.RegisterElement(std::move(sw), LayoutOverride{});
                VERIFY(app.elementStorage.AddCustomDraw(swRef, [look, swStyle, radius = float(app.styleManager.Px(3))](CustomDrawContext& ctx) {
                    const IntRect r = ctx.ElementInnerRect();
                    ColorSwatchLook l = look;
                    l.radius = radius;
                    l.checkerSize = r.h / 2;
                    DrawCheckerboard(ctx, r, r, l);
                    ctx.RenderQuad(r, swStyle, radius);
                }));
                app.Text(app.idManager.AllocateDynamicID("ge_td_color"), StopColorText(g.stops[size_t(i)]), styles.gradientEditorValueCellStyleRef, LayoutOverride{}.FlexGrow(1));
                app.Text(app.idManager.AllocateDynamicID("ge_td_alpha"), StopAlphaText(g.stops[size_t(i)]), styles.gradientEditorLocationCellStyleRef);
                // How it goes on to the next stop; the last goes on to none.
                if (blendColumn)
                    app.Text(app.idManager.AllocateDynamicID("ge_td_blend"), i + 1 < rows
                         ? kInterpolationNames[std::min<size_t>(size_t(g.stops[size_t(i)].interpolation), std::size(kInterpolationNames) - 1)]
                         : std::string_view{}, styles.gradientEditorTypeCellStyleRef);
                app.Text(app.idManager.AllocateDynamicID("ge_td_location"), Percent(g.stops[size_t(i)].offset), styles.gradientEditorLocationCellStyleRef);
                VERIFY(app.elementStorage.EndChildren());
                if (sel) app.guiStateManager.Construction().PopSelected();
            }
        }
        app.EndVertical();
        app.EndHorizontal();   // columns

        // ---- Footer ----
        app.BeginHorizontal(app.idManager.AllocateDynamicID("ge_footer"), app.theme.dialogFooterStyleRef, LayoutOverride{}.NoShrink());
        {
            Element footerSpacer{ .id = app.idManager.AllocateDynamicID("ge_footer_spacer"), .styleRef = app.theme.emptyHorzStyleRef, .flags = ElementFlags::NoInput };
            app.RegisterElement(std::move(footerSpacer), LayoutOverride{}.FlexGrow(1));
            app.Button(app.idManager.AllocateDynamicID("ge_cancel"), "Cancel", requestClose(GradientEditorState::CloseRequest::Cancel),
                   app.theme.dialogButtonStyleRef);
            app.Button(app.idManager.AllocateDynamicID("ge_ok"), "OK", requestClose(GradientEditorState::CloseRequest::Ok),
                   app.theme.dialogPrimaryButtonStyleRef);
        }
        app.EndHorizontal();

        outGradient = g;
    }
}
