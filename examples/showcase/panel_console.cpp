#include "application.h"

#include <gui_core/diagnostics/gui_logging.h>
#include <gui_views/gui_views.h>
#include <gui_docking/gui_docking.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

//
// Console panel: the application log (tachyon::Diagnostics) as a virtual table of
// time / level dot / [category] message, plus a detail pane for the selected record.
// "Collapse duplicates" folds identical lines anywhere in the log into one row.
//

namespace tachyon
{
    namespace
    {
        constexpr Diagnostics::LogCategory kLogShowcase = Diagnostics::MakeLogCategory("showcase");

        // Timestamps show the time since start-up (static init is close enough).
        const int64_t logEpochNanos = SteadyClockNowNanos();

        // The repository's root, from this file's path (examples/showcase/panel_console.cpp).
        std::string_view RepositoryRoot()
        {
            std::string_view self = __FILE__;
            for (int up = 0; up < 3; ++up)
            {
                const size_t slash = self.find_last_of("/\\");
                if (slash == std::string_view::npos) return {};
                self = self.substr(0, slash);
            }
            return self;
        }

        // A source path from the repository's root on, with '/', so the detail pane shows a
        // short, recognisable file:line ("src/gui_controls/gui_theme.cpp"). A path outside
        // the repository stays whole.
        std::string ShortSourcePath(std::string_view file)
        {
            const std::string_view root = RepositoryRoot();
            auto sameChar = [](char a, char b) {
                const bool slashes = (a == '/' || a == '\\') && (b == '/' || b == '\\');
                return slashes || std::tolower((unsigned char)a) == std::tolower((unsigned char)b);
            };
            if (!root.empty() && file.size() > root.size() + 1
                && std::equal(root.begin(), root.end(), file.begin(), sameChar)
                && (file[root.size()] == '/' || file[root.size()] == '\\'))
                file.remove_prefix(root.size() + 1);
            std::string path(file);
            std::replace(path.begin(), path.end(), '\\', '/');
            return path;
        }
    }

    // A Log panel's data: made the first time it shows, kept while it's hidden.
    struct LogPanel
    {
        enum class LogLevel { Info, Warning, Error };

        struct ConsoleLogEntry
        {
            LogLevel    level;
            std::string timestamp;
            std::string message;  // single line shown in the list
            std::string details;  // full text shown in the detail pane (empty -> use message)
        };

        // logEntries mirrors the log records pulled so far (Clear empties only the
        // panel); logLastSequence is the newest record already pulled.
        std::vector<ConsoleLogEntry>             logEntries;
        uint64_t                                 logLastSequence = 0;
        std::vector<tachyon::views::VirtualTableColumn> logColumns;
        tachyon::views::TableState                      logTableState;
        std::string                              logSearch;

        // One entry per visible row, rebuilt only when the filter changes:
        //   logVisible[r] - logEntries index of the row's first matching entry.
        //   logRepeat[r]  - entries this row stands for; > 1 shows a count bubble.
        std::vector<int> logVisible;
        std::vector<int> logRepeat;
        bool             logCollapse    = false; // fold identical lines into one + count (off by default)
        bool             logFilterDirty = true;

        // Detail pane: the selected entry's text as rich-text runs with file:line
        // links. Runs point into the entry's stored text, valid until it is cleared.
        struct DetailLink { intptr_t id; std::string file; int line; };
        int                              logDetailSel    = -1;  // entry index the runs were built for
        tachyon::LinkStyle               logDetailLinkStyle;    // the theme's link style the runs were built with
        int                              logDetailHeight = 132; // pane height (CSS px); driven by the sizer
        std::vector<tachyon::ContentRun> logDetailRuns;
        std::vector<DetailLink>          logDetailLinks;

        // Level-filter toggles and per-level totals over the whole log
        // (recomputed only when the log changes).
        bool        logShowLevel[3] = { true, true, true }; // indexed by LogLevel
        std::string logCountText[3];

        void RecountLogLevels()
        {
            int counts[3] = {};
            for (const auto& e : logEntries)
                counts[int(e.level)]++;
            for (int i = 0; i < 3; ++i)
                logCountText[i] = std::to_string(counts[i]);
        }

        static LogLevel ToLogLevel(Diagnostics::LogSeverity severity)
        {
            if (severity >= Diagnostics::LogSeverity::Error)   return LogLevel::Error;
            if (severity == Diagnostics::LogSeverity::Warning) return LogLevel::Warning;
            return LogLevel::Info;
        }

        void AppendLogRecord(const Diagnostics::LogRecord& record)
        {
            const int64_t ms = std::max<int64_t>(0, (record.timestampNanos - logEpochNanos) / 1'000'000);
            char ts[48];
            std::snprintf(ts, sizeof(ts), "%02d:%02d:%02d.%03d", int(ms / 3600000), int(ms / 60000 % 60),
                          int(ms / 1000 % 60), int(ms % 1000));

            char formatted[1024];
            Diagnostics::FormatLogMessage(record, formatted);

            // The row shows the category before the message, as the detail pane does, and
            // the filter matches it too.
            std::string message = "[" + std::string(record.category.name) + "] " + formatted;
            std::string details  = std::string(Diagnostics::LogSeverityName(record.severity)) + " " + message;
            if (record.file[0] != '\0')
                details += "\nat " + ShortSourcePath(record.file) + ":" + std::to_string(record.line);
            logEntries.push_back({ ToLogLevel(record.severity), ts, std::move(message), std::move(details) });
        }

        // Appends the records logged since the last pull. Returns true if any arrived.
        bool PullNewLogRecords()
        {
            const uint64_t latest = Diagnostics::LatestLogSequence();
            if (latest == logLastSequence)
                return false;
            static std::vector<Diagnostics::LogRecord> records(Diagnostics::kLogRingCapacity);
            const uint32_t count = Diagnostics::CopyRecentLogRecords(records);
            for (uint32_t i = 0; i < count; ++i)
                if (records[i].sequence > logLastSequence)
                    AppendLogRecord(records[i]);
            logLastSequence = latest;
            return true;
        }

        // logEntries index the table's single selection points at (-1 if none).
        // The row id encodes the visible-row index, which maps through logVisible.
        int SelectedLogEntry() const
        {
            if (logTableState.selectedRowID.GetMode() != tachyon::IDMode::SubRange) return -1;
            const int visIdx = int(logTableState.selectedRowID.value.subRangeParts.index);
            if (visIdx < 0 || visIdx >= int(logVisible.size())) return -1;
            return logVisible[visIdx];
        }

        // Splits the entry's text into runs; a path containing '.' followed by
        // ':<digits>' becomes a link run, mapped back via logDetailLinks.
        void RebuildLogDetail(int entryIdx, const tachyon::LinkStyle& linkStyle)
        {
            logDetailRuns.clear();
            logDetailLinks.clear();
            logDetailSel = entryIdx;
            logDetailLinkStyle = linkStyle;
            if (entryIdx < 0 || entryIdx >= int(logEntries.size())) return;

            const std::string& text = logEntries[entryIdx].details.empty()
                                    ? logEntries[entryIdx].message
                                    : logEntries[entryIdx].details;
            auto isPathChar = [](char c) {
                return std::isalnum((unsigned char)c) || c == '_' || c == '.'
                    || c == '/' || c == '\\' || c == '-' || c == '+';
            };
            const char* d = text.data();
            size_t segStart = 0, i = 0;
            intptr_t nextLinkId = 1;
            while (i < text.size())
            {
                if (text[i] == ':' && i + 1 < text.size() && std::isdigit((unsigned char)text[i + 1]))
                {
                    size_t p = i;                       // backtrack over the path
                    while (p > segStart && isPathChar(text[p - 1])) p--;
                    size_t e = i + 1;                   // forward over the line digits
                    while (e < text.size() && std::isdigit((unsigned char)text[e])) e++;
                    const std::string_view path(d + p, i - p);
                    if (i > p && path.find('.') != std::string_view::npos)
                    {
                        if (p > segStart)
                            logDetailRuns.push_back({ .type = tachyon::ContentRun::Text,
                                                      .text = std::string_view(d + segStart, p - segStart) });
                        const intptr_t id = nextLinkId++;
                        logDetailRuns.push_back({ .type = tachyon::ContentRun::Text,
                                                  .text = std::string_view(d + p, e - p),
                                                  .contentId = id, .isLink = true, .linkStyle = linkStyle });
                        logDetailLinks.push_back({ id, std::string(path), std::atoi(d + i + 1) });
                        segStart = e;
                        i = e;
                        continue;
                    }
                }
                ++i;
            }
            if (segStart < text.size())
                logDetailRuns.push_back({ .type = tachyon::ContentRun::Text,
                                          .text = std::string_view(d + segStart, text.size() - segStart) });
        }
    };

    ID Application::CreateLogPanel(std::unordered_map<ID, docking::Panel>& panels, std::string title)
    {
        auto panel = std::make_shared<LogPanel>();
        return docking::CreatePanel(*this, dockingContext, panels, std::move(title), showcase.panelLogIcon, [this, panel] { RenderLogPanel(*panel); }, {},
                           [this, panel] { EnableLogPanel(*panel); });
    }

    void Application::EnableLogPanel(LogPanel& p)
    {
        // Follow the newest entry until the user scrolls up; resetting the follow
        // state re-runs the initial scroll-to-bottom on reopen.
        p.logTableState.followTail          = true;
        p.logTableState.RestartFollowTail();
        if (!p.logColumns.empty())
            return;   // made already: its entries, filters and selection stay; RenderLogPanel catches up

        p.PullNewLogRecords();
        p.RecountLogLevels();
        p.logTableState.selectedRowID       = tachyon::ID::Invalid();
        p.logDetailSel                      = -1;
        p.logFilterDirty = true;

        // Columns read logEntries through logVisible, so they stay valid across
        // refilters; they're the panel's own, so they keep a reference to it.
        p.logColumns.clear();
        p.logColumns.resize(3);
        // Timestamp - fixed-width, first column.
        p.logColumns[0].column = { .initialWidth = 104, .minWidth = 104, .maxWidth = 104,
                                 .sizing = views::ColumnSizing::Fixed };
        p.logColumns[0].generateCell = [this, &p](int rowIdx) {
            if (rowIdx < 0 || rowIdx >= int(p.logVisible.size())) return;
            views::Cell(*this, viewsContext, p.logEntries[p.logVisible[rowIdx]].timestamp.c_str());
        };
        // Level - a dot in the level's color, after the timestamp.
        p.logColumns[1].column = { .initialWidth = 24, .minWidth = 24, .maxWidth = 24,
                                 .sizing = views::ColumnSizing::Fixed };
        p.logColumns[1].generateCell = [this, &p](int rowIdx) {
            if (rowIdx < 0 || rowIdx >= int(p.logVisible.size())) return;
            const StyleRef dotStyle = logLevelDotStyleRefs[int(p.logEntries[p.logVisible[rowIdx]].level)];
            views::Cell(*this, viewsContext, [this, dotStyle]() {
                const tachyon::ID iconID = idManager.AllocateDynamicID();
                tachyon::Element iconElem{};
                iconElem.id       = iconID;
                iconElem.iconID   = showcase.dotIcon;
                iconElem.flags    = tachyon::ElementFlags::NoInput;
                iconElem.state    = guiStateManager.GetCurrentState(iconID);
                iconElem.styleRef = dotStyle;
                auto res = elementStorage.Add(std::move(iconElem),
                                              tachyon::LayoutOverride{});
                VERIFY(res.status);
                VERIFY(windowRegistry.Add(res.ref));
            });
        };
        // Message - stretches to fill the remaining width, single line. A
        // collapsed row (repeat > 1) trails a count bubble pushed to the right.
        p.logColumns[2].column = { .initialWidth = 240, .minWidth = 120,
                                 .sizing = views::ColumnSizing::Stretch };
        p.logColumns[2].generateCell = [this, &p](int rowIdx) {
            if (rowIdx < 0 || rowIdx >= int(p.logVisible.size())) return;
            // Copy into the cell lambda - Cell may defer it for record/replay.
            views::Cell(*this, viewsContext, [this, msg = p.logEntries[p.logVisible[rowIdx]].message,
                        count = p.logRepeat[rowIdx]]() {
                // Message text fills the cell so the bubble lands at the right edge.
                {
                    const tachyon::ID id = idManager.AllocateDynamicID();
                    tachyon::Element el{};
                    el.id       = id;
                    el.flags    = tachyon::ElementFlags::NoInput;
                    el.state    = guiStateManager.GetCurrentState(id);
                    el.styleRef = logMessageStyleRef;
                    el.textID   = textSystem->RegisterText(id, msg, el.styleRef, el.state);
                    auto res = elementStorage.Add(std::move(el), tachyon::LayoutOverride::Auto().FlexGrow(1));
                    VERIFY(res.status);
                    VERIFY(windowRegistry.Add(res.ref));
                }
                if (count > 1)
                {
                    const tachyon::ID id = idManager.AllocateDynamicID();
                    const std::string countText = std::to_string(count);
                    tachyon::Element el{};
                    el.id       = id;
                    el.flags    = tachyon::ElementFlags::NoInput;
                    el.state    = guiStateManager.GetCurrentState(id);
                    el.styleRef = logCountBadgeStyleRef;
                    el.textID   = textSystem->RegisterText(id, countText, el.styleRef, el.state);
                    auto res = elementStorage.Add(std::move(el), tachyon::LayoutOverride::Auto());
                    VERIFY(res.status);
                    VERIFY(windowRegistry.Add(res.ref));
                }
            });
        };
    }

    void Application::RenderLogPanel(LogPanel& p)
    {
        if (p.PullNewLogRecords())
        {
            p.RecountLogLevels();
            p.logFilterDirty = true;
        }

        // Top row: clear button | search box | level toggles | collapse toggle.
        BeginHorizontal(idManager.AllocateDynamicID("logSearchRow"),
                        logToolbarStyleRef, tachyon::LayoutOverride::Auto().NoShrink());
        {
            Button(idManager.AllocateDynamicID("logClear"), "Clear",
                [&p]() {
                    p.logEntries.clear();
                    p.RecountLogLevels();
                    p.logFilterDirty = true;
                    // Drop the detail too - its runs reference the entries we
                    // just cleared, so leaving them would render freed memory.
                    p.logDetailRuns.clear();
                    p.logDetailLinks.clear();
                    p.logDetailSel   = -1;
                },
                tachyon::LayoutOverride{}.NoGrow().NoShrink());
            SetTooltip("Clear the log");

            if (SearchField(p.logSearch, { showcase.findIcon, "Filter messages" },
                            TextEditBehavior::ContinuousUpdate,
                            tachyon::LayoutOverride{}.FlexGrow(1)))
                            p.logFilterDirty = true;

            // Level toggles: a colored dot and the level's count, pressed while the
            // level shows. onToggle fires during end-of-frame input dispatch, so the
            // refilter picks the change up next frame.
            BeginHorizontal(idManager.AllocateDynamicID("logLevelToggles"),
                logLevelWellStyleRef,
                tachyon::LayoutOverride{}.NoGrow().NoShrink());
            {
                const char*  levelTip[3] = { "Show or hide info messages",
                                             "Show or hide warnings",
                                             "Show or hide errors" };
                const int levelCount = int(sizeof(p.logShowLevel) / sizeof(p.logShowLevel[0])) - 1;
                for (int lvl = levelCount; lvl >= 0; --lvl) // error, warning, info - most severe first
                {
                    Toggle(idManager.AllocateDynamicID("logLevelToggle"),
                        p.logShowLevel[lvl], { showcase.dotIcon, p.logCountText[lvl] },
                        [&p, lvl](bool on) { p.logShowLevel[lvl] = on; p.logFilterDirty = true; },
                        logLevelPillStyleRefs[lvl],
                        tachyon::LayoutOverride{}.NoGrow().NoShrink());
                    SetTooltip(levelTip[lvl]);
                }
            }
            EndHorizontal();

            // Collapse-duplicates toggle: fold identical lines into one + count.
            Toggle(idManager.AllocateDynamicID("logCollapse"),
                   p.logCollapse, showcase.iconCollapseAllIcon,
                   [&p](bool on) { p.logCollapse = on; p.logFilterDirty = true; },
                   iconToggleStyleRef,
                   tachyon::LayoutOverride{}.NoGrow().NoShrink());
            SetTooltip("Collapse duplicate lines");
        }
        EndHorizontal();

        // Refilter on demand. With collapse on, entries sharing level + message
        // fold into the first such row, which carries the total count.
        if (p.logFilterDirty)
        {
            const std::string q = SearchToLower(p.logSearch);
            p.logVisible.clear();
            p.logRepeat.clear();
            std::unordered_map<std::string, int> group; // level+message key -> logVisible index
            for (int i = 0; i < int(p.logEntries.size()); ++i)
            {
                if (!p.logShowLevel[int(p.logEntries[i].level)]
                    || !SearchMatches(p.logEntries[i].message, q))
                    continue;
                if (p.logCollapse)
                {
                    std::string key(1, char('0' + int(p.logEntries[i].level)));
                    key += p.logEntries[i].message;
                    auto it = group.find(key);
                    if (it != group.end())
                    {
                        p.logRepeat[it->second]++;
                        continue;
                    }
                    group.emplace(std::move(key), int(p.logVisible.size()));
                }
                p.logVisible.push_back(i);
                p.logRepeat.push_back(1);
            }
            p.logFilterDirty = false;
        }

        std::span<views::VirtualTableColumn> columnSpan(p.logColumns.data(), p.logColumns.size());

        // flex-fill-row (flex-basis:0) bounds the table to the panel height so
        // its body scrolls instead of overflowing.
        BeginHorizontal(idManager.AllocateDynamicID("consoleFill"),
                        theme.flexFillRowStyleRef,
                        LayoutOverride::Auto().FlexGrow(1));
        p.logTableState.rowStyle         = views::GetStyles(*this, viewsContext).listRowStyleRef;
        p.logTableState.cellStyle        = logCellStyleRef;
        if (!p.logColumns.empty())
            p.logColumns[0].column.cellStyle = logCellTimeStyleRef; // styles change on a theme reload
        p.logTableState.showHeaders      = false;
        p.logTableState.columnSeparators = false;
        views::VirtualTable(*this, viewsContext, idManager.AllocateDynamicID("consoleLog"),
                     p.logTableState,
                     columnSpan, int(p.logVisible.size()), 0, logTableStyleRef,
                     LayoutOverride{}.FlexGrow(1));
        EndHorizontal();

        // The detail pane sits after the sizer, so the drag delta is inverted.
        {
            const tachyon::ID sizerID = idManager.AllocateDynamicID("logDetailSizer");
            tachyon::Element sizer{};
            sizer.id       = sizerID;
            sizer.styleRef = logDetailSizerStyleRef;
            sizer.state    = guiStateManager.GetCurrentState(sizerID);
            sizer.eventHandler = tachyon::MakeVerticalSizerHandler(
                guiStateManager, elementStorage, p.logDetailHeight, 48, 480, nullptr, nullptr, /*invert*/ true, styleManager.GetUIScale());
            auto sRes = elementStorage.Add(std::move(sizer), tachyon::LayoutOverride::FixedHeight(4));
            VERIFY(sRes.status);
            VERIFY(windowRegistry.Add(sRes.ref));
        }

        // Detail pane (bottom): the selected entry's full text, with clickable
        // file:line links. Height is driven by the sizer above.
        BeginVertical(idManager.AllocateDynamicID("logDetailPane"),
                      logDetailPaneStyleRef,
                      tachyon::LayoutOverride::Auto().FixedHeight(CssPx(p.logDetailHeight)).NoGrow().NoShrink());
        {
            const int sel = p.SelectedLogEntry();
            if (sel != p.logDetailSel || p.logDetailLinkStyle != theme.linkStyle) p.RebuildLogDetail(sel, theme.linkStyle);

            // No selection (or the entry has no text) -> leave the pane empty.
            if (!p.logDetailRuns.empty())
            {
                // Selectable + copyable read-only rich text, keeping the styled, clickable
                // file:line links. Clicking a link prints "Open file:line" (a stand-in for a
                // real editor jump). Uses a stable id so selection/focus survive across frames.
                // A name of its own, so its focus and selection last from frame to frame.
                SelectableText(idManager.AllocateDynamicID("logDetailText"),
                    std::span<tachyon::ContentRun>(p.logDetailRuns.data(), p.logDetailRuns.size()),
                    [&p](intptr_t contentId)
                    {
                        for (const auto& lk : p.logDetailLinks)
                            if (lk.id == contentId) { TACHYON_LOG_INFO(kLogShowcase, "open {}:{}", lk.file, lk.line); break; }
                    },
                    logDetailTextStyleRef, tachyon::LayoutOverride::Auto().FlexGrow(1));
            }
        }
        EndVertical();
    }

}
