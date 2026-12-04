#include <gui_color/gui_color.h>
#include <gui_color/controls_color_internal.h>   // SetColorStyle (shared with controls_gradient.cpp)
#include <gui_core/style/gui_color_conversions.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace
{

    std::string ColorToHex(float r, float g, float b)
    {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "#%02X%02X%02X",
            std::clamp(int(r * 255.0f + 0.5f), 0, 255),
            std::clamp(int(g * 255.0f + 0.5f), 0, 255),
            std::clamp(int(b * 255.0f + 0.5f), 0, 255));
        return buf;
    }

    bool HexToColor(const std::string& hex, float& r, float& g, float& b)
    {
        const char* s = hex.c_str();
        if (*s == '#') s++;
        if (std::strlen(s) != 6) return false;
        auto hexDigit = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        int digits[6];
        for (int i = 0; i < 6; i++) {
            digits[i] = hexDigit(s[i]);
            if (digits[i] < 0) return false;
        }
        r = (digits[0] * 16 + digits[1]) / 255.0f;
        g = (digits[2] * 16 + digits[3]) / 255.0f;
        b = (digits[4] * 16 + digits[5]) / 255.0f;
        return true;
    }


    // Create a horizontal linear gradient ColorStyle from two endpoint colors.
    void SetGradientStyle2(tachyon::StyleManager& sm, tachyon::VisualColorStyleIndex& idx,
                           tachyon::color4f c0, tachyon::color4f c1)
    {
        tachyon::ColorStyle cs = tachyon::ColorStyle::Create(c0, c1, tachyon::ColorType::LinearGradient);
        // Rotate 90 degrees so gradient goes left->right instead of top->bottom
        cs.SetTransformation(tachyon::float3(0, 1, 0), tachyon::float3(1, 0, 0));
        if (idx == tachyon::VisualColorStyleIndex::Invalid)
            idx = sm.CreateColorStyle(cs);
        else
            sm.UpdateColorStyle(idx, cs);
    }

    // Create a horizontal multi-stop gradient for the hue slider.
    void SetHueGradientStyleHorizontal(tachyon::StyleManager& sm, tachyon::VisualColorStyleIndex& idx)
    {
        tachyon::Gradient g;
        g.type = tachyon::GradientType::Linear;
        constexpr float hues[] = { 0.0f, 1.0f/6, 2.0f/6, 3.0f/6, 4.0f/6, 5.0f/6, 1.0f };
        for (int i = 0; i < 7; i++)
        {
            auto [r, gb, b] = tachyon::ColorConvert::HSVtoRGB(hues[i], 1.0f, 1.0f);
            g.AddStop(tachyon::color4f{r, gb, b, 1.0f}, hues[i]);
        }
        tachyon::ColorStyle cs = tachyon::ColorStyle::Create(g, tachyon::ColorType::LinearGradient);
        cs.SetTransformation(tachyon::float3(0, 1, 0), tachyon::float3(1, 0, 0)); // horizontal
        if (idx == tachyon::VisualColorStyleIndex::Invalid)
            idx = sm.CreateColorStyle(cs);
        else
            sm.UpdateColorStyle(idx, cs);
    }

    // Create a 4-corner InterpolatedBox color style.
    void SetQuadColorStyle(tachyon::StyleManager& sm, tachyon::VisualColorStyleIndex& idx,
                           tachyon::color4f c0, tachyon::color4f c1, tachyon::color4f c2, tachyon::color4f c3)
    {
        tachyon::ColorStyle cs = tachyon::ColorStyle::Create(c0, c1, c2, c3, tachyon::ColorType::InterpolatedBox);
        if (idx == tachyon::VisualColorStyleIndex::Invalid)
            idx = sm.CreateColorStyle(cs);
        else
            sm.UpdateColorStyle(idx, cs);
    }


    // Create a horizontal multi-stop gradient by sampling a lambda at N points.
    template <typename Fn>
    void SetSampledGradient(tachyon::StyleManager& sm, tachyon::VisualColorStyleIndex& idx,
                            Fn&& sampleFn, int numStops = 8)
    {
        tachyon::Gradient g;
        g.type = tachyon::GradientType::Linear;
        for (int i = 0; i < numStops; i++)
        {
            float t = float(i) / float(numStops - 1);
            g.AddStop(sampleFn(t), t);
        }
        tachyon::ColorStyle cs = tachyon::ColorStyle::Create(g, tachyon::ColorType::LinearGradient);
        cs.SetTransformation(tachyon::float3(0, 1, 0), tachyon::float3(1, 0, 0)); // horizontal
        if (idx == tachyon::VisualColorStyleIndex::Invalid)
            idx = sm.CreateColorStyle(cs);
        else
            sm.UpdateColorStyle(idx, cs);
    }
}


namespace tachyon::color
{

    // ---------------------------------------------------------------------------
    // Color picker dialog: emitted while ColorPickerSubsystem's triggerID is open.
    //   left:  saturation/value square, hue strip, alpha strip
    //   right: new/original preview, color space + range, channel sliders, hex, HDR
    //   below: swatches and recent colors; footer with Cancel / OK
    // ---------------------------------------------------------------------------

    namespace
    {
        constexpr float kPi = 3.14159265f;

        // Hue position [0,1] -> color, for the hue strip of each space.
        color4f SpaceHueColor(ColorSpace space, float hue)
        {
            switch (space)
            {
                case ColorSpace::Lab:
                {
                    const float angle = hue * 2.0f * kPi;
                    auto [r, g, b] = ColorConvert::LabToRGB(65.0f, 80.0f * std::cos(angle), 80.0f * std::sin(angle));
                    return { r, g, b, 1.0f };
                }
                case ColorSpace::Oklab:
                {
                    const float angle = hue * 2.0f * kPi;
                    auto [r, g, b] = ColorConvert::OklabToRGB(0.7f, 0.2f * std::cos(angle), 0.2f * std::sin(angle));
                    return { r, g, b, 1.0f };
                }
                default:
                {
                    auto [r, g, b] = ColorConvert::HSVtoRGB(hue, 1.0f, 1.0f);
                    return { r, g, b, 1.0f };
                }
            }
        }

        // A gradient sampled at N points (at most Gradient::kMaxStops), evenly over [0, 1].
        template <typename Fn>
        Gradient SampledGradient(Fn&& sampleFn, int numStops)
        {
            Gradient g;
            g.type = GradientType::Linear;
            for (int i = 0; i < numStops; i++)
            {
                const float t = float(i) / float(numStops - 1);
                g.AddStop(sampleFn(t), t);
            }
            return g;
        }

        // A top-to-bottom gradient.
        void SetVerticalGradient(StyleManager& sm, VisualColorStyleIndex& idx, const Gradient& g)
        {
            const ColorStyle cs = ColorStyle::Create(g, ColorType::LinearGradient);
            if (idx == VisualColorStyleIndex::Invalid) idx = sm.CreateColorStyle(cs);
            else                                       sm.UpdateColorStyle(idx, cs);
        }
        template <typename Fn>
        void SetVerticalGradient(StyleManager& sm, VisualColorStyleIndex& idx, Fn&& sampleFn, int numStops)
        {
            SetVerticalGradient(sm, idx, SampledGradient(std::forward<Fn>(sampleFn), numStops));
        }

        // Under this a color has no hue to speak of (a grey): the space's own is kept instead.
        constexpr float kHuelessChroma = 1e-4f;

        // Rebuilds h/s/v from a hue position on the strip, keeping the space's other axes.
        void ApplyStripHue(ColorSpace space, float hue01, float& h, float& s, float& v, float& spaceHue)
        {
            spaceHue = std::clamp(hue01, 0.0f, 1.0f);   // for a grey, the hue it gets once it has color
            switch (space)
            {
                default:
                    h = std::clamp(hue01, 0.0f, 1.0f);
                    break;
                case ColorSpace::HSL:
                {
                    auto [cr, cg, cb] = ColorConvert::HSVtoRGB(h, s, v);
                    float oldH, oldS, oldL;
                    ColorConvert::RGBtoHSL(cr, cg, cb, oldH, oldS, oldL);
                    auto [nr, ng, nb] = ColorConvert::HSLtoRGB(hue01, oldS, oldL);
                    ColorConvert::RGBtoHSV(nr, ng, nb, h, s, v);
                    break;
                }
                case ColorSpace::Lab:
                case ColorSpace::Oklab:
                {
                    auto [cr, cg, cb] = ColorConvert::HSVtoRGB(h, s, v);
                    float L, a, b;
                    if (space == ColorSpace::Lab) ColorConvert::RGBtoLab(cr, cg, cb, L, a, b);
                    else                          ColorConvert::RGBtoOklab(cr, cg, cb, L, a, b);
                    const float chroma = std::sqrt(a * a + b * b);
                    const float angle  = hue01 * 2.0f * kPi;
                    auto [nr, ng, nb] = (space == ColorSpace::Lab)
                        ? ColorConvert::LabToRGB(L, chroma * std::cos(angle), chroma * std::sin(angle))
                        : ColorConvert::OklabToRGB(L, chroma * std::cos(angle), chroma * std::sin(angle));
                    ColorConvert::RGBtoHSV(nr, ng, nb, h, s, v);
                    break;
                }
            }
        }

        // Rebuilds h/s/v from a point on the square (sx right, sy down), keeping the hue.
        void ApplySquare(ColorSpace space, float sx, float sy, float& h, float& s, float& v, float spaceHue)
        {
            sx = std::clamp(sx, 0.0f, 1.0f);
            sy = std::clamp(sy, 0.0f, 1.0f);
            switch (space)
            {
                default:
                    s = sx;
                    v = 1.0f - sy;
                    break;
                case ColorSpace::HSL:
                {
                    auto [cr, cg, cb] = ColorConvert::HSVtoRGB(h, s, v);
                    float oldH, oldS, oldL;
                    ColorConvert::RGBtoHSL(cr, cg, cb, oldH, oldS, oldL);
                    if (oldS < kHuelessChroma)
                        oldH = spaceHue;
                    auto [nr, ng, nb] = ColorConvert::HSLtoRGB(oldH, sx, 1.0f - sy);
                    ColorConvert::RGBtoHSV(nr, ng, nb, h, s, v);
                    break;
                }
                case ColorSpace::Lab:
                case ColorSpace::Oklab:
                {
                    auto [cr, cg, cb] = ColorConvert::HSVtoRGB(h, s, v);
                    float L, a, b;
                    if (space == ColorSpace::Lab) ColorConvert::RGBtoLab(cr, cg, cb, L, a, b);
                    else                          ColorConvert::RGBtoOklab(cr, cg, cb, L, a, b);
                    const float angle = std::sqrt(a * a + b * b) < kHuelessChroma ? spaceHue * 2.0f * kPi : std::atan2(b, a);
                    auto [nr, ng, nb] = (space == ColorSpace::Lab)
                        ? ColorConvert::LabToRGB((1.0f - sy) * 100.0f, sx * 128.0f * std::cos(angle), sx * 128.0f * std::sin(angle))
                        : ColorConvert::OklabToRGB(1.0f - sy, sx * 0.4f * std::cos(angle), sx * 0.4f * std::sin(angle));
                    ColorConvert::RGBtoHSV(nr, ng, nb, h, s, v);
                    break;
                }
            }
        }

        // A cursor ring with a thin dark outline, as on the square.
        void DrawRing(const CustomDrawContext& ctx, int2 center, float radius, float width,
                      VisualColorStyleIndex ring, VisualColorStyleIndex outline, float outlineWidth)
        {
            ctx.RenderCircle(center, radius + width * 0.5f + outlineWidth * 0.5f, LineStyle{ .colorStyleIndex = outline, .lineWidth = outlineWidth });
            ctx.RenderCircle(center, radius, LineStyle{ .colorStyleIndex = ring, .lineWidth = width });
        }

    }

    Gradient HueStripGradient(ColorSpace space)
    {
        return SampledGradient([space](float t) { return SpaceHueColor(space, t); }, Gradient::kMaxStops);
    }

    void EmitColorPicker(GUIApplication& app, Context& context, color4f& outColor, bool allowHDR)
    {
        const Styles& styles = GetStyles(app, context);
        auto& cp = context.picker;

        // ---- Resolve slider edits from last frame's input first ----
        // Channel handlers edit cp.comp[]; convert back to HSV before rebuilding the styles.
        if (cp.slidersInitialized
            && (cp.comp[0] != cp.snapComp[0] || cp.comp[1] != cp.snapComp[1] || cp.comp[2] != cp.snapComp[2]))
        {
            switch (cp.activeSpace)
            {
                case ColorSpace::HSV:
                    cp.h = std::clamp(cp.comp[0], 0.f, 1.f);
                    cp.s = std::clamp(cp.comp[1], 0.f, 1.f);
                    cp.v = std::clamp(cp.comp[2], 0.f, 1.f);
                    break;
                case ColorSpace::HSL:
                {
                    cp.spaceHue = std::clamp(cp.comp[0], 0.f, 1.f);
                    auto [r, g, b] = ColorConvert::HSLtoRGB(cp.spaceHue, std::clamp(cp.comp[1], 0.f, 1.f), std::clamp(cp.comp[2], 0.f, 1.f));
                    ColorConvert::RGBtoHSV(r, g, b, cp.h, cp.s, cp.v);
                    break;
                }
                case ColorSpace::sRGB:
                    ColorConvert::RGBtoHSV(std::clamp(cp.comp[0], 0.f, 1.f), std::clamp(cp.comp[1], 0.f, 1.f), std::clamp(cp.comp[2], 0.f, 1.f),
                                           cp.h, cp.s, cp.v);
                    break;
                case ColorSpace::LinearRGB:
                    ColorConvert::RGBtoHSV(ColorConvert::LinearToSRGB(std::clamp(cp.comp[0], 0.f, 1.f)),
                                           ColorConvert::LinearToSRGB(std::clamp(cp.comp[1], 0.f, 1.f)),
                                           ColorConvert::LinearToSRGB(std::clamp(cp.comp[2], 0.f, 1.f)), cp.h, cp.s, cp.v);
                    break;
                case ColorSpace::Lab:
                {
                    auto [r, g, b] = ColorConvert::LabToRGB(cp.comp[0], cp.comp[1], cp.comp[2]);
                    ColorConvert::RGBtoHSV(r, g, b, cp.h, cp.s, cp.v);
                    break;
                }
                case ColorSpace::Oklab:
                {
                    auto [r, g, b] = ColorConvert::OklabToRGB(cp.comp[0], cp.comp[1], cp.comp[2]);
                    ColorConvert::RGBtoHSV(r, g, b, cp.h, cp.s, cp.v);
                    break;
                }
            }
        }

        // ---- The square's axes and the strip's hue in the active space ----
        //   stripHue [0,1] top to bottom; squareX [0,1] left to right; squareY [0,1] bottom to top.
        auto [curR, curG, curB] = ColorConvert::HSVtoRGB(cp.h, cp.s, cp.v);
        float stripHue = cp.h, squareX = cp.s, squareY = cp.v;
        switch (cp.activeSpace)
        {
            default: break;
            case ColorSpace::HSL:
            {
                float hh, ss, ll;
                ColorConvert::RGBtoHSL(curR, curG, curB, hh, ss, ll);
                if (ss < kHuelessChroma) hh = cp.spaceHue; else cp.spaceHue = hh;
                stripHue = hh; squareX = ss; squareY = ll;
                break;
            }
            case ColorSpace::Lab:
            case ColorSpace::Oklab:
            {
                float L, a, b;
                if (cp.activeSpace == ColorSpace::Lab) ColorConvert::RGBtoLab(curR, curG, curB, L, a, b);
                else                                   ColorConvert::RGBtoOklab(curR, curG, curB, L, a, b);
                const float chroma = std::sqrt(a * a + b * b);
                stripHue = std::atan2(b, a) / (2.0f * kPi);
                if (stripHue < 0) stripHue += 1.0f;
                if (chroma < kHuelessChroma) stripHue = cp.spaceHue; else cp.spaceHue = stripHue;
                squareX = std::clamp(chroma / (cp.activeSpace == ColorSpace::Lab ? 128.0f : 0.4f), 0.0f, 1.0f);
                squareY = std::clamp(cp.activeSpace == ColorSpace::Lab ? L / 100.0f : L, 0.0f, 1.0f);
                break;
            }
        }

        // ---- Color styles: square corners, strips, preview, cursors ----
        {
            auto corner = [&](float sx, float sy) -> color4f {
                switch (cp.activeSpace)
                {
                    case ColorSpace::HSL:
                    {
                        auto [r, g, b] = ColorConvert::HSLtoRGB(stripHue, sx, 1.0f - sy);
                        return { r, g, b, 1.0f };
                    }
                    case ColorSpace::Lab:
                    {
                        const float angle = stripHue * 2.0f * kPi;
                        auto [r, g, b] = ColorConvert::LabToRGB((1.0f - sy) * 100.0f, sx * 128.0f * std::cos(angle), sx * 128.0f * std::sin(angle));
                        return { r, g, b, 1.0f };
                    }
                    case ColorSpace::Oklab:
                    {
                        const float angle = stripHue * 2.0f * kPi;
                        auto [r, g, b] = ColorConvert::OklabToRGB(1.0f - sy, sx * 0.4f * std::cos(angle), sx * 0.4f * std::sin(angle));
                        return { r, g, b, 1.0f };
                    }
                    default:
                    {
                        auto [r, g, b] = ColorConvert::HSVtoRGB(stripHue, sx, 1.0f - sy);
                        return { r, g, b, 1.0f };
                    }
                }
            };
            SetQuadColorStyle(app.styleManager, cp.svQuadColor, corner(0, 0), corner(1, 0), corner(1, 1), corner(0, 1));
        }
        const ColorSpace space = cp.activeSpace;
        SetVerticalGradient(app.styleManager, cp.hueStrip, HueStripGradient(space));
        SetVerticalGradient(app.styleManager, cp.alphaStrip, [&](float t) { return color4f{ curR, curG, curB, 1.0f - t }; }, 2);
        SetColorStyle(app.styleManager, cp.hueColor, SpaceHueColor(space, stripHue));
        SetColorStyle(app.styleManager, cp.whiteColor, { 1.0f, 1.0f, 1.0f, 1.0f });
        SetColorStyle(app.styleManager, cp.outlineColor, { 0.0f, 0.0f, 0.0f, 0.5f });
        SetColorStyle(app.styleManager, cp.newColor, { curR, curG, curB, cp.a });
        SetColorStyle(app.styleManager, cp.originalStyle, { std::clamp(cp.originalColor.r, 0.f, 1.f), std::clamp(cp.originalColor.g, 0.f, 1.f),
                                                        std::clamp(cp.originalColor.b, 0.f, 1.f), cp.originalColor.a });

        const ColorSwatchLook look = SwatchLook(app, context);
        const auto requestClose = [&context, &app](ColorPickerState::CloseRequest request) {
            return [&app, request, &context]() { context.picker.closeRequest = request; };
        };

        // ---- Header: title and close ----
        // The header is the dialog's title bar: it drags the window.
        app.BeginTitleBar(app.idManager.AllocateDynamicID("cp_header"), app.theme.dialogHeaderStyleRef, LayoutOverride{}.NoShrink());
        app.Text(app.idManager.AllocateDynamicID("cp_title"), "Color", app.theme.dialogTitleStyleRef);
        app.Text(app.idManager.AllocateDynamicID("cp_context"), DialogContext(cp.context, "Color"), app.theme.dialogContextStyleRef, LayoutOverride{}.FlexGrow(1));
        app.Button(app.idManager.AllocateDynamicID("cp_close"), app.theme.tabCloseIcon, requestClose(ColorPickerState::CloseRequest::Cancel),
               app.theme.dialogCloseStyleRef);
        app.SetTooltip("Close without changing the color");
        app.EndTitleBar();

        app.BeginHorizontal(app.idManager.AllocateDynamicID("cp_body"), styles.colorPickerBodyStyleRef, LayoutOverride{}.NoShrink());

        // ---- Left: the square and the strips ----
        app.BeginHorizontal(app.idManager.AllocateDynamicID("cp_planes"), styles.colorPickerPlanesStyleRef, LayoutOverride{}.NoShrink());
        {
            // One handler for the three: a press picks the target, the drag follows it and
            // Escape puts the color back. With the focus, the arrows move the point (1%, with
            // Shift 10%), Page Up / Down a strip's by 10% and Home / End to its ends. `at` is
            // where the point is now, as fractions of the width and height.
            auto planeHandler = [&context, &app](ColorPickerState::DragTarget target, ID id, float2 at) {
                return [&context, &app, target, id, at](ElementEvent&& event) -> bool {
                    auto& cp = context.picker;
                    auto applyAt = [&](float fx, float fy) {
                        fy = std::clamp(fy, 0.0f, 1.0f);
                        switch (target)
                        {
                            case ColorPickerState::DragTarget::Square: ApplySquare(cp.activeSpace, std::clamp(fx, 0.0f, 1.0f), fy, cp.h, cp.s, cp.v, cp.spaceHue); break;
                            case ColorPickerState::DragTarget::Hue:    ApplyStripHue(cp.activeSpace, fy, cp.h, cp.s, cp.v, cp.spaceHue);  break;
                            case ColorPickerState::DragTarget::Alpha:  cp.a = 1.0f - fy; break;
                            default: break;
                        }
                    };
                    auto apply = [&]() {
                        if (!event.rect || event.rect->rect.w <= 0 || event.rect->rect.h <= 0) return;
                        const IntRect& r = event.rect->rect;
                        const int2 c = event.LocalCursor(app.elementStorage);
                        applyAt(float(c.x - r.x) / float(r.w), float(c.y - r.y) / float(r.h));
                    };
                    switch (event.type)
                    {
                        case EventType::MouseDown:
                            if (!cp.press.Press(event, app.elementStorage, app.guiStateManager, { cp.h, cp.s, cp.v, cp.a },
                                                { .atOnce = true, .focusID = id })) break;
                            apply();
                            return true;
                        case EventType::KeyDown:
                        {
                            if (cp.press.Cancel(event, app.guiStateManager))
                            {
                                const ColorPickerState::HSVA& before = cp.press.before;
                                cp.h = before.h; cp.s = before.s; cp.v = before.v; cp.a = before.a;
                                return true;
                            }
                            if (app.guiStateManager.Interaction().GetFocusedID() != id || cp.press.IsHeld())
                                break;
                            const bool  square = target == ColorPickerState::DragTarget::Square;
                            const float step   = (event.state.modifiers & KeyModifier::Shift) != KeyModifier::None ? 0.1f : 0.01f;
                            float2 to = at;
                            switch (event.state.lastKey)
                            {
                                case KeyCode::Left:     if (!square) return false; to.x -= step; break;
                                case KeyCode::Right:    if (!square) return false; to.x += step; break;
                                case KeyCode::Up:       to.y -= step; break;
                                case KeyCode::Down:     to.y += step; break;
                                case KeyCode::PageUp:   to.y -= 0.1f; break;
                                case KeyCode::PageDown: to.y += 0.1f; break;
                                case KeyCode::Home:     to.y = 0.0f;  break;
                                case KeyCode::End:      to.y = 1.0f;  break;
                                default: return false;
                            }
                            applyAt(to.x, to.y);
                            return true;
                        }
                        case EventType::MouseMove:
                            if (!cp.press.Move(event, 0)) break;
                            apply();
                            return true;
                        case EventType::MouseUp:
                            if (cp.press.Release(event) == PointerDrag::Ended::No) break;
                            app.guiStateManager.Interaction().ReleaseCaptureID();
                            return true;
                        default: break;
                    }
                    return false;
                };
            };

            // Saturation/value (per space) square with its cursor ring.
            const ID squareID = app.idManager.AllocateDynamicID("cp_square");
            const ElementRef squareRef = app.RegisterControl(Element{ .id = squareID,
                .eventHandler = planeHandler(ColorPickerState::DragTarget::Square, squareID, float2{ squareX, 1.0f - squareY }),
                .styleRef = styles.colorPickerSquareStyleRef },
                LayoutOverride{});
            VERIFY(app.elementStorage.AddCustomDraw(squareRef,
                [&app, quad = cp.svQuadColor, white = cp.whiteColor, outline = cp.outlineColor, squareX, squareY,
                 radius = float(app.styleManager.Px(6)), ring = float(app.styleManager.Px(6)), width = float(app.styleManager.Px(2)), edge = float(app.styleManager.Px(1))]
                (CustomDrawContext& ctx)
                {
                    const IntRect r = ctx.ElementRect();
                    ctx.RenderQuad(r, quad, radius);
                    const int2 at{ r.x + int(std::lround(squareX * float(r.w))), r.y + int(std::lround((1.0f - squareY) * float(r.h))) };
                    DrawRing(ctx, at, ring, width, white, outline, edge);
                }));

            // The hue and alpha strips, each with a bar handle.
            auto strip = [&](const char* name, ColorPickerState::DragTarget target, VisualColorStyleIndex fill, bool checker,
                             float position, VisualColorStyleIndex handleFill)
            {
                const ID stripID = app.idManager.AllocateDynamicID(name);
                const ElementRef stripRef = app.RegisterControl(Element{ .id = stripID,
                    .eventHandler = planeHandler(target, stripID, float2{ 0.5f, position }), .styleRef = styles.colorPickerStripStyleRef },
                    LayoutOverride{});
                VERIFY(app.elementStorage.AddCustomDraw(stripRef,
                    [fill, checker, position, handleFill, look, white = cp.whiteColor, outline = cp.outlineColor,
                     radius = float(app.styleManager.Px(4)), overhang = app.styleManager.Px(3), handleH = app.styleManager.Px(6),
                     border = app.styleManager.Px(2), edge = app.styleManager.Px(1)](CustomDrawContext& ctx)
                    {
                        const IntRect r = ctx.ElementRect();
                        if (checker)
                        {
                            ColorSwatchLook strip = look;
                            strip.radius = radius;
                            DrawCheckerboard(ctx, r, r, strip);
                        }
                        ctx.RenderQuad(r, fill, radius);
                        // The handle: a white-edged bar across the strip, outlined in dark.
                        const int y = r.y + int(std::lround(position * float(r.h)));
                        const IntRect bar{ .position = { r.x - overhang, y - handleH / 2 }, .size = { r.w + 2 * overhang, handleH } };
                        const IntRect outer{ .position = { bar.x - edge, bar.y - edge }, .size = { bar.w + 2 * edge, bar.h + 2 * edge } };
                        const IntRect inner{ .position = { bar.x + border, bar.y + border }, .size = { bar.w - 2 * border, std::max(0, bar.h - 2 * border) } };
                        ctx.RenderQuad(outer, outline, float(handleH / 2 + edge));
                        ctx.RenderQuad(bar, white, float(handleH / 2));
                        if (inner.h > 0) ctx.RenderQuad(inner, handleFill, 0.0f);
                    }));
            };
            strip("cp_hue", ColorPickerState::DragTarget::Hue, cp.hueStrip, false, stripHue, cp.hueColor);
            strip("cp_alpha", ColorPickerState::DragTarget::Alpha, cp.alphaStrip, true, 1.0f - cp.a, cp.newColor);
        }
        app.EndHorizontal();

        // ---- Right: preview, space, channels, hex, HDR ----
        app.BeginVertical(app.idManager.AllocateDynamicID("cp_controls"), styles.colorPickerControlsStyleRef, LayoutOverride{}.FlexGrow(1));
        {
            // New over Original, each at its alpha on the checkerboard, named beside its half.
            app.BeginHorizontal(app.idManager.AllocateDynamicID("cp_preview_group"), styles.colorPickerPreviewGroupStyleRef, LayoutOverride{}.NoShrink());
            {
                const ID previewID = app.idManager.AllocateDynamicID("cp_preview");
                Element preview{ .id = previewID, .styleRef = styles.colorPickerPreviewStyleRef, .flags = ElementFlags::NoInput };
                const ElementRef previewRef = app.RegisterElement(std::move(preview), LayoutOverride{}.FlexGrow(1));
                VERIFY(app.elementStorage.AddCustomDraw(previewRef,
                    [&app, look, newColor = cp.newColor, original = cp.originalStyle, radius = float(app.styleManager.Px(5))](CustomDrawContext& ctx)
                    {
                        const IntRect r = ctx.ElementInnerRect();
                        ColorSwatchLook preview = look;
                        preview.radius = radius;
                        DrawCheckerboard(ctx, r, r, preview);
                        const int top = r.h / 2;
                        ctx.RenderQuad(r, IntRect{ .position = { r.x, r.y },       .size = { r.w, top } },       newColor, radius);
                        ctx.RenderQuad(r, IntRect{ .position = { r.x, r.y + top }, .size = { r.w, r.h - top } }, original, radius);
                    }));
                app.BeginVertical(app.idManager.AllocateDynamicID("cp_preview_captions"), styles.colorPickerCaptionsStyleRef, LayoutOverride{});
                app.Text(app.idManager.AllocateDynamicID("cp_new"), "New", styles.colorPickerCaptionStyleRef, LayoutOverride{}.FlexGrow(1));
                app.Text(app.idManager.AllocateDynamicID("cp_original"), "Original", styles.colorPickerCaptionStyleRef, LayoutOverride{}.FlexGrow(1));
                app.EndVertical();
            }
            app.EndHorizontal();

            // Color space, Linear (for RGB) and the value range.
            app.BeginHorizontal(app.idManager.AllocateDynamicID("cp_mode_row"), styles.colorPickerModeRowStyleRef, LayoutOverride{}.NoShrink());
            {
                const bool rgb = (cp.activeSpace == ColorSpace::sRGB || cp.activeSpace == ColorSpace::LinearRGB);
                struct SpaceTab { ColorSpace space; std::string_view label; };
                constexpr SpaceTab tabs[] = {
                    { ColorSpace::sRGB, "RGB" }, { ColorSpace::HSV, "HSV" }, { ColorSpace::HSL, "HSL" },
                    { ColorSpace::Lab, "Lab" }, { ColorSpace::Oklab, "Oklab" },
                };
                app.BeginButtonGroup(LayoutOverride{}.NoGrow().NoShrink());
                for (const SpaceTab& tab : tabs)
                {
                    const bool active = (tab.space == ColorSpace::sRGB) ? rgb : (cp.activeSpace == tab.space);
                    if (active) app.guiStateManager.Construction().PushSelected();
                    const ColorSpace target = tab.space;
                    app.Button(tab.label, [&context, &app, target, rgb]() {
                        auto& cp = context.picker;
                        if (target != ColorSpace::sRGB || !rgb)   // RGB keeps its Linear choice
                            cp.activeSpace = target;
                    });
                    if (active) app.guiStateManager.Construction().PopSelected();
                }
                app.EndButtonGroup();
            }
            app.EndHorizontal();

            // Channel sliders: label, gradient track with a round thumb, value.
            auto& gs = cp.gradientStyles;
            std::string_view labels[3];
            float mins[3] = { 0, 0, 0 }, maxs[3] = { 1, 1, 1 };
            float scales[3] = { 1, 1, 1 };   // shown value = component * scale (byte range)
            const float byte = cp.byteRange ? 255.0f : 1.0f;
            const float percent = cp.byteRange ? 100.0f : 1.0f;
            switch (cp.activeSpace)
            {
                case ColorSpace::HSV:
                {
                    cp.comp[0] = cp.h; cp.comp[1] = cp.s; cp.comp[2] = cp.v;
                    labels[0] = "H"; labels[1] = "S"; labels[2] = "V";
                    scales[0] = cp.byteRange ? 360.0f : 1.0f; scales[1] = scales[2] = percent;
                    SetHueGradientStyleHorizontal(app.styleManager, gs[0]);
                    auto [s0r, s0g, s0b] = ColorConvert::HSVtoRGB(cp.h, 0.0f, cp.v);
                    auto [s1r, s1g, s1b] = ColorConvert::HSVtoRGB(cp.h, 1.0f, cp.v);
                    SetGradientStyle2(app.styleManager, gs[1], { s0r, s0g, s0b, 1 }, { s1r, s1g, s1b, 1 });
                    auto [v1r, v1g, v1b] = ColorConvert::HSVtoRGB(cp.h, cp.s, 1.0f);
                    SetGradientStyle2(app.styleManager, gs[2], { 0, 0, 0, 1 }, { v1r, v1g, v1b, 1 });
                    break;
                }
                case ColorSpace::HSL:
                {
                    float hh, ss, ll;
                    ColorConvert::RGBtoHSL(curR, curG, curB, hh, ss, ll);
                    if (ss < kHuelessChroma) hh = cp.spaceHue;   // a grey's H slider stays where it was put
                    cp.comp[0] = hh; cp.comp[1] = ss; cp.comp[2] = ll;
                    labels[0] = "H"; labels[1] = "S"; labels[2] = "L";
                    scales[0] = cp.byteRange ? 360.0f : 1.0f; scales[1] = scales[2] = percent;
                    SetHueGradientStyleHorizontal(app.styleManager, gs[0]);
                    auto [s0r, s0g, s0b] = ColorConvert::HSLtoRGB(hh, 0.0f, ll);
                    auto [s1r, s1g, s1b] = ColorConvert::HSLtoRGB(hh, 1.0f, ll);
                    SetGradientStyle2(app.styleManager, gs[1], { s0r, s0g, s0b, 1 }, { s1r, s1g, s1b, 1 });
                    SetSampledGradient(app.styleManager, gs[2], [hh, ss](float t) -> color4f {
                        auto [r, g, b] = ColorConvert::HSLtoRGB(hh, ss, t);
                        return { r, g, b, 1.0f };
                    });
                    break;
                }
                case ColorSpace::sRGB:
                    cp.comp[0] = curR; cp.comp[1] = curG; cp.comp[2] = curB;
                    labels[0] = "R"; labels[1] = "G"; labels[2] = "B";
                    scales[0] = scales[1] = scales[2] = byte;
                    SetGradientStyle2(app.styleManager, gs[0], { 0, curG, curB, 1 }, { 1, curG, curB, 1 });
                    SetGradientStyle2(app.styleManager, gs[1], { curR, 0, curB, 1 }, { curR, 1, curB, 1 });
                    SetGradientStyle2(app.styleManager, gs[2], { curR, curG, 0, 1 }, { curR, curG, 1, 1 });
                    break;
                case ColorSpace::LinearRGB:
                {
                    const float lr = ColorConvert::SRGBToLinear(curR), lg = ColorConvert::SRGBToLinear(curG), lb = ColorConvert::SRGBToLinear(curB);
                    cp.comp[0] = lr; cp.comp[1] = lg; cp.comp[2] = lb;
                    labels[0] = "R"; labels[1] = "G"; labels[2] = "B";
                    scales[0] = scales[1] = scales[2] = byte;
                    auto toS = [](float x) { return ColorConvert::LinearToSRGB(x); };
                    SetGradientStyle2(app.styleManager, gs[0], { toS(0), toS(lg), toS(lb), 1 }, { toS(1), toS(lg), toS(lb), 1 });
                    SetGradientStyle2(app.styleManager, gs[1], { toS(lr), toS(0), toS(lb), 1 }, { toS(lr), toS(1), toS(lb), 1 });
                    SetGradientStyle2(app.styleManager, gs[2], { toS(lr), toS(lg), toS(0), 1 }, { toS(lr), toS(lg), toS(1), 1 });
                    break;
                }
                case ColorSpace::Lab:
                {
                    float L, a, b;
                    ColorConvert::RGBtoLab(curR, curG, curB, L, a, b);
                    cp.comp[0] = L; cp.comp[1] = a; cp.comp[2] = b;
                    labels[0] = "L"; labels[1] = "a"; labels[2] = "b";
                    mins[0] = 0; maxs[0] = 100; mins[1] = -128; maxs[1] = 128; mins[2] = -128; maxs[2] = 128;
                    SetSampledGradient(app.styleManager, gs[0], [a, b](float t) -> color4f { auto [r, g, bb] = ColorConvert::LabToRGB(t * 100.0f, a, b); return { r, g, bb, 1.0f }; });
                    SetSampledGradient(app.styleManager, gs[1], [L, b](float t) -> color4f { auto [r, g, bb] = ColorConvert::LabToRGB(L, -128.0f + t * 256.0f, b); return { r, g, bb, 1.0f }; });
                    SetSampledGradient(app.styleManager, gs[2], [L, a](float t) -> color4f { auto [r, g, bb] = ColorConvert::LabToRGB(L, a, -128.0f + t * 256.0f); return { r, g, bb, 1.0f }; });
                    break;
                }
                case ColorSpace::Oklab:
                {
                    float L, a, b;
                    ColorConvert::RGBtoOklab(curR, curG, curB, L, a, b);
                    cp.comp[0] = L; cp.comp[1] = a; cp.comp[2] = b;
                    labels[0] = "L"; labels[1] = "a"; labels[2] = "b";
                    mins[0] = 0; maxs[0] = 1; mins[1] = -0.5f; maxs[1] = 0.5f; mins[2] = -0.5f; maxs[2] = 0.5f;
                    SetSampledGradient(app.styleManager, gs[0], [a, b](float t) -> color4f { auto [r, g, bb] = ColorConvert::OklabToRGB(t, a, b); return { r, g, bb, 1.0f }; });
                    SetSampledGradient(app.styleManager, gs[1], [L, b](float t) -> color4f { auto [r, g, bb] = ColorConvert::OklabToRGB(L, -0.5f + t, b); return { r, g, bb, 1.0f }; });
                    SetSampledGradient(app.styleManager, gs[2], [L, a](float t) -> color4f { auto [r, g, bb] = ColorConvert::OklabToRGB(L, a, -0.5f + t); return { r, g, bb, 1.0f }; });
                    break;
                }
            }
            SetGradientStyle2(app.styleManager, gs[3], { curR, curG, curB, 0 }, { curR, curG, curB, 1 });

            app.BeginVertical(app.idManager.AllocateDynamicID("cp_channels"), styles.colorPickerChannelsStyleRef, LayoutOverride{}.NoShrink());
            auto channel = [&](std::string_view label, float& value, float minVal, float maxVal, float scale,
                               VisualColorStyleIndex fill, bool checker)
            {
                app.BeginHorizontal(app.idManager.AllocateDynamicID("cp_channel"), styles.colorPickerChannelStyleRef, LayoutOverride{}.NoShrink());
                app.Text(app.idManager.AllocateDynamicID("cp_channel_label"), label, styles.colorPickerChannelLabelStyleRef);

                const ID trackID = app.idManager.AllocateDynamicID("cp_channel_track");
                const ElementRef trackRef = app.RegisterControl(Element{ .id = trackID,
                    .eventHandler = MakeSliderHandler(app.guiStateManager, app.elementStorage, &value, app.styleManager.Px(200), nullptr, minVal, maxVal, SliderPress::Jump),
                    .styleRef = styles.colorPickerTrackStyleRef }, LayoutOverride{}.FlexGrow(1));
                const float t = (maxVal > minVal) ? std::clamp((value - minVal) / (maxVal - minVal), 0.0f, 1.0f) : 0.0f;
                VERIFY(app.elementStorage.AddCustomDraw(trackRef,
                    [fill, checker, t, look, white = cp.whiteColor, outline = cp.outlineColor, trackH = app.styleManager.Px(8),
                     thumb = float(app.styleManager.Px(6)), edge = float(app.styleManager.Px(1))](CustomDrawContext& ctx)
                    {
                        const IntRect r = ctx.ElementInnerRect();
                        const IntRect track{ .position = { r.x, r.y + (r.h - trackH) / 2 }, .size = { r.w, trackH } };
                        const float radius = float(trackH) * 0.5f;
                        if (checker)
                        {
                            ColorSwatchLook strip = look;
                            strip.radius = radius;
                            strip.checkerSize = trackH / 2;
                            DrawCheckerboard(ctx, track, track, strip);
                        }
                        ctx.RenderQuad(track, fill, radius);
                        const int2 at{ track.x + int(std::lround(t * float(track.w))), track.y + trackH / 2 };
                        ctx.RenderDisc(at, thumb + edge, outline);
                        ctx.RenderDisc(at, thumb, white);
                    }));

                // The value, rounded to what the range shows.
                float shown = value * scale;
                shown = (scale > 1.0f) ? std::round(shown) : std::round(shown * 1000.0f) / 1000.0f;
                if (app.Field(app.idManager.AllocateDynamicID("cp_channel_value"), shown, TextEditBehavior::None, styles.colorPickerChannelValueStyleRef,
                          NumericFieldConfig<float>{ .minVal = minVal * scale, .maxVal = maxVal * scale }, LayoutOverride{}))
                    value = shown / scale;
                app.EndHorizontal();
            };
            for (int i = 0; i < 3; ++i)
                channel(labels[i], cp.comp[i], mins[i], maxs[i], scales[i], gs[i], false);
            channel("A", cp.a, 0.0f, 1.0f, byte, gs[3], true);
            app.EndVertical();

            cp.snapComp[0] = cp.comp[0];
            cp.snapComp[1] = cp.comp[1];
            cp.snapComp[2] = cp.comp[2];
            cp.slidersInitialized = true;

            // Hex.
            app.BeginHorizontal(app.idManager.AllocateDynamicID("cp_hex_row"), styles.colorPickerFieldRowStyleRef, LayoutOverride{}.NoShrink());
            {
                app.Text(app.idManager.AllocateDynamicID("cp_hex_label"), "Hex", styles.colorPickerRowLabelStyleRef);
                const ID hexID = app.idManager.AllocateDynamicID("color_picker_hex");
                if (app.guiStateManager.Interaction().GetFocusedID() != hexID)
                    cp.hexText = ColorToHex(curR, curG, curB);
                if (app.Field(hexID, cp.hexText, TextEditBehavior::None, styles.colorHexStyleRef, LayoutOverride{}.FlexGrow(1)))
                {
                    float nr, ng, nb;
                    if (HexToColor(cp.hexText, nr, ng, nb))
                        ColorConvert::RGBtoHSV(nr, ng, nb, cp.h, cp.s, cp.v);
                }

                // Eyedropper: press it and drag anywhere on screen; the color follows the
                // pixel under the cursor, opaque, and stays when released. Only where the screen can be read.
                if (!cp.canPick)
                    cp.canPick = app.windowManager->ReadScreenPixel(app.windowManager->GetScreenMousePos()).has_value();
                if (*cp.canPick)
                {
                    auto pick = [&context, &app]
                    {
                        auto& state = context.picker;
                        if (const auto c = app.windowManager->ReadScreenPixel(app.windowManager->GetScreenMousePos()))
                        {
                            ColorConvert::RGBtoHSV(c->r / 255.0f, c->g / 255.0f, c->b / 255.0f, state.h, state.s, state.v);
                            state.a = 1.0f;   // the screen is opaque
                        }
                    };
                    app.RegisterControl(Element{ .id = app.idManager.AllocateDynamicID("cp_eyedropper"),
                        .eventHandler = [&context, &app, pick](ElementEvent&& event) -> bool
                        {
                            auto& state = context.picker;
                            switch (event.type)
                            {
                                case EventType::MouseDown:
                                    if (!event.state.LeftPressed()) return false;
                                    state.picking = true;
                                    pick();
                                    return true;
                                case EventType::MouseMove:
                                    if (!state.picking) return false;
                                    pick();
                                    return true;
                                case EventType::MouseUp:
                                    if (!state.picking) return false;
                                    pick();
                                    state.picking = false;
                                    return true;
                                default:
                                    return false;
                            }
                        },
                        .styleRef = app.theme.dialogSquareButtonStyleRef },
                        [&app](Element& e) { return app.textSystem->RegisterText(e.id, app.theme.eyedropperIcon, std::string_view{}, e.styleRef, e.state); },
                        LayoutOverride{});
                    app.SetTooltip("Pick a color from the screen: press and drag");
                }
            }
            app.EndHorizontal();

            // HDR: the brightness multiplier over 1 (disabled for a field without HDR), and
            // whether the RGB channels are edited in linear light.
            {
                app.BeginHorizontal(app.idManager.AllocateDynamicID("cp_hdr_row"), styles.colorPickerFieldRowStyleRef, LayoutOverride{}.NoShrink());
                app.Text(app.idManager.AllocateDynamicID("cp_hdr_label"), "HDR", styles.colorPickerRowLabelStyleRef);
                if (!allowHDR) app.guiStateManager.Construction().PushDisabled();
                app.BeginFieldBox(app.idManager.AllocateDynamicID("cp_hdr_box"), styles.colorPickerHdrStyleRef, LayoutOverride{}.FlexGrow(1));
                app.Text(app.idManager.AllocateDynamicID("cp_hdr_caption"), "Intensity", styles.colorPickerCaptionStyleRef);
                app.Field(app.idManager.AllocateDynamicID("cp_hdr_value"), cp.hdrBrightness, TextEditBehavior::None, styles.colorPickerHdrValueStyleRef,
                      NumericFieldConfig<float>{ .minVal = 1.0f, .maxVal = 1000.0f }, LayoutOverride{}.FlexGrow(1));
                app.EndFieldBox();
                if (!allowHDR) app.guiStateManager.Construction().PopDisabled();
                app.SetTooltip(allowHDR ? "Brightness over 1" : "This color has no HDR range");
                const bool linear = (cp.activeSpace == ColorSpace::LinearRGB);
                app.Checkbox(app.idManager.AllocateDynamicID("cp_linear"), linear, "Linear", [&context, &app](bool on) {
                    context.picker.activeSpace = on ? ColorSpace::LinearRGB : ColorSpace::sRGB;
                });
                app.SetTooltip("Edit the RGB channels in linear light");
                app.EndHorizontal();
            }
        }
        app.EndVertical();
        app.EndHorizontal();   // body

        // ---- Swatches and recent colors ----
        app.BeginVertical(app.idManager.AllocateDynamicID("cp_swatches"), styles.colorPickerSwatchesStyleRef, LayoutOverride{}.NoShrink());
        {
            const color4f current{ curR, curG, curB, cp.a };
            auto pick = [&context, &app](const color4f& c) {
                auto& cp = context.picker;
                ColorConvert::RGBtoHSV(std::clamp(c.r, 0.f, 1.f), std::clamp(c.g, 0.f, 1.f), std::clamp(c.b, 0.f, 1.f), cp.h, cp.s, cp.v);
                cp.a = c.a;
            };
            auto same = [](const color4f& a, const color4f& b) {
                return std::abs(a.r - b.r) < 0.002f && std::abs(a.g - b.g) < 0.002f && std::abs(a.b - b.b) < 0.002f && std::abs(a.a - b.a) < 0.002f;
            };
            // One swatch: the color split opaque | with alpha, an accent ring when it's the current one.
            auto swatch = [&](ID id, const color4f& c, bool round, EventHandler handler)
            {
                app.NoteSwatchClaim(id);
                auto& alphaStyle = app.ClaimSwatchStyle(id);
                SetColorStyle(app.styleManager, alphaStyle, c);
                const ID opaqueID = app.idManager.AllocateDynamicID("cp_swatch_opaque");
                app.NoteSwatchClaim(opaqueID);
                auto& opaqueStyle = app.ClaimSwatchStyle(opaqueID);
                SetColorStyle(app.styleManager, opaqueStyle, color4f{ c.r, c.g, c.b, 1.0f });
                const bool selected = !round && same(c, current);
                const ElementRef ref = app.RegisterControl(Element{ .id = id, .eventHandler = std::move(handler),
                    .styleRef = round ? styles.colorPickerRecentStyleRef : styles.colorPickerSwatchStyleRef }, LayoutOverride{});
                ColorSwatchLook swLook = look;
                swLook.alphaBar = round ? 0 : app.styleManager.Px(2);
                VERIFY(app.elementStorage.AddCustomDraw(ref,
                    [swLook, round, selected, opaque = opaqueStyle, withAlpha = alphaStyle, alpha = c.a,
                     accent = app.theme.accentColor, panel = app.theme.panelColor, gap = app.styleManager.Px(2)](CustomDrawContext& ctx)
                    {
                        const IntRect outer = ctx.ElementRect();
                        IntRect inner = ctx.ElementInnerRect();
                        ColorSwatchLook l = swLook;
                        if (round) l.radius = float(inner.w) * 0.5f;
                        if (selected)
                        {
                            // A panel-colored gap, then a 2 px accent ring, outside the swatch.
                            const IntRect ring{ .position = { outer.x - 2 * gap, outer.y - 2 * gap }, .size = { outer.w + 4 * gap, outer.h + 4 * gap } };
                            const IntRect gapRect{ .position = { outer.x - gap, outer.y - gap }, .size = { outer.w + 2 * gap, outer.h + 2 * gap } };
                            ctx.RenderQuad(ring, accent, l.radius + float(2 * gap));
                            ctx.RenderQuad(gapRect, panel, l.radius + float(gap));
                            inner = outer;
                        }
                        DrawColorSwatch(ctx, inner, l, opaque, withAlpha, alpha);
                    }));
            };

            app.BeginHorizontal(app.idManager.AllocateDynamicID("cp_swatch_row"), styles.colorPickerSwatchRowStyleRef, LayoutOverride{}.NoShrink());
            app.Text(app.idManager.AllocateDynamicID("cp_swatches_label"), "Swatches", styles.colorPickerSectionLabelStyleRef);
            auto& palette = cp.palette;
            const ID swatchRange = palette.empty() ? ID::Invalid()
                : app.idManager.AllocateRangedID(static_cast<uint32_t>(palette.size()), "color_picker_swatch");
            for (int i = 0; i < int(palette.size()); i++)
            {
                // Left-click picks it, right-click removes it.
                swatch(app.idManager.GetSubID(swatchRange, uint32_t(i)), palette[size_t(i)].color, false,
                    [&context, &app, i, pick](ElementEvent&& event) -> bool {
                        if (event.type != EventType::MouseDown) return false;
                        auto& palette = context.picker.palette;
                        if (i >= int(palette.size())) return false;
                        if (event.state.LeftPressed())  { pick(palette[size_t(i)].color); return true; }
                        if (event.state.RightPressed()) { palette.erase(palette.begin() + i); return true; }
                        return false;
                    });
                app.SetTooltip("Click to use, right-click to remove");
            }
            app.Button(app.idManager.AllocateDynamicID("color_picker_add_swatch"), app.theme.addIcon, [&context, &app]() {
                auto& cp = context.picker;
                auto [r, g, b] = ColorConvert::HSVtoRGB(cp.h, cp.s, cp.v);
                const color4f c{ r, g, b, cp.a };
                if (cp.palette.empty() || !(cp.palette.back().color == c))
                    cp.palette.push_back({ c });
            }, styles.colorPickerNewStyleRef);
            app.SetTooltip("Add the color to the swatches");
            app.EndHorizontal();

            {
                app.BeginHorizontal(app.idManager.AllocateDynamicID("cp_recent_row"), styles.colorPickerSwatchRowStyleRef, LayoutOverride{}.NoShrink());
                app.Text(app.idManager.AllocateDynamicID("cp_recent_label"), "Recent", styles.colorPickerSectionLabelStyleRef);
                const ID recentRange = app.idManager.AllocateRangedID(static_cast<uint32_t>(std::max<size_t>(1, cp.recent.size())), "color_picker_recent");
                for (int i = 0; i < int(cp.recent.size()); i++)
                {
                    const color4f c = cp.recent[size_t(i)];
                    swatch(app.idManager.GetSubID(recentRange, uint32_t(i)), c, true, app.MakeButtonHandler([pick, c]() { pick(c); }));
                }
                app.EndHorizontal();
            }
        }
        app.EndVertical();

        // ---- Footer: status, Cancel, OK ----
        app.BeginHorizontal(app.idManager.AllocateDynamicID("cp_footer"), app.theme.dialogFooterStyleRef, LayoutOverride{}.NoShrink());
        {
            Element dot{ .id = app.idManager.AllocateDynamicID("cp_status_dot"), .styleRef = app.theme.dialogStatusDotStyleRef, .flags = ElementFlags::NoInput };
            app.RegisterElement(std::move(dot), LayoutOverride{});
            // The format, then the range the values show in, as one line: a click on the range
            // switches it.
            app.BeginHorizontal(app.idManager.AllocateDynamicID("cp_status_line"), app.theme.emptyHorzStyleRef, LayoutOverride{}.NoShrink());
            app.Text(app.idManager.AllocateDynamicID("cp_status"), allowHDR ? "HDR \xC2\xB7 float \xC2\xB7" : "sRGB \xC2\xB7 8-bit \xC2\xB7",
                 app.theme.dialogStatusStyleRef);
            app.Button(app.idManager.AllocateDynamicID("cp_range"), cp.byteRange ? "0\xE2\x80\x93" "255" : "0\xE2\x80\x93" "1",
                   [&app, &context]() { auto& cp = context.picker; cp.byteRange = !cp.byteRange; },
                   styles.colorPickerRangeStyleRef);
            app.SetTooltip("Show the values 0-255 or 0-1");
            app.EndHorizontal();
            Element footerSpacer{ .id = app.idManager.AllocateDynamicID("cp_footer_spacer"), .styleRef = app.theme.emptyHorzStyleRef, .flags = ElementFlags::NoInput };
            app.RegisterElement(std::move(footerSpacer), LayoutOverride{}.FlexGrow(1));
            app.Button(app.idManager.AllocateDynamicID("cp_cancel"), "Cancel", requestClose(ColorPickerState::CloseRequest::Cancel),
                   app.theme.dialogButtonStyleRef);
            app.Button(app.idManager.AllocateDynamicID("cp_ok"), "OK", requestClose(ColorPickerState::CloseRequest::Ok),
                   app.theme.dialogPrimaryButtonStyleRef);
        }
        app.EndHorizontal();

        // Write the working color back every frame while the picker is open.
        const float mult = (allowHDR && cp.hdrBrightness > 1.0f) ? cp.hdrBrightness : 1.0f;
        outColor = { curR * mult, curG * mult, curB * mult, cp.a };
    }

    // ---------------------------------------------------------------------------
    // The picker's swatches and recent colors
    // ---------------------------------------------------------------------------

    void SetColorSwatches(GUIApplication& /*app*/, Context& context, std::span<const color4f> colors)
    {
        auto& palette = context.picker.palette;
        palette.clear();
        for (const color4f& color : colors)
            palette.push_back({ color });
    }

    std::vector<color4f> ColorSwatches(GUIApplication& /*app*/, Context& context)
    {
        std::vector<color4f> colors;
        for (const auto& swatch : context.picker.palette)
            colors.push_back(swatch.color);
        return colors;
    }

    void AddRecentColor(GUIApplication& /*app*/, Context& context, color4f color)
    {
        constexpr size_t kRecentColors = 8;
        auto& recent = context.picker.recent;
        recent.erase(std::remove(recent.begin(), recent.end(), color), recent.end());
        recent.insert(recent.begin(), color);
        if (recent.size() > kRecentColors)
            recent.resize(kRecentColors);
    }

    // ---------------------------------------------------------------------------
    // ColorField - swatch + optional picker popup
    // ---------------------------------------------------------------------------

    namespace
    {
        // "#RRGGBB" of the color, clamped to 0..1.
        std::string ColorHex(const color4f& c)
        {
            auto byte = [](float v) { return int(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
            char buf[8];
            std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", byte(c.r), byte(c.g), byte(c.b));
            return buf;
        }

        // Reads "#RRGGBB" or "RRGGBB" into rgb; anything else is rejected.
        bool ParseColorHex(std::string_view text, color4f& c)
        {
            if (!text.empty() && text.front() == '#') text.remove_prefix(1);
            if (text.size() != 6) return false;
            unsigned rgb = 0;
            for (char ch : text)
            {
                const int digit = (ch >= '0' && ch <= '9') ? ch - '0'
                                : (ch >= 'a' && ch <= 'f') ? ch - 'a' + 10
                                : (ch >= 'A' && ch <= 'F') ? ch - 'A' + 10 : -1;
                if (digit < 0) return false;
                rgb = (rgb << 4) | unsigned(digit);
            }
            c.r = float((rgb >> 16) & 0xFF) / 255.0f;
            c.g = float((rgb >> 8) & 0xFF) / 255.0f;
            c.b = float(rgb & 0xFF) / 255.0f;
            return true;
        }
    }

    ColorSwatchLook SwatchLook(GUIApplication& app, Context& /*context*/)
    {
        return ColorSwatchLook{
            .checkerA    = app.theme.checkerAColor,  .checkerB  = app.theme.checkerBColor,
            .alphaTrack  = app.theme.alphaTrackColor, .alphaFill = app.theme.alphaFillColor,
            .checkerSize = app.styleManager.Px(8),
            .alphaBar    = app.styleManager.Px(3),
            .radius      = float(app.styleManager.Px(3)),   // --radius-md inside the 1 px border
        };
    }

    bool ColorField(GUIApplication& app, Context& context, ID id, color4f& value, bool allowHDR, StyleRef style, LayoutOverride&& constraints)
    {
        const Styles& styles = GetStyles(app, context);
        const color4f before = value;

        // A swatch (opens the picker), the color as hex, and its alpha in percent. The row
        // takes their states, so a tooltip or context menu on the field covers all three.
        app.BeginFieldBox(id, style, std::move(constraints));

        // ---- Swatch button ----
        // The parts' IDs go under the field's own, so they don't depend on what came before.
        [[maybe_unused]] const bool pushed = app.idManager.PushParent(id);
        const ID swatchID = app.idManager.AllocateDynamicID("color_swatch");
        const std::string fieldLabel = app.PendingLabelText();
        auto& cp = context.picker;

        // Escape is Cancel, and the keyboard goes back to the swatch.
        if (cp.triggerID == swatchID && cp.closeRequest == ColorPickerState::CloseRequest::None && app.TakeEscapeFor(cp.windowID, swatchID))
        {
            cp.closeRequest = ColorPickerState::CloseRequest::Cancel;
            app.guiStateManager.Interaction().SetFocusID(swatchID);
        }
        // OK keeps the color and remembers it; Cancel and the close button restore the original.
        if (cp.triggerID == swatchID && cp.closeRequest != ColorPickerState::CloseRequest::None)
        {
            if (cp.closeRequest == ColorPickerState::CloseRequest::Cancel)
                value = cp.originalColor;
            else
                AddRecentColor(app, context, value);
            cp.closeRequest = ColorPickerState::CloseRequest::None;
            cp.triggerID = ID::Invalid();
        }
        const bool pickerIsOpen = (cp.triggerID == swatchID); // this field's picker, not just any
        app.NoteSwatchClaim(swatchID);
        auto& swatchStyle = app.ClaimSwatchStyle(swatchID);
        SetColorStyle(app.styleManager, swatchStyle, value);
        const ID opaqueID = app.idManager.AllocateDynamicID("color_swatch_opaque");
        app.NoteSwatchClaim(opaqueID);
        auto& opaqueStyle = app.ClaimSwatchStyle(opaqueID);
        SetColorStyle(app.styleManager, opaqueStyle, color4f{ value.r, value.g, value.b, 1.0f });
        const ElementRef swatchRef = app.RegisterControl(
            tachyon::Element
            {
                .id = swatchID,
                // Captures a copy: handlers run after this returns, and `value` may be a temporary.
                .eventHandler = app.MakeButtonHandler([&app, state = &context, value, swatchID, allowHDR, pickerIsOpen, fieldLabel]()
                {
                    auto& cp = state->picker;
                    if (pickerIsOpen)
                    {
                        cp.triggerID = ID::Invalid();
                    } else
                    {
                        cp.triggerID = swatchID;
                        if (cp.windowID == ID::Invalid())
                            cp.windowID = app.idManager.CreateStaticID();
                        // HDR: the over-range part becomes the brightness multiplier, so
                        // HSV (of the colour divided by it) times brightness gives it back.
                        cp.hdrBrightness = allowHDR ? std::max({value.r, value.g, value.b, 1.0f}) : 1.0f;
                        float r = std::clamp(value.r / cp.hdrBrightness, 0.0f, 1.0f);
                        float g = std::clamp(value.g / cp.hdrBrightness, 0.0f, 1.0f);
                        float b = std::clamp(value.b / cp.hdrBrightness, 0.0f, 1.0f);
                        ColorConvert::RGBtoHSV(r, g, b, cp.h, cp.s, cp.v);
                        cp.a = value.a;
                        cp.originalColor = value;
                        cp.allowHDR = allowHDR;
                        cp.context = fieldLabel;
                        // The color it had counts as a recent one.
                        AddRecentColor(app, *state, value);
                    }
                }),
                .styleRef        = styles.colorSwatchStyleRef
            },
            LayoutOverride{});
        VERIFY(app.elementStorage.AddCustomDraw(swatchRef,
            [look = SwatchLook(app, context), opaque = opaqueStyle, withAlpha = swatchStyle, alpha = value.a](CustomDrawContext& ctx)
            {
                DrawColorSwatch(ctx, ctx.ElementInnerRect(), look, opaque, withAlpha, alpha);
            }));

        std::string hex = ColorHex(value);
        if (app.Field(app.idManager.AllocateDynamicID("color_hex"), hex, TextEditBehavior::None, styles.colorHexStyleRef,
                  LayoutOverride{}.FlexGrow(1)))
            ParseColorHex(hex, value);

        app.BeginFieldBox(app.idManager.AllocateDynamicID("color_alpha"), styles.colorAlphaStyleRef, LayoutOverride{});
        app.Text(app.idManager.AllocateDynamicID("color_alpha_caption"), "A", styles.colorAlphaCaptionStyleRef);
        int alphaPercent = int(std::lround(std::clamp(value.a, 0.0f, 1.0f) * 100.0f));
        if (app.Field(app.idManager.AllocateDynamicID("color_alpha_value"), alphaPercent, TextEditBehavior::ContinuousUpdate,
                  styles.colorAlphaInputStyleRef, NumericFieldConfig<int>{ .minVal = 0, .maxVal = 100 },
                  LayoutOverride{}.FlexGrow(1)))
            value.a = float(alphaPercent) / 100.0f;
        app.Text(app.idManager.AllocateDynamicID("color_alpha_unit"), "%", styles.colorAlphaUnitStyleRef);
        app.EndFieldBox();

        if (pushed) (void)app.idManager.PopParent();
        app.EndFieldBox();   // the row

        // ---- Picker popup ----
        if (pickerIsOpen && cp.windowID != ID::Invalid())
        {
            LayoutOverride popupPos = LayoutOverride{}.Anchored(swatchID,
                AnchorPlacement::OutsideBottom | AnchorPlacement::InsideLeft,
                {0, int16_t(app.styleManager.Px(4))}, AutoFlipMode::FlipAvoidTarget);

            if (app.BeginWindow(cp.windowID, "Color Picker", styles.colorPickerStyleRef, std::move(popupPos),
                            ElementFlags::WindowCanMove | ElementFlags::WindowNoCaption | ElementFlags::Shadows))
            {
                EmitColorPicker(app, context, value, allowHDR);
            } else
            {
                // Window was closed (click outside / focus lost)
                cp.triggerID = ID::Invalid();
            }
            app.EndWindow();
        }

        const bool changed = value != before;
        app.guiStateManager.SetModified(changed);
        return changed;
    }

    bool ColorField(GUIApplication& app, Context& context, ID id, color4b& value, StyleRef style, LayoutOverride&& constraints)
    {
        color4f f {
            value.r / 255.0f,
            value.g / 255.0f,
            value.b / 255.0f,
            value.a / 255.0f
        };
        bool changed = ColorField(app, context, id, f, false, style, std::move(constraints));
        if (changed)
        {
            value.r = static_cast<byte>(std::clamp(int(f.r * 255.0f + 0.5f), 0, 255));
            value.g = static_cast<byte>(std::clamp(int(f.g * 255.0f + 0.5f), 0, 255));
            value.b = static_cast<byte>(std::clamp(int(f.b * 255.0f + 0.5f), 0, 255));
            value.a = static_cast<byte>(std::clamp(int(f.a * 255.0f + 0.5f), 0, 255));
        }
        return changed;
    }

    // A shadow: its color over its offsets, blur and spread (BoxShadow).
    bool ShadowField(GUIApplication& app, Context& context, ID id, BoxShadow& value, LayoutOverride&& constraints)
    {
        bool modified = false;
        app.BeginVertical(id, app.theme.emptyVertStyleRef, std::move(constraints));
        const bool pushed = app.idManager.PushParent(id);

        modified = ColorField(app, context, app.idManager.AllocateDynamicID("shadow_color"), value.color) || modified;

        // The offsets may be negative; the blur may not.
        struct Part { std::string_view caption, name; int32_t value; int32_t min; };
        Part parts[] = {
            { "X",      "Horizontal offset",              value.x,      -256 },
            { "Y",      "Vertical offset",                value.y,      -256 },
            { "Blur",   "Blur radius",                    value.blur,      0 },
            { "Spread", "How far it grows past the box",  value.spread, -256 },
        };
        app.RegisterElement(Element{ .id = app.idManager.AllocateDynamicID("shadow_sizes"), .styleRef = app.theme.fieldElementGroupStyleRef,
                                 .flags = ElementFlags::PropagatesDescendantState }, LayoutOverride::Auto());
        VERIFY(app.elementStorage.BeginChildren());
        for (Part& part : parts)
        {
            app.DragLabel(app.idManager.AllocateDynamicID("shadow_caption"), part.caption, app.theme.axisLabelStyleRefs[3],
                      LayoutOverride::Auto().MinWidth(Pixels{ app.theme.axisLabelWidth }).NoGrow().KeepWithNext());
            app.SetTooltip(part.name);
            modified = app.Field(app.idManager.AllocateDynamicID("shadow_size"), part.value, TextEditBehavior::ContinuousUpdate,
                             app.theme.vectorComponentStyleRef,
                             NumericFieldConfig<int32_t>{ .stepPerPixel = 0.25, .minVal = part.min, .maxVal = 256 },
                             LayoutOverride::Auto().MinWidth(40)) || modified;
        }
        VERIFY(app.elementStorage.EndChildren());
        value.x      = int16_t(std::clamp(parts[0].value, -256, 256));
        value.y      = int16_t(std::clamp(parts[1].value, -256, 256));
        value.blur   = uint16_t(std::clamp(parts[2].value, 0, 256));
        value.spread = int16_t(std::clamp(parts[3].value, -256, 256));

        if (pushed) (void)app.idManager.PopParent();
        app.EndVertical();
        app.guiStateManager.SetModified(modified);
        return modified;
    }
}
