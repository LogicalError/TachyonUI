// Docking: a few panels in a dock layout. Drag a tab to move a panel, onto
// another leaf to dock it there, or outside the window to float it.
#include <gui_controls/gui_application.h>

#include <cstdio>
#include <gui_docking/gui_dock_node.h>
#include <gui_docking/gui_docking.h>

#include <string>

class DockingApp : public tachyon::GUIApplication
{
public:
    tachyon::Result<void> Initialize(const InitializeOptions& options = {}) override
    {
        if (tachyon::Result<void> result = GUIApplication::Initialize(options); !result)
            return result;
        tachyon::docking::Install(*this, dockingContext);
        windowID = idManager.CreateStaticID();
        dockID   = idManager.CreateStaticID();

        // Panels are created once; each draws its content in its callback.
        const tachyon::IconID noIcon = tachyon::IconID::Invalid;
        const tachyon::ID scene   = tachyon::docking::CreatePanel(*this, dockingContext, layout.panels, "Scene",   noIcon, [this] { ScenePanel(); });
        const tachyon::ID details = tachyon::docking::CreatePanel(*this, dockingContext, layout.panels, "Details", noIcon, [this] { DetailsPanel(); });
        const tachyon::ID log     = tachyon::docking::CreatePanel(*this, dockingContext, layout.panels, "Log",     noIcon, [this] { Text("Nothing logged yet."); });
        const tachyon::ID help    = tachyon::docking::CreatePanel(*this, dockingContext, layout.panels, "Help",    noIcon, [this] { Text("Drag the tabs around."); });

        // Left column of 220 px, the rest split over a 150 px bottom row.
        layout.root = tachyon::docking::MakeSplit(tachyon::docking::DockSplitMode::LeftPinned, 220,
            tachyon::docking::MakeLeaf({ scene }),
            tachyon::docking::MakeSplit(tachyon::docking::DockSplitMode::BottomPinned, 150,
                tachyon::docking::MakeLeaf({ details, help }),
                tachyon::docking::MakeLeaf({ log })));
        return {};
    }

    void Cleanup() override
    {
        tachyon::docking::Cleanup(*this, dockingContext);
        GUIApplication::Cleanup();
    }

    void OnGUI() override
    {
        if (BeginWindow(windowID, "Docking", theme.mainWindowStyleRef, tachyon::LayoutOverride::FixedSize(900, 600).Centered()))
        {
            tachyon::docking::BeginDockingContainer(*this, dockingContext, dockID, &layout, tachyon::LayoutOverride::Auto());
            tachyon::docking::EndDockingContainer(*this, dockingContext);
            // Panels dragged out of the window get their own OS windows, owned by this one.
            tachyon::docking::EmitFloatingDockWindows(*this, dockingContext);
        }
        EndWindow();
    }

private:
    void ScenePanel()
    {
        for (int i = 0; i < 4; ++i)
            Button("Object " + std::to_string(i), [this, i] { selected = i; }, tachyon::LayoutOverride{}.NoGrow());
    }

    void DetailsPanel()
    {
        Text("Selected object " + std::to_string(selected));
        BeginLabelGroup();
        DragLabel("Scale");
        Field(scale);
        EndLabelGroup();
    }

    tachyon::ID            windowID = tachyon::ID::Invalid();
    tachyon::ID            dockID   = tachyon::ID::Invalid();
    tachyon::docking::DockingLayout layout;
    tachyon::docking::Context dockingContext;   // docking's state: the panels' windows, drags
    int                    selected = 0;
    float                  scale    = 1.0f;
};

int main()
{
    DockingApp app;
    tachyon::Result<void> result = app.Initialize();
    if (result)
        result = app.Run();
    app.Cleanup();
    if (!result)
    {
        std::fprintf(stderr, "%s\n", result.GetError().message.c_str());
        return 1;
    }
    return 0;
}
