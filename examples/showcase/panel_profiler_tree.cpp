#include "application.h"
#include <gui_views/gui_tree_utils.h>
#include <gui_controls/gui_default_handlers.h>   // MakeVerticalSizerHandler

#include <gui_core/diagnostics/gui_profiler.h>
#include <gui_core/graphics/gui_custom_draw_context.h>
#include <gui_core/style/gui_style.h>
#include <gui_core/text/gui_text_system.h>
#include <gui_views/gui_views.h>
#include <gui_docking/gui_docking.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <inttypes.h>
#include <stdio.h>

//
// Hierarchical profiler panel: the per-frame tachyon::Diagnostics timing tree as a
// tree table plus an aggregated flame graph. Both share one selection (the
// scope's call-path hash). Double-clicking a scope jumps to its source line.
//

namespace tachyon
{
    namespace
    {
        // Flame-chart fills, by scope: the palette's --flame-* colors.
        constexpr int kPaletteN = 5;
        constexpr const char* kFlameColors[kPaletteN] = {
            "--flame-frame", "--flame-build", "--flame-render", "--flame-frame-stage", "--flame-window" };

        int FlameColorIndex(std::string_view name, uint64_t key)
        {
            auto has = [name](std::string_view part) { return name.find(part) != std::string_view::npos; };
            if (name == "Frame")                                                    return 0;
            if (has("Build") || has("Layout"))                                      return 1;
            if (has("Window"))                                                      return 4;
            if (has("Render") || has("Record"))                                     return 2;
            if (has("OnGUI") || has("EndFrame") || has("BeginFrame"))               return 3;
            return 1 + int(key % (kPaletteN - 1));
        }

        // Flat tree row (views::TreeUtils::TreeRowLike). Numbers are pre-formatted so the
        // cell lambdas hand VirtualTable stable storage.
        struct ProfRow
        {
            uint64_t    key      = 0;
            std::string name;
            std::string totalStr;
            std::string selfStr;
            std::string pctStr;
            std::string callsStr;
            const char* file     = "";
            int         line     = 0;
            double      totalMs  = 0.0;
            double      pctFrame = 0.0;
            int         depth     = 0;
            int         skipCount = 0;
            bool        isOpen        = true;
            bool        isLastSibling = true;
            bool        isWait        = false;
            uint32_t    ancestorLineMask = 0;
        };

        // One flame-graph bar in normalized [0,1] horizontal coordinates.
        struct FlameBar
        {
            float       x = 0, w = 0;
            int         depth = 0;
            int         colorIdx = 0;
            bool        isWait = false;
            uint64_t    key = 0;
            const char* name = "";
            const char* file = "";
            int         line = 0;
        };

        // "Jump to source": emit an MSVC-clickable location to the debugger
        // Output window (and stdout). Clicking it in the IDE navigates to the
        // scope's declaration.
        void OpenSourceFile(const char* file, int line)
        {
            if (!file || !*file) return;
            char msg[1024];
            std::snprintf(msg, sizeof(msg), "%s(%d): profiler scope\n", file, line);
            std::fputs(msg, stdout);
            std::fflush(stdout);
        }
    }

    // Flame-bar styles (background-colored boxes), the same for every Profiler panel.
    // Registered on first use after a panel is enabled; a theme reload clears every style and
    // re-enables it.
    static bool                          flameStylesInit = false;
    static std::array<StyleRef, kPaletteN> barStyles{};
    static StyleRef                      selBarStyle{};
    static StyleRef                      waitBarStyle{};
    static StyleRef                      flameClipStyle{};

    // Frame-graph (per-frame CPU build-time history) styles.
    static bool                          frameGraphStylesInit = false;
    static VisualColorStyleIndex         frameGraphBarUnderStyle{};   // build <= budget (green)
    static VisualColorStyleIndex         frameGraphBarOverStyle{};    // build  > budget
    static VisualColorStyleIndex         frameGraphCurrentStyle{};    // the frame shown (accent)
    static VisualColorStyleIndex         frameGraphBudgetStyle{};     // the 60fps budget line
    static constexpr float               kFrameBudgetMs    = 16.67f;
    static constexpr int                 kFrameGraphHeight = 60;

    // The graph's one dashed line is the reference just above most frames; it sits at
    // kRefLineAt of the graph's height, so the bars fill most of it at any frame rate and a
    // spike is cut off at the top rather than flattening the rest.
    struct FrameRefLine { float ms; const char* label; };
    static constexpr FrameRefLine kFrameRefs[] = {
        {   0.5f,  "0.5 ms"  }, {   1.0f,  "1 ms"    }, {   2.0f,  "2 ms"   }, {   4.17f, "4.2 ms" },
        {   8.33f, "8.3 ms"  }, {  16.67f, "16.7 ms" }, {  33.33f, "33 ms"  }, {  66.67f, "67 ms"  },
        { 100.0f,  "100 ms"  }, { 200.0f,  "200 ms"  },
    };
    static constexpr int                 kFrameRefCount    = int(std::size(kFrameRefs));
    static constexpr float               kRefLineAt        = 0.72f;
    static constexpr float               kRefPercentile    = 0.9f;    // "most frames"

    // A Profiler panel's own: its tree's rows and which are open, its table, the scope picked
    // (shared by its tree and flame graph), the flame's height, the frame held while paused,
    // and its elements' static IDs.
    struct ProfilerPanel
    {
        IDManager*                         ids = nullptr;   // the IDs below come from it, and go back to it
        std::vector<ProfRow>               rows;
        std::unordered_map<uint64_t, bool> openState;
        std::vector<int>                   visibleIdx;
        tachyon::views::TableState                tableState;
        std::vector<views::VirtualTableColumn>    columns;
        tachyon::ID                        prevSelectedRow = tachyon::ID::Invalid();
        uint64_t                           prevSelectedKey = 0;
        // The selected scope's stable call-path hash (0 = nothing selected).
        uint64_t                           selectedKey = 0;
        // Set by a flame-bar click so the tree scrolls to the picked row; tree clicks leave it
        // false so the tree doesn't move under the cursor.
        bool                               flameSelectPending = false;
        // Flame canvas inner width from the previous frame's custom draw (only known after
        // layout); 0: not measured yet.
        int                                flameWidth  = 0;
        int                                flameHeight = 150;     // CSS px: its rows' height, or less once resized
        bool                               flameSized  = false;   // the sizer made it shorter than its rows
        int                                frameGraphRef = 5;     // the line now: 16.7 ms to start
        // Paused: the panel keeps showing the frame it was paused on.
        bool                                     paused = false;
        std::vector<Diagnostics::ProfileSample>  pausedSamples;
        double                                   pausedFrameMs = 0.0;
        // Static: the table keeps its scroll state, the flame its bars' IDs apart, the graph's
        // label its text registered.
        tachyon::ID tableID, flameRootID, flameSizerID, frameGraphID, frameGraphLabelID;

        explicit ProfilerPanel(IDManager& manager)
            : ids(&manager), tableID(manager.CreateStaticID()), flameRootID(manager.CreateStaticID()),
              flameSizerID(manager.CreateStaticID()), frameGraphID(manager.CreateStaticID()),
              frameGraphLabelID(manager.CreateStaticID()) {}
        ~ProfilerPanel()
        {
            for (const tachyon::ID id : { tableID, flameRootID, flameSizerID, frameGraphID, frameGraphLabelID })
                ids->ReleaseStaticID(id);
        }
    };

    ID Application::CreateProfilerPanel(std::unordered_map<ID, docking::Panel>& panels, std::string title)
    {
        auto panel = std::make_shared<ProfilerPanel>(idManager);
        const ID id = docking::CreatePanel(*this, dockingContext, panels, std::move(title), showcase.panelProfilerIcon, [this, panel] { RenderProfilerTreePanel(*panel); }, {},
                                  [] { flameStylesInit = false; frameGraphStylesInit = false; });
        panels[id].cacheSignature = []() -> std::optional<uint64_t> {
            return Diagnostics::IsProfilingEnabled() ? std::nullopt : std::optional<uint64_t>(0); };
        return id;
    }

    void Application::RenderProfilerTreePanel(ProfilerPanel& p)
    {
        std::vector<ProfRow>&               rows       = p.rows;
        std::unordered_map<uint64_t, bool>& openState  = p.openState;
        std::vector<int>&                   visibleIdx = p.visibleIdx;
        tachyon::views::TableState&                tableState = p.tableState;
        int&                                frameGraphRef = p.frameGraphRef;

        auto& collector = Diagnostics::MainThreadCollector();
        // Recording and not paused, it's a live view: a frame after each one, with its numbers.
        // Otherwise new numbers only when the status bar takes them (see frameTimingsFresh).
        const bool live = Diagnostics::IsProfilingEnabled() && !p.paused;
        if (live)
            RequestRedraw();
        if (!p.paused && (live || frameTimingsFresh))
        {
            const auto latest = Diagnostics::LastFrameSamples(collector);
            p.pausedSamples.assign(latest.begin(), latest.end());
            p.pausedFrameMs = Diagnostics::LastFrameTotalMs(collector);
        }
        const std::span<const Diagnostics::ProfileSample> samples = p.pausedSamples;
        const double frameMs = p.pausedFrameMs;

        // Double-clicking a row jumps to the scope's source line. (The chevron
        // still toggles open/close on single click.)
        if (!tableState.onRowDoubleClick)
            tableState.onRowDoubleClick = [&p](tachyon::ID rowID) {
                if (rowID.GetMode() != tachyon::IDMode::SubRange) return;
                const int vis = int(rowID.value.subRangeParts.index);
                if (vis < 0 || vis >= int(p.visibleIdx.size())) return;
                const ProfRow& r = p.rows[size_t(p.visibleIdx[size_t(vis)])];
                OpenSourceFile(r.file, r.line);
            };


        // ---- Rebuild the flat tree from the last finalized frame -----------
        rows.clear();
        char buf[32];
        for (const auto& s : samples)
        {
            ProfRow r;
            r.key      = s.key;
            r.name     = s.name;
            r.file     = s.file;
            r.line     = s.line;
            r.depth    = s.depth;
            r.totalMs  = s.totalMs;
            r.pctFrame = (frameMs > 0.0) ? 100.0 * s.totalMs / frameMs : 0.0;
            r.isWait   = s.isWait;

            // to_chars: every row's numbers are formatted each frame, and printf's locale
            // handling costs several times more.
            auto fixed = [&buf](double v, int digits, std::string_view suffix = {}) {
                char* end = std::to_chars(buf, buf + sizeof(buf) - suffix.size(), v, std::chars_format::fixed, digits).ptr;
                end = std::copy(suffix.begin(), suffix.end(), end);
                return std::string(buf, end);
            };
            r.totalStr = fixed(s.totalMs, 3);
            r.selfStr  = fixed(s.selfMs, 3);
            r.pctStr   = fixed(r.pctFrame, 1, "%");
            r.callsStr = std::string(buf, std::to_chars(buf, buf + sizeof(buf), s.callCount).ptr);

            // Open state lives in the persistent map; TreeCell gets a pointer into
            // it, so a toggle fired during input survives the rebuild.
            r.isOpen = openState.try_emplace(s.key, true).first->second;
            rows.push_back(std::move(r));
        }
        views::TreeUtils::RebuildTreeIndex(rows);

        // ---- Visibility walk: skip closed subtrees in O(1) -----------------
        visibleIdx.clear();
        for (size_t i = 0; i < rows.size(); )
        {
            visibleIdx.push_back(int(i));
            const bool branch = rows[i].skipCount > 0;
            if (branch && !rows[i].isOpen) i += 1 + size_t(rows[i].skipCount);
            else                           i += 1;
        }

        // ---- Selection: capture a tree-row click -------------------------
        // The table writes selectedRowID during input (after this build). If it
        // changed since we last forced it, the user clicked a row - adopt it as
        // the shared selection. (Flame clicks set p.selectedKey directly.)
        if (tableState.selectedRowID != p.prevSelectedRow
            && tableState.selectedRowID.GetMode() == tachyon::IDMode::SubRange)
        {
            const int vis = int(tableState.selectedRowID.value.subRangeParts.index);
            if (vis >= 0 && vis < int(visibleIdx.size()))
                p.selectedKey = rows[visibleIdx[vis]].key;
        }

        // The panel's content, padded. The body has flex-basis 0, as the table's flex-fill row
        // inside it does, so the table is bounded to the panel's height instead of overflowing.
        BeginVertical(idManager.AllocateDynamicID("profilerBody"), profilerBodyStyleRef,
                      LayoutOverride::Auto().FlexGrow(1));

        // ---- Header: record and pause toggles, frame time and rate ----------
        BeginHorizontal(idManager.AllocateDynamicID("profilerHeader"), profilerHeaderStyleRef,
                        LayoutOverride{}.NoGrow().NoShrink());
            const bool enabled = Diagnostics::IsProfilingEnabled();
            Toggle(idManager.AllocateDynamicID("profilerRecord"), enabled, { showcase.dotIcon, "Recording" },
                   [](bool value) { Diagnostics::SetProfilingEnabled(value); },
                   profilerRecordStyleRef, LayoutOverride{}.NoGrow().NoShrink());
            SetTooltip("Record frame timings");
            Toggle(idManager.AllocateDynamicID("profilerPause"), p.paused, showcase.pauseIcon,
                   [&p](bool value) { p.paused = value; },
                   profilerPauseStyleRef, LayoutOverride{}.NoGrow().NoShrink());
            SetTooltip("Hold the current frame");
            char msText[32], fpsText[32];
            std::snprintf(msText,  sizeof(msText),  "%.2f ms", frameMs);
            std::snprintf(fpsText, sizeof(fpsText), "%.0f fps", frameMs > 0.0 ? 1000.0 / frameMs : 0.0);
            Text(idManager.AllocateDynamicID("profilerMs"),  msText,  profilerMsStyleRef, LayoutOverride{}.FlexGrow(1));
            Text(idManager.AllocateDynamicID("profilerFps"), fpsText, profilerFpsStyleRef);
        EndHorizontal();

        // ---- Frame graph: per-frame CPU build-time history ---------------
        // A bar per frame, the CPU work between presents: green within the 60 fps budget,
        // amber over it, the newest (the frame the table shows) in the accent color. One
        // dashed reference line, chosen from the frames shown (see kFrameRefs). Sampled in
        // Run() only while profiling is on.
        {
            if (!frameGraphStylesInit)
            {
                frameGraphBarUnderStyle = styleManager.RegisterColorStyle(ColorStyle::Create(theme.GetColor("--frame-bar")));
                frameGraphBarOverStyle  = styleManager.RegisterColorStyle(ColorStyle::Create(theme.GetColor("--frame-bar-over")));
                frameGraphCurrentStyle  = styleManager.RegisterColorStyle(ColorStyle::Create(theme.GetColor("--accent")));
                frameGraphBudgetStyle   = styleManager.RegisterColorStyle(ColorStyle::Create(theme.GetColor("--budget-line")));
                frameGraphStylesInit = true;
            }

            std::array<GUIApplication::FrameTimingSample, GUIApplication::kFrameHistoryCount> hist = frameTimings;
            if (live)
                GetFrameTimingHistory(hist);

            // The line: the smallest reference at or above most frames' time. It moves down
            // only once they're well under the next one down, so it doesn't flicker between
            // two references.
            {
                std::array<float, GUIApplication::kFrameHistoryCount> times{};
                size_t count = 0;
                for (const auto& sample : hist)
                    if (sample.buildMs > 0.0f) times[count++] = sample.buildMs;
                if (count > 0)
                {
                    const size_t k = std::min(count - 1, size_t(float(count) * kRefPercentile));
                    std::nth_element(times.begin(), times.begin() + ptrdiff_t(k), times.begin() + ptrdiff_t(count));
                    const float typical = times[k];
                    while (frameGraphRef + 1 < kFrameRefCount && typical > kFrameRefs[frameGraphRef].ms)
                        ++frameGraphRef;
                    while (frameGraphRef > 0 && typical < kFrameRefs[frameGraphRef - 1].ms * 0.75f)
                        --frameGraphRef;
                }
            }
            const FrameRefLine refLine = kFrameRefs[frameGraphRef];

            const tachyon::TextID refLabel = textSystem->RegisterText(p.frameGraphLabelID, refLine.label,
                                                                      profilerGraphLabelStyleRef, tachyon::ElementState::None);
            const auto labelSize = textSystem->GetTextMeasurement(refLabel);

            tachyon::Element graphEl{};
            graphEl.id       = p.frameGraphID;
            graphEl.styleRef = profilerGraphStyleRef;
            const auto graphRef = RegisterElement(std::move(graphEl),
                                                  LayoutOverride{}.Height(CssPx(kFrameGraphHeight)).NoShrink());

            VERIFY(elementStorage.AddCustomDraw(graphRef,
                [this, hist, refLine, refLabel, labelSize](tachyon::CustomDrawContext& ctx)
                {
                    const IntRect inner = ctx.ElementInnerRect();   // local space, origin (0,0) top-left
                    const int W = inner.w, H = inner.h;
                    if (W <= 0 || H <= 0) return;
                    constexpr int N = int(GUIApplication::kFrameHistoryCount);
                    const float pxPerMs = float(H) * kRefLineAt / refLine.ms;
                    auto yOf = [&](float ms) { int y = H - int(ms * pxPerMs + 0.5f); return y < 0 ? 0 : (y > H ? H : y); };
                    const int gap = styleManager.Px(1);

                    for (int i = 0; i < N; ++i)
                    {
                        const int x0 = int(float(i)     / float(N) * float(W) + 0.5f);
                        int       x1 = int(float(i + 1) / float(N) * float(W) + 0.5f);
                        if (x1 > W) x1 = W;
                        int bw = x1 - x0;
                        if (bw > 2 * gap) bw -= gap;   // apart, while bars are wide enough to keep one
                        if (bw < 1) bw = 1;
                        const float ms  = hist[size_t(i)].buildMs;
                        const int   top = yOf(ms);
                        if (top >= H) continue;
                        const VisualColorStyleIndex color = (i == N - 1)      ? frameGraphCurrentStyle
                                                          : ms > kFrameBudgetMs ? frameGraphBarOverStyle
                                                                                : frameGraphBarUnderStyle;
                        ctx.RenderQuad(IntRect{ x0, top, bw, H - top }, color, 0.0f);
                    }

                    const int y = yOf(refLine.ms);
                    ctx.RenderLine({ 0, y }, { W, y },
                                   tachyon::LineStyle{ .colorStyleIndex = frameGraphBudgetStyle,
                                                       .lineWidth = styleManager.Px(1.0f), .dashSize = styleManager.Px(4.0f) });
                    const int ly = std::max(0, y - labelSize.minHeight - styleManager.Px(1));
                    ctx.RenderText(refLabel, IntRect{ styleManager.Px(4), ly, labelSize.maxWidth + styleManager.Px(2), labelSize.minHeight });
                }));
        }

        // ---- Aggregated flame graph --------------------------------------
        if (!samples.empty())
        {
            if (!flameStylesInit)
            {
                auto makeBox = [&](color4f bg) -> StyleRef {
                    Style st;
                    st.SetOverflow(tachyon::Overflow::Hidden);
                    st.padding = tachyon::BoxEdges(1, 5);
                    // Rounded, with a 1 px gap below and after each bar (its margin; the
                    // bar is sized that much smaller, so bars keep their places).
                    st.margin  = tachyon::BoxEdges(0);
                    st.margin.right  = 1;
                    st.margin.bottom = 1;
                    st.borderRadius  = tachyon::BoxCorners(3);
                    for (int i = 0; i < Style::kStateCount; ++i)
                        st.states[i].backgroundColor = ColorStyle::Create(bg);
                    return styleManager.Register(st);
                };
                for (int k = 0; k < kPaletteN; ++k) barStyles[k] = makeBox(theme.GetColor(kFlameColors[k]));
                waitBarStyle = makeBox(theme.GetColor("--bg-pressed"));
                selBarStyle  = makeBox(theme.GetColor("--accent"));

                // Container that clips the icicle (overflow:hidden) so shrinking
                // the area clips the bottom rows rather than scaling them.
                Style clip;
                clip.SetOverflow(tachyon::Overflow::Hidden);
                clip.layoutData.flex.direction = tachyon::FlexDirection::Column;
                flameClipStyle = styleManager.Register(clip);

                flameStylesInit = true;
            }

            const int rowH     = views::GetStyles(*this, viewsContext).tableRowHeight > 0 ? views::GetStyles(*this, viewsContext).tableRowHeight : styleManager.Px(18);
            int       maxDepth = 0;
            for (const auto& s : samples) maxDepth = (s.depth > maxDepth) ? s.depth : maxDepth;
            const int W = p.flameWidth > 0 ? p.flameWidth : styleManager.Px(600);

            // Icicle layout: one forward pass over the depth-first samples,
            // bucketed per depth (DFS order is already left-to-right at every
            // depth). Each node's width is its share of its parent.
            std::vector<std::vector<FlameBar>> barsByDepth(size_t(maxDepth) + 1);
            struct Frame { float w; double total; float cursor; };
            std::vector<Frame> stack;
            stack.push_back({ 1.0f, frameMs > 0.0 ? frameMs : 1.0, 0.0f });
            for (const auto& s : samples)
            {
                while (int(stack.size()) > s.depth + 1) stack.pop_back();
                Frame& parent = stack.back();
                const float w = (parent.total > 0.0) ? parent.w * float(s.totalMs / parent.total) : 0.0f;
                const float x = parent.cursor;
                parent.cursor += w;
                barsByDepth[size_t(s.depth)].push_back(
                    { x, w, s.depth, FlameColorIndex(s.name, s.key), s.isWait, s.key, s.name, s.file, s.line });
                stack.push_back({ w, s.totalMs, x });
            }

            // A vertical canvas of per-depth rows; its custom draw captures the
            // inner width for next frame's pixel layout. As tall as its rows until the
            // sizer below it makes it smaller; never taller than its rows.
            const float uiScale      = styleManager.GetUIScale();
            const int   rowsHeight   = (maxDepth + 1) * rowH;
            const int   rowsUnits    = int(std::ceil(float(rowsHeight) / uiScale));   // p.flameHeight is CSS px
            if (!p.flameSized || p.flameHeight > rowsUnits)
                p.flameHeight = rowsUnits;
            tachyon::Element flameRoot{};
            flameRoot.id       = p.flameRootID;
            flameRoot.styleRef = flameClipStyle;   // column + overflow:hidden -> clips the bottom, no scaling
            const auto flameRef = RegisterElement(std::move(flameRoot),
                                                  LayoutOverride{}.Height(Pixels{ std::min(styleManager.Px(p.flameHeight), rowsHeight) }).FlexShrink(1));
            VERIFY(elementStorage.AddCustomDraw(flameRef,
                [&p](tachyon::CustomDrawContext& ctx) { p.flameWidth = ctx.ElementInnerRect().w; }));

            VERIFY(elementStorage.BeginChildren());
            // Variable bar/label count: isolate the flame's internal ids so the
            // counter drift can't leak onto elements emitted after it.
            (void)idManager.PushParent(p.flameRootID);
            for (int d = 0; d <= maxDepth; ++d)
            {
                BeginHorizontal(idManager.AllocateDynamicID(), LayoutOverride{}.Height(Pixels{ rowH }).NoShrink());
                int cursorPx = 0;
                for (const FlameBar& b : barsByDepth[size_t(d)])
                {
                    const int leftPx  = int(b.x * float(W) + 0.5f);
                    int       rightPx = int((b.x + b.w) * float(W) + 0.5f);
                    if (rightPx > W) rightPx = W;
                    int wpx = rightPx - leftPx;
                    if (wpx < 1) wpx = 1;

                    if (leftPx > cursorPx)
                    {
                        tachyon::Element spacer{};
                        spacer.id       = idManager.AllocateDynamicID();
                        spacer.styleRef = theme.emptyHorzStyleRef;
                        RegisterElement(std::move(spacer),
                                        LayoutOverride{}.FixedWidth(Pixels{ leftPx - cursorPx }).Height(Pixels{ rowH }));
                    }

                    const uint64_t key  = b.key;
                    const char*    file = b.file;
                    const int      line = b.line;
                    tachyon::Element box{};
                    box.id           = idManager.AllocateDynamicID();
                    box.eventHandler = [&p, key, file, line](tachyon::ElementEvent&& e) -> bool {
                        if (e.type == tachyon::EventType::MouseDown && e.state.LeftPressed())
                        {
                            if (p.selectedKey == key) OpenSourceFile(file, line);             // re-click -> jump
                            else { p.selectedKey = key; p.flameSelectPending = true; }    // first click -> select
                            return true;
                        }
                        return false;
                    };
                    box.styleRef = b.isWait     ? waitBarStyle
                                 : (key == p.selectedKey) ? selBarStyle
                                 : barStyles[size_t(b.colorIdx)];
                    const int gap = styleManager.Px(1);
                    RegisterElement(std::move(box), LayoutOverride{}.FixedWidth(Pixels{ std::max(1, wpx - gap) }).Height(Pixels{ rowH - gap }));

                    VERIFY(elementStorage.BeginChildren());
                    if (wpx > styleManager.Px(26))
                        Text(idManager.AllocateDynamicID(), b.name, theme.staticTextStyleRef);
                    VERIFY(elementStorage.EndChildren());

                    cursorPx = leftPx + wpx;
                }
                EndHorizontal();
            }
            (void)idManager.PopParent();
            VERIFY(elementStorage.EndChildren());

            // Draggable divider below the flame: drag it to make the flame shorter, down to
            // a row; it's clipped (overflow:hidden), not scaled. Auto-size fits its rows again.
            tachyon::Element flameSizer{};
            flameSizer.id           = p.flameSizerID;
            flameSizer.styleRef     = docking::GetStyles(*this, dockingContext).dockSizerVertStyleRef;
            flameSizer.state        = guiStateManager.GetCurrentState(flameSizer.id);
            const int   rowUnits = int(std::ceil(float(rowH) / uiScale));   // rowH is pixels; p.flameHeight CSS px
            flameSizer.eventHandler = tachyon::MakeVerticalSizerHandler(guiStateManager, elementStorage, p.flameHeight,
                                                                    rowUnits, std::max(rowUnits, rowsUnits),
                                                                    [&p](int) { p.flameSized = true; },
                                                                    [&p, rowsUnits] { p.flameSized = false; return rowsUnits; },
                                                                    false, uiScale);
            RegisterElement(std::move(flameSizer), LayoutOverride::FixedHeight(5));
        }

        // ---- Columns -------------------------------------------------------
        // Made the first time it's built; the cells read this panel's rows.
        std::vector<views::VirtualTableColumn>& columns = p.columns;
        if (columns.empty()) columns =
        {
            {
                // Scope takes the width the numbers leave; they keep theirs.
                { .header = "Scope", .initialWidth = 200, .minWidth = 100, .maxWidth = 600, .locked = true, .sizing = views::ColumnSizing::Stretch },
                [this, &p](int rowIdx) {
                    std::vector<ProfRow>& rows = p.rows;
                    std::vector<int>& visibleIdx = p.visibleIdx;
                    if (rowIdx < 0 || rowIdx >= int(visibleIdx.size())) return;
                    ProfRow& r = rows[visibleIdx[rowIdx]];
                    const bool branch = (r.skipCount > 0);
                    views::TreeCell(*this, viewsContext, r.name, r.depth, branch ? &p.openState[r.key] : nullptr,
                             IconID::Invalid, r.ancestorLineMask, r.isLastSibling);
                }
            },
            {
                { .header = "Total ms", .initialWidth = 72, .minWidth = 56, .maxWidth = 160, .sizing = views::ColumnSizing::Fixed },
                [this, &p](int rowIdx) {
                    std::vector<ProfRow>& rows = p.rows;
                    std::vector<int>& visibleIdx = p.visibleIdx;
                    if (rowIdx < 0 || rowIdx >= int(visibleIdx.size())) return;
                    views::Cell(*this, viewsContext, rows[visibleIdx[rowIdx]].totalStr);
                }
            },
            {
                { .header = "Self ms", .initialWidth = 72, .minWidth = 56, .maxWidth = 160, .sizing = views::ColumnSizing::Fixed },
                [this, &p](int rowIdx) {
                    std::vector<ProfRow>& rows = p.rows;
                    std::vector<int>& visibleIdx = p.visibleIdx;
                    if (rowIdx < 0 || rowIdx >= int(visibleIdx.size())) return;
                    views::Cell(*this, viewsContext, rows[visibleIdx[rowIdx]].selfStr);
                }
            },
            {
                { .header = "% frame", .initialWidth = 108, .minWidth = 96, .maxWidth = 160, .sizing = views::ColumnSizing::Fixed },
                [this, &p](int rowIdx) {
                    std::vector<ProfRow>& rows = p.rows;
                    std::vector<int>& visibleIdx = p.visibleIdx;
                    if (rowIdx < 0 || rowIdx >= int(visibleIdx.size())) return;
                    // A bar at the cell's left (so the bars line up), the number right-aligned.
                    const ProfRow& r = rows[visibleIdx[rowIdx]];
                    views::Cell(*this, viewsContext, [this, pct = r.pctFrame, text = r.pctStr]() {
                        BeginHorizontal(idManager.AllocateDynamicID("pctTrack"), profilerPctTrackStyleRef,
                                        LayoutOverride{}.NoGrow().NoShrink());
                        const int trackW = styleManager.Px(36);
                        const int fillW  = int(std::lround(std::clamp(pct, 0.0, 100.0) / 100.0 * trackW));
                        BeginHorizontal(idManager.AllocateDynamicID("pctFill"), profilerPctFillStyleRef,
                                        LayoutOverride{}.FixedWidth(Pixels{ fillW }).NoGrow().NoShrink());
                        EndHorizontal();
                        EndHorizontal();
                        Text(idManager.AllocateDynamicID("pctText"), text, profilerPctTextStyleRef,
                             LayoutOverride{}.FlexGrow(1));
                    });
                }
            },
            {
                { .header = "Calls", .initialWidth = 52, .minWidth = 40, .maxWidth = 100, .sizing = views::ColumnSizing::Fixed },
                [this, &p](int rowIdx) {
                    std::vector<ProfRow>& rows = p.rows;
                    std::vector<int>& visibleIdx = p.visibleIdx;
                    if (rowIdx < 0 || rowIdx >= int(visibleIdx.size())) return;
                    views::Cell(*this, viewsContext, rows[visibleIdx[rowIdx]].callsStr);
                }
            },
        };

        // Numbers right-aligned; set each frame as styles reload.
        for (size_t i = 1; i < columns.size(); ++i)
            columns[i].column.cellStyle = views::GetStyles(*this, viewsContext).tableCellNumberStyleRef;
        columns[3].column.cellStyle = profilerPctCellStyleRef;
        // Plain rows (no stripes) and no lines between the columns.
        tableState.rowStyle         = views::GetStyles(*this, viewsContext).tableRowStyleRef;
        tableState.columnSeparators = false;

        // The flex-fill row (flex-basis:0) bounds the table to the panel height
        // so its body scrolls internally instead of overflowing the panel.
        std::span<views::VirtualTableColumn> columnSpan(columns.data(), columns.size());
        BeginHorizontal(idManager.AllocateDynamicID("profilerFill"),
                        theme.flexFillRowStyleRef, LayoutOverride::Auto().FlexGrow(1));
        // A stable static id keeps the table's scroll state put: AllocateDynamicID
        // folds a per-parent counter, so the flame graph's varying element count
        // would otherwise shift the table id each frame and reset its scroll.
        views::VirtualTable(*this, viewsContext, p.tableID,
                     tableState, columnSpan,
                     int(visibleIdx.size()), 0, views::GetStyles(*this, viewsContext).tableStyleRef,
                     LayoutOverride{}.FlexGrow(1));
        EndHorizontal();
        EndVertical();

        // ---- Reflect a changed selection onto the tree -------------------
        // Only on change, so the table's own scroll is never fought.
        if (p.selectedKey != p.prevSelectedKey)
        {
            if (p.selectedKey != 0 && tableState.RowIDInRange(0) != tachyon::ID::Invalid())
            {
                int vis = -1;
                for (size_t i = 0; i < visibleIdx.size(); ++i)
                    if (rows[visibleIdx[i]].key == p.selectedKey) { vis = int(i); break; }
                if (vis >= 0)
                {
                    tableState.selectedRowID = tableState.RowIDInRange(vis);

                    const int rh     = tableState.internal.actualRowHeight;
                    const int innerH = tableState.internal.lastViewportH;
                    if (p.flameSelectPending && rh > 0 && innerH > 0)
                    {
                        // The rows actually scroll via the per-section bodies;
                        // internal.bodyID is only the synced wrapper. Drive every section
                        // (mirrors the table's own keyboard scroll-into-view).
                        const int headerH       = tableState.internal.hasHeaders ? rh : 0;
                        const int rowTopContent = headerH + vis * rh;
                        const int rowBotContent = rowTopContent + rh;
                        auto&     scroll        = guiStateManager.GetScrollManagement();
                        int  writtenY  = 0;
                        bool anyChange = false;
                        for (int sIdx = 0; sIdx < int(tableState.internal.sectionCount); ++sIdx)
                        {
                            const tachyon::ID sid = tableState.SectionBodyID(sIdx);
                            if (sid == tachyon::ID::Invalid()) continue;
                            auto       handle = scroll.GetOrCreateScrollOffsetHandle(sid);
                            const int2 cur    = scroll.GetScrollOffset(handle);
                            int newY = cur.y;
                            if (rowTopContent < -cur.y + headerH)     newY = -(rowTopContent - headerH);
                            else if (rowBotContent > -cur.y + innerH) newY = -(rowBotContent - innerH);
                            if (newY != cur.y) { scroll.SetScrollOffset(handle, int2{ cur.x, newY }); anyChange = true; }
                            writtenY = newY;
                        }
                        if (anyChange && tableState.internal.bodyID != tachyon::ID::Invalid())
                        {
                            auto bh = scroll.GetOrCreateScrollOffsetHandle(tableState.internal.bodyID);
                            if (scroll.GetScrollOffset(bh).y != writtenY)
                                scroll.SetScrollOffset(bh, int2{ 0, writtenY });
                        }
                    }
                }
            }
            p.prevSelectedKey = p.selectedKey;
        }
        p.flameSelectPending = false;
        p.prevSelectedRow = tableState.selectedRowID;
    }
}
