// ColorField: swatch button + anchored color-picker popup (mock window backend).
// The open picker is detected by walking storage for the picker style.

#include <gtest/gtest.h>

#include "headless_gui_app.h"

#include <gui_core/elements/gui_element_storage.h>
#include <gui_color/gui_color.h>

#include <vector>

namespace tachyon
{
    using GUITest::HeadlessGUIApp;

    namespace
    {
        class ColorFieldTest : public ::testing::Test
        {
        protected:
            HeadlessGUIApp app;
            color::Context colorContext;
            tachyon::color4f   color{ 0.2f, 0.4f, 0.8f, 1.0f };

            void SetUp() override { ASSERT_TRUE(app.Initialize()); }
            void TearDown() override { app.Cleanup(); }

            void EmitField()
            {
                app.BeginRootWindow();
                color::ColorField(app, colorContext, color, /*allowHDR*/false,
                               tachyon::LayoutOverride{}.Size(120, 24));
                app.EndRootWindow();
            }

            // First element rect carrying `style` (unique to the swatch / picker).
            tachyon::IntRect FirstRectWithStyle(tachyon::StyleRef style) const
            {
                for (uint32_t d = 0; d < app.elementStorage.NumberOfDepthLevels(); d++)
                {
                    const uint32_t count = app.elementStorage.DepthSizeOf(d);
                    for (uint32_t i = 0; i < count; i++)
                    {
                        tachyon::ElementRef ref{ d, i };
                        if (!app.elementStorage.IsValidRef(ref)) continue;
                        if (app.elementStorage.GetElementUnsafe(ref).styleRef != style) continue;
                        if (const auto* rp = app.elementStorage.GetElementRectPtr(ref))
                            return rp->rect;
                    }
                }
                return {};
            }

            bool HasStyle(tachyon::StyleRef style) const
            {
                return FirstRectWithStyle(style).w > 0 || FirstRectWithStyle(style).h > 0;
            }

            bool PickerOpen()  { return HasStyle(color::GetStyles(app, colorContext).colorPickerStyleRef); }
            tachyon::IntRect Swatch() { return FirstRectWithStyle(color::GetStyles(app, colorContext).colorSwatchStyleRef); }

            void ClickSwatch()
            {
                const auto s = Swatch();
                const tachyon::int2 c{ s.x + s.w / 2, s.y + s.h / 2 };
                app.InjectMouseMove(c);
                app.InjectMouseDown(c);
                app.InjectMouseUp(c);
            }
        };

        TEST_F(ColorFieldTest, RendersSwatch)
        {
            app.Frame([&] { EmitField(); });
            const auto s = Swatch();
            EXPECT_GT(s.w, 0);
            EXPECT_GT(s.h, 0);
            EXPECT_FALSE(PickerOpen()) << "picker is closed until the swatch is clicked";
        }

        // The swatch's color style must be one slot updated in place; a new style per
        // frame leaks slots and wraps the gradient atlas refcount.
        TEST_F(ColorFieldTest, RepeatedFramesDoNotLeakColorStyles)
        {
            // Warm up: the first frames may legitimately create slots.
            for (int i = 0; i < 3; ++i)
                app.Frame([&] { EmitField(); });
            const size_t baseline = app.styleManager.VisualColorStyleCount();

            for (int i = 0; i < 16; ++i)
                app.Frame([&] { EmitField(); });

            EXPECT_EQ(app.styleManager.VisualColorStyleCount(), baseline)
                << "each frame must reuse the swatch's color-style slot, not allocate a new one";
        }

        // A grey in HSL has no hue: the strip still sets one, and the square then colors with it.
        TEST_F(ColorFieldTest, AGreysHueStripStillSetsTheHue)
        {
            color = { 0.5f, 0.5f, 0.5f, 1.0f };
            app.Frame([&] { EmitField(); });
            ClickSwatch();
            app.Frame([&] { EmitField(); });
            app.Frame([&] { EmitField(); });
            ASSERT_TRUE(PickerOpen());
            auto& cp = colorContext.picker;
            cp.activeSpace = tachyon::ColorSpace::HSL;
            app.Frame([&] { EmitField(); });

            auto drag = [&](tachyon::IntRect r, float fx, float fy) {
                const tachyon::int2 at{ r.x + int(fx * float(r.w)), r.y + int(fy * float(r.h)) };
                app.mouseWindow = cp.windowID;
                app.InjectMouseMove(at);
                app.InjectMouseDown(at);
                app.Frame([&] { EmitField(); });
                app.InjectMouseUp(at);
                app.Frame([&] { EmitField(); });
                app.mouseWindow = tachyon::ID::Invalid();
            };
            drag(FirstRectWithStyle(color::GetStyles(app, colorContext).colorPickerStripStyleRef), 0.5f, 1.0f / 3.0f);   // green
            EXPECT_NEAR(cp.spaceHue, 1.0f / 3.0f, 0.02f) << "kept though the color is still grey";
            drag(FirstRectWithStyle(color::GetStyles(app, colorContext).colorPickerSquareStyleRef), 0.9f, 0.5f);
            EXPECT_GT(cp.s, 0.3f) << "the square gave it color";
            EXPECT_NEAR(cp.h, 1.0f / 3.0f, 0.03f) << "in the hue the strip set";
        }

        TEST_F(ColorFieldTest, ClickSwatchOpensPicker)
        {
            app.Frame([&] { EmitField(); });
            ASSERT_FALSE(PickerOpen());

            ClickSwatch();
            app.Frame([&] { EmitField(); }); // dispatch the click
            app.Frame([&] { EmitField(); }); // picker popup lays out

            EXPECT_TRUE(PickerOpen()) << "clicking the swatch opens the picker popup";
        }

        TEST_F(ColorFieldTest, ClickSwatchAgainClosesPicker)
        {
            app.Frame([&] { EmitField(); });
            ClickSwatch();
            app.Frame([&] { EmitField(); });
            app.Frame([&] { EmitField(); });
            ASSERT_TRUE(PickerOpen());

            ClickSwatch();
            app.Frame([&] { EmitField(); });
            app.Frame([&] { EmitField(); });

            EXPECT_FALSE(PickerOpen()) << "clicking the swatch again closes the picker";
        }

        TEST_F(ColorFieldTest, BoundValueSurvivesOpenClose)
        {
            const tachyon::color4f original = color;
            app.Frame([&] { EmitField(); });
            ClickSwatch();
            app.Frame([&] { EmitField(); });
            app.Frame([&] { EmitField(); });
            ClickSwatch();
            app.Frame([&] { EmitField(); });
            app.Frame([&] { EmitField(); });

            // Opening and closing the picker without interacting must not
            // mutate the bound value.
            EXPECT_FLOAT_EQ(color.r, original.r);
            EXPECT_FLOAT_EQ(color.g, original.g);
            EXPECT_FLOAT_EQ(color.b, original.b);
            EXPECT_FLOAT_EQ(color.a, original.a);
        }

        // Opening the picker on an HDR colour must not change it: the picker
        // edits hue/saturation/value with the over-range part as brightness.
        TEST_F(ColorFieldTest, OpeningPickerKeepsHdrColor)
        {
            color = tachyon::color4f{ 2.0f, 1.0f, 0.5f, 1.0f };
            auto emitHdr = [&] {
                app.BeginRootWindow();
                color::ColorField(app, colorContext, color, /*allowHDR*/true, tachyon::LayoutOverride{}.Size(120, 24));
                app.EndRootWindow();
            };
            app.Frame(emitHdr);
            ClickSwatch();
            app.Frame(emitHdr);
            app.Frame(emitHdr);
            ASSERT_TRUE(PickerOpen());

            EXPECT_NEAR(color.r, 2.0f, 1e-3f);
            EXPECT_NEAR(color.g, 1.0f, 1e-3f);
            EXPECT_NEAR(color.b, 0.5f, 1e-3f);
        }

        // ---- GradientField ----

        class GradientFieldTest : public ::testing::Test
        {
        protected:
            HeadlessGUIApp app;
            color::Context colorContext;
            tachyon::Gradient  a, b;

            void SetUp() override
            {
                ASSERT_TRUE(app.Initialize());
                a.AddStop(tachyon::color4f{ 1, 0, 0, 1 }, 0.0f);
                a.AddStop(tachyon::color4f{ 0, 0, 1, 1 }, 1.0f);
                b.AddStop(tachyon::color4f{ 0, 1, 0, 1 }, 0.0f);
                b.AddStop(tachyon::color4f{ 1, 1, 0, 1 }, 1.0f);
            }
            void TearDown() override { app.Cleanup(); }

            void EmitFields()
            {
                app.BeginRootWindow();
                color::GradientField(app, colorContext, a, tachyon::LayoutOverride{}.Size(120, 24));
                color::GradientField(app, colorContext, b, tachyon::LayoutOverride{}.Size(120, 24));
                app.EndRootWindow();
            }

            // Swatch rects in emission order.
            std::vector<tachyon::IntRect> Swatches()
            {
                std::vector<tachyon::IntRect> out;
                for (uint32_t d = 0; d < app.elementStorage.NumberOfDepthLevels(); d++)
                    for (uint32_t i = 0; i < app.elementStorage.DepthSizeOf(d); i++)
                    {
                        tachyon::ElementRef ref{ d, i };
                        if (!app.elementStorage.IsValidRef(ref)) continue;
                        if (app.elementStorage.GetElementUnsafe(ref).styleRef != color::GetStyles(app, colorContext).gradientSwatchStyleRef) continue;
                        if (const auto* rp = app.elementStorage.GetElementRectPtr(ref)) out.push_back(rp->rect);
                    }
                return out;
            }
        };

        // Only the field whose swatch was clicked owns the editor: with two fields on screen the
        // other one's gradient must not be overwritten by the open editor's working copy.
        TEST_F(GradientFieldTest, OpeningOneFieldsEditorLeavesTheOtherFieldAlone)
        {
            const tachyon::Gradient aBefore = a, bBefore = b;
            app.Frame([&] { EmitFields(); });
            const auto swatches = Swatches();
            ASSERT_EQ(swatches.size(), 2u);

            const tachyon::int2 c{ swatches[0].x + swatches[0].w / 2, swatches[0].y + swatches[0].h / 2 };
            app.InjectMouseMove(c);
            app.InjectMouseDown(c);
            app.InjectMouseUp(c);
            for (int i = 0; i < 4; i++) app.Frame([&] { EmitFields(); });

            EXPECT_TRUE(b == bBefore) << "the second field's gradient was overwritten by the first field's editor";
            EXPECT_TRUE(a == aBefore) << "opening the editor must not change the edited gradient";
        }

        // ---- Two ColorFields ----

        class TwoColorFieldsTest : public ::testing::Test
        {
        protected:
            HeadlessGUIApp app;
            color::Context colorContext;
            tachyon::color4f   a{ 1.0f, 0.0f, 0.0f, 1.0f };
            tachyon::color4f   b{ 0.0f, 0.0f, 1.0f, 1.0f };
            tachyon::color4b   bytes{ 200, 40, 10, 255 };

            void SetUp() override { ASSERT_TRUE(app.Initialize()); }
            void TearDown() override { app.Cleanup(); }

            void EmitFields()
            {
                app.BeginRootWindow();
                color::ColorField(app, colorContext, a, /*allowHDR*/false, tachyon::LayoutOverride{}.Size(120, 24));
                color::ColorField(app, colorContext, b, /*allowHDR*/false, tachyon::LayoutOverride{}.Size(120, 24));
                color::ColorField(app, colorContext, bytes, tachyon::LayoutOverride{}.Size(120, 24));
                app.EndRootWindow();
            }

            std::vector<tachyon::IntRect> RectsWithStyle(tachyon::StyleRef style) const
            {
                std::vector<tachyon::IntRect> out;
                for (uint32_t d = 0; d < app.elementStorage.NumberOfDepthLevels(); d++)
                    for (uint32_t i = 0; i < app.elementStorage.DepthSizeOf(d); i++)
                    {
                        tachyon::ElementRef ref{ d, i };
                        if (!app.elementStorage.IsValidRef(ref)) continue;
                        if (app.elementStorage.GetElementUnsafe(ref).styleRef != style) continue;
                        if (const auto* rp = app.elementStorage.GetElementRectPtr(ref)) out.push_back(rp->rect);
                    }
                return out;
            }

            void ClickSwatch(size_t index)
            {
                const auto swatches = RectsWithStyle(color::GetStyles(app, colorContext).colorSwatchStyleRef);
                ASSERT_EQ(swatches.size(), 3u);
                const auto& s = swatches[index];
                const tachyon::int2 c{ s.x + s.w / 2, s.y + s.h / 2 };
                app.InjectMouseMove(c);
                app.InjectMouseDown(c);
                app.InjectMouseUp(c);
                for (int i = 0; i < 4; i++) app.Frame([&] { EmitFields(); });
            }
        };

        // Only the clicked field owns the picker; the others keep their colors.
        TEST_F(TwoColorFieldsTest, OpeningOnePickerLeavesTheOtherFieldsAlone)
        {
            const tachyon::color4f aBefore = a, bBefore = b;
            app.Frame([&] { EmitFields(); });
            ClickSwatch(0);

            EXPECT_EQ(RectsWithStyle(color::GetStyles(app, colorContext).colorPickerStyleRef).size(), 1u) << "exactly one picker popup";
            EXPECT_TRUE(b == bBefore) << "the second field was overwritten by the first field's picker";
            EXPECT_TRUE(a == aBefore) << "opening the picker must not change the edited color";
        }

        // The byte-color overload converts through a temporary; opening its
        // picker must start from the bound color, not from a dead stack slot.
        TEST_F(TwoColorFieldsTest, ByteColorPickerStartsFromTheBoundColor)
        {
            const tachyon::color4b before = bytes;
            app.Frame([&] { EmitFields(); });
            ClickSwatch(2);

            EXPECT_EQ(RectsWithStyle(color::GetStyles(app, colorContext).colorPickerStyleRef).size(), 1u);
            EXPECT_EQ(bytes.r, before.r);
            EXPECT_EQ(bytes.g, before.g);
            EXPECT_EQ(bytes.b, before.b);
            EXPECT_EQ(bytes.a, before.a);
        }

    } // namespace
}
