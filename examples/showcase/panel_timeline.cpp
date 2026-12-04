#include "application.h"
#include <gui_curves/gui_curves.h>

#include <algorithm>
#include <cmath>
#include <memory>

//
// The Timeline panel: the timeline editor with tracks of keys, a sound and events. The Curves
// panel: the sphere's animation curves, on the timeline's playhead. Each panel of either kind
// shows them with a view of its own: its zoom, its selection.
//

namespace tachyon
{

    void Application::SeedAnimation()
    {
        animationSeeded = true;
        app_controls::TimelineData& view = animation;
        view.duration  = 8.0f;
        view.fps       = 30.0f;
        view.loopRange = { 1.0f, 6.0f };
        view.playback.loop = true;

        auto group = [this](const char* name, color4f color, bool expanded = true) {
            return app_controls::TimelineTrack{ .stableID = idManager.CreateStaticID(), .name = name, .kind = app_controls::TimelineTrackKind::Group,
                                  .expanded = expanded, .color = color };
        };
        auto property = [this](const char* name, std::initializer_list<float> times) {
            app_controls::TimelineTrack track{ .stableID = idManager.CreateStaticID(), .name = name, .kind = app_controls::TimelineTrackKind::Property, .depth = 1 };
            for (const float t : times)
                track.keys.push_back({ idManager.CreateStaticID(), t });
            return track;
        };

        view.tracks.push_back(group("Sphere", { 0.42f, 0.61f, 1.0f, 1.0f }));
        view.tracks.push_back(property("Position", { 0.0f, 1.0f, 2.5f, 4.0f, 6.0f }));
        view.tracks.push_back(property("Rotation", { 0.0f, 3.0f, 6.0f }));
        view.tracks.push_back(property("Scale", { 2.0f, 5.0f }));
        view.tracks.push_back(group("Camera", { 0.66f, 0.55f, 1.0f, 1.0f }));
        view.tracks.push_back(property("Field of view", { 1.0f, 4.5f }));
        view.tracks.push_back(group("Light", { 0.9f, 0.71f, 0.33f, 1.0f }, /*expanded*/ false));
        view.tracks.push_back(property("Intensity", { 0.5f, 3.5f, 7.0f }));

        // A sound with a made-up waveform: louder and quieter stretches, and some noise.
        app_controls::TimelineClip clip{ .start = 0.4f, .length = 7.0f };
        for (int i = 0; i < 400; ++i)
        {
            const float swell = 0.35f + 0.65f * std::fabs(std::sin(float(i) * 0.018f));
            const float noise = std::fmod(std::fabs(std::sin(float(i) * 12.9898f) * 43758.5453f), 1.0f);
            clip.peaks.push_back(std::min(0.95f, (0.25f + 0.75f * noise) * swell));
        }
        view.tracks.push_back(app_controls::TimelineTrack{ .stableID = idManager.CreateStaticID(), .name = "music.wav",
                                             .kind = app_controls::TimelineTrackKind::Audio, .clip = std::move(clip) });

        app_controls::TimelineTrack events{ .stableID = idManager.CreateStaticID(), .name = "Events", .kind = app_controls::TimelineTrackKind::Events };
        events.events.push_back({ idManager.CreateStaticID(), 1.5f, "Spawn" });
        events.events.push_back({ idManager.CreateStaticID(), 5.2f, "Explode" });
        view.tracks.push_back(std::move(events));

        // Each change goes on the app's undo history, which gives back the IDs of what it took
        // away once it can no longer be undone.
        view.onEdit = [this](const app_controls::TimelineEdit& edit)
        {
            const auto shared = std::make_shared<const app_controls::TimelineEdit>(edit);
            commandManager.History().Push({ .description = "Edit animation",
                .undo = [this, shared] { app_controls::ApplyTimelineEdit(animation, *shared, /*undo*/ true); },
                .redo = [this, shared] { app_controls::ApplyTimelineEdit(animation, *shared, /*undo*/ false); },
                .drop = [this, shared](bool undone) { app_controls::ReleaseTimelineEditIDs(idManager, *shared, undone); } });
            commandManager.History().EndMerge();
        };
        SeedAnimationCurves();
    }

    void Application::SetUpTimelineView(app_controls::TimelineViewState& view)
    {
        if (!animationSeeded)
            SeedAnimation();
        view.selectedTrack = animation.tracks[1].stableID;
        // "+": a property in the selected track's group (or at the end).
        app_controls::TimelineViewState* shown = &view;
        view.onAddTrack = [this, shown]
        {
            int at = (int)animation.tracks.size(), depth = 0;
            for (int t = 0; t < (int)animation.tracks.size(); ++t)
                if (animation.tracks[size_t(t)].stableID == shown->selectedTrack)
                {
                    const app_controls::TimelineTrack& selected = animation.tracks[size_t(t)];
                    const int group = selected.kind == app_controls::TimelineTrackKind::Group ? t : -1;
                    if (group >= 0)
                    {
                        at = group + 1 + (int)app_controls::TracksInGroup(animation, group).size();
                        depth = selected.depth + 1;
                    }
                    else
                    {
                        at = t + 1;
                        depth = selected.depth;
                    }
                }
            app_controls::TimelineTrack track{ .stableID = idManager.CreateStaticID(), .name = "New property",
                                 .kind = app_controls::TimelineTrackKind::Property, .depth = depth };
            shown->selectedTrack = track.stableID;
            app_controls::CommitTimelineEdit(animation, app_controls::AddTrackEdit(animation, std::move(track), at));
        };
        view.onTrackContextMenu = [this, shown](int track)
        {
            MenuItem("Key at the playhead", [this, track] {
                app_controls::CommitTimelineEdit(animation, app_controls::AddKeyEdit(animation, track, animation.playback.time, idManager.CreateStaticID()));
            });
            MenuItem("Delete the selected keys", [this, shown] { app_controls::CommitTimelineEdit(animation, app_controls::DeleteSelectedKeysEdit({ animation, *shown })); });
            MenuSeparator();
            MenuItem("Delete track", [this, track] { app_controls::CommitTimelineEdit(animation, app_controls::RemoveTrackEdit(animation, track)); });
        };
    }

    void Application::SeedAnimationCurves()
    {
        curves::CurveData& view = animationCurves;
        view.fps = animation.fps;
        view.range = { 0.0f, animation.duration, -2.0f, 4.0f };
        auto channel = [this](const char* path, const char* name, curves::CurveChannelColor color, std::initializer_list<float2> points) {
            curves::CurveChannel c{ .name = name, .path = path, .color = color,
                            .curve = curves::MakeCurve(std::span<const float2>(points.begin(), points.size())) };
            for (curves::CurveKey& k : c.curve.keys)
                k.stableID = idManager.CreateStaticID();
            return c;
        };
        // The keys on the Timeline's Position, Rotation and Scale tracks, with values.
        view.channels = {
            channel("Sphere/Position", "X", curves::CurveChannelColor::Red,   { { 0.0f, 0.0f }, { 1.0f, 1.5f }, { 2.5f, -1.0f }, { 4.0f, 0.5f }, { 6.0f, 0.0f } }),
            channel("Sphere/Position", "Y", curves::CurveChannelColor::Green, { { 0.0f, 0.0f }, { 1.0f, 2.0f }, { 2.5f, 0.0f }, { 4.0f, 1.2f }, { 6.0f, 0.0f } }),
            channel("Sphere/Position", "Z", curves::CurveChannelColor::Blue,  { { 0.0f, -1.0f }, { 2.5f, 0.5f }, { 6.0f, -1.0f } }),
            channel("Sphere/Rotation", "Y", curves::CurveChannelColor::Green, { { 0.0f, 0.0f }, { 3.0f, 1.8f }, { 6.0f, 3.6f } }),
            channel("Sphere/Scale", "Uniform", curves::CurveChannelColor::Value, { { 2.0f, 1.0f }, { 5.0f, 1.6f } }) };
        // The rotation turns at an even rate; the scale pops.
        for (curves::CurveKey& k : view.channels[3].curve.keys)
            k.interpolation = curves::CurveInterpolation::Linear;
        view.channels[4].curve.keys[0].interpolation = curves::CurveInterpolation::Constant;
        for (curves::CurveChannel& c : view.channels)
            curves::UpdateCurveTangents(c.curve);

        view.onEdit = [this](const curves::CurveEdit& edit)
        {
            const auto shared = std::make_shared<const curves::CurveEdit>(edit);
            commandManager.History().Push({ .description = "Edit curves",
                .undo = [this, shared] { curves::ApplyCurveEdit(animationCurves, *shared, /*undo*/ true); },
                .redo = [this, shared] { curves::ApplyCurveEdit(animationCurves, *shared, /*undo*/ false); },
                .drop = [this, shared](bool undone) { curves::ReleaseCurveEditIDs(idManager, *shared, undone); } });
            commandManager.History().EndMerge();
        };
        // Scrubbing the ruler moves the timeline's playhead, as scrubbing the timeline's does.
        view.onPlayheadChanged = [this](float time) { animation.playback.time = time; };
    }

    void Application::RenderTimelinePanel(app_controls::TimelineViewState& view)
    {
        // The editor, the whole panel: tracks of keys, a sound and events, played round the
        // loop range (in OnGUI).
        app_controls::TimelineEditor(*this, controlsContext, idManager.AllocateDynamicID("editor"), { animation, view }, LayoutOverride{}.FlexGrow(1));
    }

    void Application::RenderCurvesPanel(curves::CurveViewState& view)
    {
        // The curve editor, the whole panel, its playhead the timeline's.
        if (!animationSeeded)
            SeedAnimation();
        animationCurves.playhead = animation.playback.time;
        curves::CurveEditor(*this, curvesContext, idManager.AllocateDynamicID("curves"), { animationCurves, view }, LayoutOverride{}.FlexGrow(1));
    }
}
