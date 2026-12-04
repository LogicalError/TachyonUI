// Curves: evaluating them, the slopes each tangent mode works out, the presets, and the
// edits a CurveField makes (with their undo).

#include <gtest/gtest.h>

#include <gui_curves/gui_curve_types.h>
#include <gui_curves/gui_curves.h>

#include <cmath>
#include <limits>

namespace tachyon
{
    namespace
    {
        // A distinct, valid ID for a key.
        ID Id(uint64_t n)
        {
            ID id = ID::Invalid();
            id.value.integer = n << 8;
            return id;
        }

        curves::CurveKey Key(float time, float value, curves::CurveTangentMode mode = curves::CurveTangentMode::Auto, uint32_t id = 0)
        {
            return curves::CurveKey{ .stableID = id ? Id(id) : ID::Invalid(), .time = time, .value = value, .tangents = mode };
        }

        curves::CurveKey Linear(float time, float value)
        {
            return curves::CurveKey{ .time = time, .value = value, .interpolation = curves::CurveInterpolation::Linear };
        }

        curves::Curve Updated(std::vector<curves::CurveKey> keys)
        {
            curves::Curve curve{ .keys = std::move(keys) };
            curves::UpdateCurveTangents(curve);
            return curve;
        }

        // ---------------------------------------------------------------------
        // Evaluating
        // ---------------------------------------------------------------------

        TEST(Curve, NoKeysIsZeroAndOneKeyIsItsValue)
        {
            EXPECT_EQ(curves::EvaluateCurve(curves::Curve{}, 0.5f), 0.0f);
            const curves::Curve one = Updated({ Key(0.3f, 0.7f) });
            EXPECT_EQ(curves::EvaluateCurve(one, -10.0f), 0.7f);
            EXPECT_EQ(curves::EvaluateCurve(one, 0.3f), 0.7f);
            EXPECT_EQ(curves::EvaluateCurve(one, 10.0f), 0.7f);
        }

        // Linear goes straight to the next key, whatever the keys' slopes; the keys' own values
        // are hit exactly.
        TEST(Curve, LinearIsStraight)
        {
            curves::CurveKey a = Linear(0.0f, 0.0f);
            a.tangents = curves::CurveTangentMode::Free;
            a.outSlope = 9.0f;
            const curves::Curve curve = Updated({ a, Linear(1.0f, 2.0f), Linear(3.0f, 0.0f) });
            EXPECT_FLOAT_EQ(curves::EvaluateCurve(curve, 0.0f), 0.0f);
            EXPECT_FLOAT_EQ(curves::EvaluateCurve(curve, 0.25f), 0.5f) << "the slope doesn't bend it";
            EXPECT_FLOAT_EQ(curves::EvaluateCurve(curve, 1.0f), 2.0f);
            EXPECT_FLOAT_EQ(curves::EvaluateCurve(curve, 2.0f), 1.0f);
            EXPECT_FLOAT_EQ(curves::EvaluateCurve(curve, 3.0f), 0.0f);
        }

        // Constant holds the key's value up to the next key: a step.
        TEST(Curve, ConstantStepsHold)
        {
            curves::CurveKey a = Key(0.0f, 1.0f);
            a.interpolation = curves::CurveInterpolation::Constant;
            const curves::Curve curve = Updated({ a, Key(1.0f, 3.0f), Key(2.0f, 5.0f) });
            EXPECT_EQ(curves::EvaluateCurve(curve, 0.5f), 1.0f);
            EXPECT_EQ(curves::EvaluateCurve(curve, 0.999f), 1.0f);
            EXPECT_EQ(curves::EvaluateCurve(curve, 1.0f), 3.0f);
            EXPECT_GT(curves::EvaluateCurve(curve, 1.5f), 3.0f) << "the next key's own interpolation after it";
        }

        // Flat keys ease in and out: halfway at the middle, slow at the ends.
        TEST(Curve, FlatKeysEaseInAndOut)
        {
            const curves::Curve curve = Updated({ Key(0.0f, 0.0f, curves::CurveTangentMode::Flat), Key(1.0f, 1.0f, curves::CurveTangentMode::Flat) });
            EXPECT_FLOAT_EQ(curves::EvaluateCurve(curve, 0.5f), 0.5f);
            EXPECT_NEAR(curves::EvaluateCurve(curve, 0.25f), 0.15625f, 1e-5f);   // 3t^2 - 2t^3
            EXPECT_LT(curves::EvaluateCurve(curve, 0.1f), 0.1f);
        }

        // Each slope sets its own side: a steep start, a level end.
        TEST(Curve, SlopesShapeTheSegment)
        {
            curves::CurveKey a = Key(0.0f, 0.0f, curves::CurveTangentMode::Aligned);
            a.outSlope = 2.0f;
            curves::CurveKey b = Key(1.0f, 1.0f, curves::CurveTangentMode::Aligned);
            const curves::Curve curve = Updated({ a, b });
            EXPECT_NEAR(curves::EvaluateCurve(curve, 0.5f), 0.75f, 1e-5f);   // h10 * 2 + h01 = 0.25 + 0.5
            EXPECT_NEAR(curves::EvaluateCurve(curve, 0.01f), 0.02f, 1e-3f);
        }

        TEST(Curve, WrapModes)
        {
            curves::Curve curve = Updated({ Linear(1.0f, 0.0f), Linear(2.0f, 1.0f) });
            EXPECT_EQ(curves::EvaluateCurve(curve, 0.0f), 0.0f) << "clamp before";
            EXPECT_EQ(curves::EvaluateCurve(curve, 5.0f), 1.0f) << "clamp after";

            curve.preWrap = curve.postWrap = curves::CurveWrapMode::Loop;
            EXPECT_NEAR(curves::EvaluateCurve(curve, 2.25f), 0.25f, 1e-5f);
            EXPECT_NEAR(curves::EvaluateCurve(curve, 3.75f), 0.75f, 1e-5f);
            EXPECT_NEAR(curves::EvaluateCurve(curve, 0.25f), 0.25f, 1e-5f);
            EXPECT_NEAR(curves::EvaluateCurve(curve, -0.5f), 0.5f, 1e-5f);

            curve.preWrap = curve.postWrap = curves::CurveWrapMode::PingPong;
            EXPECT_NEAR(curves::EvaluateCurve(curve, 2.25f), 0.75f, 1e-5f) << "back down";
            EXPECT_NEAR(curves::EvaluateCurve(curve, 3.25f), 0.25f, 1e-5f) << "up again";
            EXPECT_NEAR(curves::EvaluateCurve(curve, 0.75f), 0.25f, 1e-5f) << "mirrored before";
            EXPECT_NEAR(curves::EvaluateCurve(curve, -0.25f), 0.75f, 1e-5f);

            curve.postWrap = curves::CurveWrapMode::Clamp;
            curve.preWrap  = curves::CurveWrapMode::Loop;
            EXPECT_EQ(curves::EvaluateCurve(curve, 9.0f), 1.0f) << "each end its own";
            EXPECT_NEAR(curves::EvaluateCurve(curve, 0.25f), 0.25f, 1e-5f);
        }

        TEST(Curve, BadTimesCountAsZero)
        {
            const curves::Curve curve = Updated({ Linear(0.0f, 2.0f), Linear(1.0f, 4.0f) });
            EXPECT_EQ(curves::EvaluateCurve(curve, std::numeric_limits<float>::quiet_NaN()), 2.0f);
            EXPECT_EQ(curves::EvaluateCurve(curve, std::numeric_limits<float>::infinity()), 2.0f);
        }

        // ---------------------------------------------------------------------
        // Tangents
        // ---------------------------------------------------------------------

        TEST(Curve, AutoIsTheSlopeBetweenTheNeighbors)
        {
            const curves::Curve curve = Updated({ Key(0.0f, 0.0f), Key(1.0f, 1.0f), Key(3.0f, 5.0f) });
            EXPECT_FLOAT_EQ(curve.keys[1].inSlope, 5.0f / 3.0f);
            EXPECT_FLOAT_EQ(curve.keys[1].outSlope, 5.0f / 3.0f);
            EXPECT_EQ(curve.keys[0].outSlope, 0.0f) << "an end key is level";
            EXPECT_EQ(curve.keys[2].inSlope, 0.0f);
        }

        // Auto doesn't overshoot: a peak stays level, and a slope is held to three times the
        // gentler side's.
        TEST(Curve, AutoDoesntOvershoot)
        {
            // Lopsided, so the slope between the neighbors isn't level by itself.
            const curves::Curve peak = Updated({ Key(0.0f, 0.0f), Key(1.0f, 1.0f), Key(3.0f, 0.5f) });
            EXPECT_EQ(peak.keys[1].outSlope, 0.0f);
            const curves::Curve trough = Updated({ Key(0.0f, 1.0f), Key(1.0f, 0.0f), Key(3.0f, 0.5f) });
            EXPECT_EQ(trough.keys[1].inSlope, 0.0f);

            // Rising steeply then barely: the auto slope (5.05) is held to 3 x 0.1.
            const curves::Curve held = Updated({ Key(0.0f, 0.0f), Key(1.0f, 10.0f), Key(2.0f, 10.1f) });
            EXPECT_NEAR(held.keys[1].outSlope, 0.3f, 1e-5f);
            EXPECT_EQ(held.keys[1].inSlope, held.keys[1].outSlope);
            // Gently: the plain auto slope.
            const curves::Curve gentle = Updated({ Key(0.0f, 0.0f), Key(1.0f, 1.0f), Key(2.0f, 2.5f) });
            EXPECT_NEAR(gentle.keys[1].outSlope, 1.25f, 1e-5f);
            // Falling: held the same way.
            const curves::Curve falling = Updated({ Key(0.0f, 10.1f), Key(1.0f, 10.0f), Key(2.0f, 0.0f) });
            EXPECT_NEAR(falling.keys[1].outSlope, -0.3f, 1e-5f);
        }

        // Flat is level; Aligned keeps one slope, the leaving one, both sides; Free keeps each
        // side's own.
        TEST(Curve, FlatAlignedAndFree)
        {
            curves::CurveKey flat = Key(1.0f, 1.0f, curves::CurveTangentMode::Flat);
            flat.inSlope = 4.0f;
            curves::CurveKey aligned = Key(2.0f, 0.0f, curves::CurveTangentMode::Aligned);
            aligned.inSlope = 1.0f;
            aligned.outSlope = -3.0f;
            curves::CurveKey free = Key(3.0f, 2.0f, curves::CurveTangentMode::Free);
            free.inSlope = 7.0f;
            free.outSlope = -2.0f;
            const curves::Curve curve = Updated({ Key(0.0f, 0.0f), flat, aligned, free, Key(4.0f, 0.0f) });
            EXPECT_EQ(curve.keys[1].inSlope, 0.0f);
            EXPECT_EQ(curve.keys[1].outSlope, 0.0f);
            EXPECT_EQ(curve.keys[2].inSlope, -3.0f) << "one slope, the leaving one";
            EXPECT_EQ(curve.keys[2].outSlope, -3.0f);
            EXPECT_EQ(curve.keys[3].inSlope, 7.0f) << "each its own";
            EXPECT_EQ(curve.keys[3].outSlope, -2.0f);
        }

        TEST(Curve, MakeCurveSortsAndWorksOutTheSlopes)
        {
            const float2 points[] = { { 1.0f, 1.0f }, { 0.0f, 0.0f }, { 2.0f, 4.0f } };
            const curves::Curve curve = curves::MakeCurve(points);
            ASSERT_EQ(curve.keys.size(), 3u);
            EXPECT_EQ(curve.keys[0].time, 0.0f);
            EXPECT_EQ(curve.keys[2].time, 2.0f);
            EXPECT_FLOAT_EQ(curve.keys[1].outSlope, 2.0f);
        }

        TEST(Curve, ThePresets)
        {
            const auto presets = curves::DefaultCurvePresets();
            ASSERT_EQ(presets.size(), 7u);
            EXPECT_EQ(presets[0].name, "Constant");
            EXPECT_EQ(curves::EvaluateCurve(presets[0].curve, 0.5f), 1.0f);
            EXPECT_FLOAT_EQ(curves::EvaluateCurve(presets[1].curve, 0.3f), 0.3f) << "linear";
            EXPECT_FLOAT_EQ(curves::EvaluateCurve(presets[2].curve, 0.3f), 0.7f) << "linear, falling";
            EXPECT_LT(curves::EvaluateCurve(presets[3].curve, 0.5f), 0.5f) << "ease in starts slow";
            EXPECT_GT(curves::EvaluateCurve(presets[4].curve, 0.5f), 0.5f) << "ease out starts fast";
            EXPECT_FLOAT_EQ(curves::EvaluateCurve(presets[5].curve, 0.5f), 0.5f);
            EXPECT_FLOAT_EQ(curves::EvaluateCurve(presets[6].curve, 0.25f), 1.0f - 0.15625f);
            for (const curves::CurvePreset& preset : presets)
            {
                EXPECT_EQ(preset.curve.keys.front().time, 0.0f) << preset.name;
                EXPECT_EQ(preset.curve.keys.back().time, 1.0f) << preset.name;
            }
        }

        // ---------------------------------------------------------------------
        // Edits
        // ---------------------------------------------------------------------

        class CurveEdits : public ::testing::Test
        {
        protected:
            curves::CurveView view;
            std::vector<curves::CurveEdit> edits;
            uint32_t nextID = 100;

            void SetUp() override
            {
                view.channels = { curves::CurveChannel{ .name = "R", .color = curves::CurveChannelColor::Red,
                                                .curve = Updated({ Key(0.0f, 0.0f, curves::CurveTangentMode::Auto, 1),
                                                                   Key(0.5f, 0.8f, curves::CurveTangentMode::Auto, 2),
                                                                   Key(1.0f, 1.0f, curves::CurveTangentMode::Auto, 3) }) },
                                  curves::CurveChannel{ .name = "G", .color = curves::CurveChannelColor::Green,
                                                .curve = Updated({ Key(0.0f, 1.0f, curves::CurveTangentMode::Auto, 4),
                                                                   Key(1.0f, 0.0f, curves::CurveTangentMode::Auto, 5) }) } };
                view.onEdit = [this](const curves::CurveEdit& edit) { edits.push_back(edit); };
            }
            ID Make() { return Id(nextID++); }
        };

        TEST_F(CurveEdits, AddingAKey)
        {
            const ID key = Make();
            const curves::CurveEdit add = curves::AddCurveKeyEdit(view, 1, 0.25f, 0.6f, key);
            ASSERT_EQ(add.changes.size(), 1u);
            EXPECT_EQ(add.changes[0].channel, 1);
            curves::CommitCurveEdit(view, add);
            ASSERT_EQ(edits.size(), 1u);
            EXPECT_EQ(view.revision, 1u);
            const auto& keys = view.channels[1].curve.keys;
            ASSERT_EQ(keys.size(), 3u);
            EXPECT_EQ(keys[1].stableID, key) << "in time order";
            EXPECT_EQ(keys[1].value, 0.6f);

            curves::ApplyCurveEdit(view, add, /*undo*/ true);
            EXPECT_EQ(view.channels[1].curve.keys.size(), 2u);
            curves::ApplyCurveEdit(view, add);
            EXPECT_EQ(view.channels[1].curve.keys.size(), 3u);

            EXPECT_TRUE(curves::AddCurveKeyEdit(view, 1, 0.25f + 1e-6f, 0.1f, Make()).empty()) << "one there already";
            EXPECT_TRUE(curves::AddCurveKeyEdit(view, 5, 0.3f, 0.1f, Make()).empty());
            EXPECT_TRUE(curves::AddCurveKeyEdit(view, -1, 0.3f, 0.1f, Make()).empty());
            view.channels[0].visible = false;
            EXPECT_TRUE(curves::AddCurveKeyEdit(view, 0, 0.3f, 0.1f, Make()).empty()) << "a hidden channel";
        }

        // A key is kept in the range's time; in its values too with clampValues.
        TEST_F(CurveEdits, AddedKeysStayInTheRange)
        {
            EXPECT_TRUE(curves::AddCurveKeyEdit(view, 1, 3.0f, 5.0f, Make()).empty()) << "held to 1, where there's a key";
            EXPECT_EQ(curves::AddCurveKeyEdit(view, 1, 0.75f, 5.0f, Make()).changes[0].to.keys[1].value, 5.0f) << "values free";
            view.clampValues = true;
            EXPECT_EQ(curves::AddCurveKeyEdit(view, 1, 0.75f, 5.0f, Make()).changes[0].to.keys[1].value, 1.0f);
            EXPECT_EQ(curves::AddCurveKeyEdit(view, 1, 0.75f, -5.0f, Make()).changes[0].to.keys[1].value, 0.0f);
            view.range = { -2.0f, 2.0f, -1.0f, 3.0f };
            EXPECT_EQ(curves::AddCurveKeyEdit(view, 1, -3.0f, 0.5f, Make()).changes[0].to.keys.front().time, -2.0f);
            EXPECT_EQ(curves::AddCurveKeyEdit(view, 1, 3.0f, 0.5f, Make()).changes[0].to.keys.back().time, 2.0f);
            EXPECT_EQ(curves::AddCurveKeyEdit(view, 1, 0.25f, 5.0f, Make()).changes[0].to.keys[1].value, 3.0f);
        }

        // With fps set, an added key lands on the frame nearest.
        TEST_F(CurveEdits, AddedKeysLandOnFrames)
        {
            view.fps = 10.0f;
            EXPECT_FLOAT_EQ(curves::AddCurveKeyEdit(view, 1, 0.43f, 0.5f, Make()).changes[0].to.keys[1].time, 0.4f);
            EXPECT_FLOAT_EQ(curves::SnapToFrame(view, 0.46f), 0.5f);
            EXPECT_TRUE(curves::AddCurveKeyEdit(view, 1, 0.04f, 0.5f, Make()).empty()) << "frame 0, where there's a key";
            view.fps = 0.0f;
            EXPECT_EQ(curves::SnapToFrame(view, 0.46f), 0.46f);
        }

        // The selected keys go from every channel; what's gone isn't selected any more.
        TEST_F(CurveEdits, DeletingTheSelectedKeys)
        {
            view.selectedKeys = { Id(2), Id(5) };
            const curves::CurveEdit edit = curves::DeleteSelectedCurveKeysEdit(view);
            ASSERT_EQ(edit.changes.size(), 2u);
            curves::CommitCurveEdit(view, edit);
            EXPECT_EQ(view.channels[0].curve.keys.size(), 2u);
            EXPECT_EQ(view.channels[1].curve.keys.size(), 1u);
            EXPECT_TRUE(view.selectedKeys.empty());
            curves::ApplyCurveEdit(view, edit, true);
            EXPECT_EQ(view.channels[0].curve.keys.size(), 3u);
            EXPECT_TRUE(curves::DeleteSelectedCurveKeysEdit(view).empty()) << "nothing selected";
        }

        TEST_F(CurveEdits, TangentModes)
        {
            view.selectedKeys = { Id(2) };
            curves::CommitCurveEdit(view, curves::SetCurveTangentModeEdit(view, curves::CurveTangentMode::Flat));
            EXPECT_EQ(view.channels[0].curve.keys[1].tangents, curves::CurveTangentMode::Flat);
            EXPECT_EQ(view.channels[0].curve.keys[1].outSlope, 0.0f);
            EXPECT_EQ(view.channels[0].curve.keys[0].tangents, curves::CurveTangentMode::Auto) << "only the selected";
            EXPECT_TRUE(curves::SetCurveTangentModeEdit(view, curves::CurveTangentMode::Flat).empty()) << "already";

            // Free from another mode: each side keeps the slope it had.
            curves::CommitCurveEdit(view, curves::SetCurveTangentModeEdit(view, curves::CurveTangentMode::Auto));
            const float slope = view.channels[0].curve.keys[1].outSlope;
            curves::CommitCurveEdit(view, curves::SetCurveTangentModeEdit(view, curves::CurveTangentMode::Free));
            EXPECT_EQ(view.channels[0].curve.keys[1].tangents, curves::CurveTangentMode::Free);
            EXPECT_EQ(view.channels[0].curve.keys[1].inSlope, slope);
            EXPECT_EQ(view.channels[0].curve.keys[1].outSlope, slope);
        }

        // The interpolation of the selected keys' segments to the next key.
        TEST_F(CurveEdits, Interpolation)
        {
            view.selectedKeys = { Id(1), Id(4) };
            curves::CommitCurveEdit(view, curves::SetCurveInterpolationEdit(view, curves::CurveInterpolation::Constant));
            EXPECT_EQ(view.channels[0].curve.keys[0].interpolation, curves::CurveInterpolation::Constant);
            EXPECT_EQ(view.channels[1].curve.keys[0].interpolation, curves::CurveInterpolation::Constant) << "on every channel";
            EXPECT_EQ(view.channels[0].curve.keys[1].interpolation, curves::CurveInterpolation::Bezier) << "only the selected";
            EXPECT_EQ(curves::EvaluateCurve(view.channels[0].curve, 0.4f), 0.0f) << "a step";
            EXPECT_TRUE(curves::SetCurveInterpolationEdit(view, curves::CurveInterpolation::Constant).empty()) << "already";
            ASSERT_EQ(edits.size(), 1u);
            curves::ApplyCurveEdit(view, edits[0], /*undo*/ true);
            EXPECT_EQ(view.channels[0].curve.keys[0].interpolation, curves::CurveInterpolation::Bezier);
        }

        // A preset is stretched over the range, its slopes with it, with new keys.
        TEST_F(CurveEdits, APresetStretchedOverTheRange)
        {
            view.range = { 0.0f, 2.0f, 10.0f, 14.0f };
            view.channels[1].curve.postWrap = curves::CurveWrapMode::Loop;
            const curves::CurvePreset& easeOut = curves::DefaultCurvePresets()[4];
            const curves::CurveEdit edit = curves::ApplyCurvePresetEdit(view, 1, easeOut, [this] { return Make(); });
            ASSERT_EQ(edit.changes.size(), 1u);
            const curves::Curve& to = edit.changes[0].to;
            ASSERT_EQ(to.keys.size(), 2u);
            EXPECT_EQ(to.keys[0].time, 0.0f);
            EXPECT_EQ(to.keys[1].time, 2.0f);
            EXPECT_EQ(to.keys[0].value, 10.0f);
            EXPECT_EQ(to.keys[1].value, 14.0f);
            EXPECT_FLOAT_EQ(to.keys[0].outSlope, 2.0f * 4.0f / 2.0f) << "the slope stretched too";
            EXPECT_EQ(to.keys[0].stableID, Id(100));
            EXPECT_EQ(to.keys[1].stableID, Id(101));
            EXPECT_EQ(to.postWrap, curves::CurveWrapMode::Loop) << "the wrap modes stay";
            EXPECT_TRUE(curves::ApplyCurvePresetEdit(view, 7, easeOut, [this] { return Make(); }).empty());
        }

        TEST_F(CurveEdits, WrapModes)
        {
            curves::CommitCurveEdit(view, curves::SetCurveWrapEdit(view, 0, curves::CurveWrapMode::PingPong, curves::CurveWrapMode::Loop));
            EXPECT_EQ(view.channels[0].curve.preWrap, curves::CurveWrapMode::PingPong);
            EXPECT_EQ(view.channels[0].curve.postWrap, curves::CurveWrapMode::Loop);
            EXPECT_EQ(view.channels[1].curve.preWrap, curves::CurveWrapMode::Clamp);
            EXPECT_TRUE(curves::SetCurveWrapEdit(view, 0, curves::CurveWrapMode::PingPong, curves::CurveWrapMode::Loop).empty());
            EXPECT_TRUE(curves::SetCurveWrapEdit(view, 2, curves::CurveWrapMode::Loop, curves::CurveWrapMode::Loop).empty());
        }

        TEST_F(CurveEdits, AnEmptyEditIsntCommitted)
        {
            curves::CommitCurveEdit(view, curves::CurveEdit{});
            EXPECT_TRUE(edits.empty());
            EXPECT_EQ(view.revision, 0u);
        }
    }
}
