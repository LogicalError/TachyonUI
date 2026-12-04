#include <gui_views/gui_views.h>
#include <gui_views/controls_table_internal.h>

namespace tachyon::views
{

    // Settings panel: page tree | sizer | selected page's render callback.
    // SettingsPanelState owns only selection + tree width; page content state
    // belongs to the application and is captured by each render lambda.
    void RenderSettingsPanel(GUIApplication& app, Context& context, SettingsPanelState& state)
    {
        const Styles& styles = GetStyles(app, context);
        // flexFillRow (flex-basis:0 + grow:1) bounds the split to the panel height so an
        // overflowing page scrolls inside its own viewport. Must hold down the whole chain.
        app.BeginHorizontal(app.idManager.AllocateDynamicID(),
                        app.theme.flexFillRowStyleRef,
                        tachyon::LayoutOverride::Auto().FlexGrow(1));

        // Left: flat page tree. Selection lives on internal.tableState as sub-range row IDs and is
        // translated to/from state.selectedID. Consume a click into selectedID before
        // seeding selectedRowID from it, or the seed overwrites the click.
        {
            // Sync page list -> flat rows. depth=0 throughout.
            state.internal.rows.clear();
            state.internal.rows.reserve(state.pages.size());
            for (size_t i = 0; i < state.pages.size(); ++i)
            {
                TreeViewRow r{};
                r.id    = state.pages[i].id;
                r.name  = state.pages[i].name;
                r.depth = 0;
                r.icon  = state.pages[i].icon;
                state.internal.rows.push_back(std::move(r));
            }
            RebuildTreeViewIndex(state.internal.rows);

            // 1. Consume any pending click; for a flat list the sub-range index is the page index.
            if (state.internal.tableState.selectedRowID.GetMode() == tachyon::IDMode::SubRange)
            {
                const int idx =
                    static_cast<int>(state.internal.tableState.selectedRowID.value.subRangeParts.index);
                if (idx >= 0 && idx < int(state.pages.size()))
                    state.selectedID = state.pages[idx].id;
            }

            // 2. Seed selectedRowID from selectedID (programmatic changes, first frame).
            int selFlat = -1;
            for (size_t i = 0; i < state.pages.size(); ++i)
                if (state.pages[i].id == state.selectedID) { selFlat = int(i); break; }
            if (selFlat >= 0
                && state.internal.tableState.internal.rowsRangeID != tachyon::ID::Invalid())
            {
                const tachyon::ID expected = app.idManager.GetSubID(
                    state.internal.tableState.internal.rowsRangeID,
                    static_cast<uint32_t>(selFlat));
                if (state.internal.tableState.selectedRowID != expected)
                    state.internal.tableState.selectedRowID = expected;
            }

            const tachyon::ID treeID = app.idManager.AllocateDynamicID();
            VirtualTreeView(app, context, treeID, state.internal.rows, state.internal.visibleIdx,
                            state.internal.tableState, styles.settingsPageSelectionRef,
                            tachyon::LayoutOverride::Auto().FixedWidth(state.treeWidth).NoGrow(),
                            state.header);
        }

        // Middle: draggable sizer, drawn as a 1px line.
        {
            tachyon::ID sizerID = app.idManager.AllocateDynamicID();
            tachyon::Element sizer{};
            sizer.id       = sizerID;
            sizer.styleRef = styles.settingsSizerStyleRef;
            sizer.state    = app.guiStateManager.GetCurrentState(sizerID);
            sizer.eventHandler = tachyon::MakeHorizontalSizerHandler(
                app.guiStateManager, app.elementStorage, state.treeWidth.value, 120, 500, nullptr, nullptr, false, app.styleManager.GetUIScale());
            auto sRes = app.elementStorage.Add(std::move(sizer), tachyon::LayoutOverride::FixedWidth(4));
            VERIFY(sRes.status);
            VERIFY(app.windowRegistry.Add(sRes.ref));
        }

        // Right: page content (dock-content layout plus left padding off the sizer).
        tachyon::ID contentID = app.idManager.AllocateDynamicID();
        tachyon::Element content{};
        content.id       = contentID;
        content.styleRef = styles.settingsPageStyleRef;
        content.state    = app.guiStateManager.GetCurrentState(contentID);
        auto cRes = app.elementStorage.Add(std::move(content), tachyon::LayoutOverride::Auto().FlexGrow(1));
        VERIFY(cRes.status);
        VERIFY(app.windowRegistry.Add(cRes.ref));
        VERIFY(app.elementStorage.BeginChildren());

        // Render the selected page; a stale selection renders nothing.
        for (const auto& page : state.pages)
        {
            if (page.id == state.selectedID)
            {
                if (page.render) page.render();
                break;
            }
        }

        VERIFY(app.elementStorage.EndChildren()); // content
        app.EndHorizontal();                      // split
    }
}