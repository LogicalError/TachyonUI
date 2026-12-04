// Every static ID the library makes is given back: when what holds it goes (a closed panel,
// a layout or documents released), and at Cleanup for the ones the application keeps itself.

#include <gtest/gtest.h>

#include "headless_gui_app.h"
#include <gui_color/gui_color.h>

#include <gui_docking/gui_dock_node.h>
#include <gui_controls/gui_menu_manager.h>
#include <gui_dialogs/gui_dialogs.h>
#include <gui_docking/gui_docking.h>

namespace tachyon
{
    using GUITest::HeadlessGUIApp;

    namespace
    {
        class StaticIDReleaseTest : public ::testing::Test
        {
        protected:
            HeadlessGUIApp app;
            docking::Context dockingContext;
            color::Context colorContext;
            dialogs::Context dialogContext;
            void SetUp() override { ASSERT_TRUE(app.Initialize()); }
            void TearDown() override { docking::Cleanup(app, dockingContext); dialogs::Cleanup(app, dialogContext); color::Cleanup(app, colorContext); app.Cleanup(); }
        };

        // A panel CreatePanel made an ID for goes with that ID when its tab is closed; one given
        // an ID of the app's keeps it, for the app to release.
        TEST_F(StaticIDReleaseTest, AClosedPanelsIDGoesBackUnlessItWasTheApps)
        {
            docking::DockingLayout layout;
            const ID made = docking::CreatePanel(app, dockingContext, layout.panels, "Made", IconID::Invalid, [] {});
            const ID given = app.idManager.CreateStaticID();
            docking::CreatePanel(app, dockingContext, layout.panels, given, "Given", IconID::Invalid, [] {});
            layout.root = docking::MakeLeaf({ made, given });

            docking::CloseDockedPanel(app, dockingContext, layout, *layout.root, 0);
            EXPECT_FALSE(app.idManager.IsStaticIDValid(made));
            docking::CloseDockedPanel(app, dockingContext, layout, *layout.root, 0);
            EXPECT_TRUE(app.idManager.IsStaticIDValid(given)) << "the app's own";
            EXPECT_TRUE(layout.panels.empty());
            EXPECT_TRUE(app.idManager.ReleaseStaticID(given));
        }

        // Releasing a layout gives back its panels' IDs and its tree's, and empties it.
        TEST_F(StaticIDReleaseTest, ReleasingALayoutGivesBackItsPanelsAndTree)
        {
            const size_t before = app.idManager.GetStaticIDCount();
            const ID containerID = app.idManager.CreateStaticID();
            docking::DockingLayout layout;
            int disables = 0;
            const ID a = docking::CreatePanel(app, dockingContext, layout.panels, "A", IconID::Invalid, [] {}, {}, {}, [&] { disables++; });
            const ID b = docking::CreatePanel(app, dockingContext, layout.panels, "B", IconID::Invalid, [] {});
            layout.root = docking::MakeSplit(docking::DockSplitMode::LeftPinned, 200, docking::MakeLeaf({ a }), docking::MakeLeaf({ b }));
            app.Frame([&] {
                app.BeginRootWindow();
                docking::BeginDockingContainer(app, dockingContext, containerID, &layout, LayoutOverride{}.Size(800, 600));
                docking::EndDockingContainer(app, dockingContext);
                app.EndRootWindow();
                dialogs::EndGUI(app, dialogContext);
            });
            ASSERT_GT(app.idManager.GetStaticIDCount(), before + 3) << "test setup: the tree has IDs";

            docking::ReleaseDockingLayout(app, dockingContext, layout);
            EXPECT_EQ(disables, 1) << "a shown panel is hidden first";
            EXPECT_TRUE(layout.panels.empty());
            EXPECT_EQ(layout.root, nullptr);
            app.idManager.ReleaseStaticID(containerID);
            EXPECT_EQ(app.idManager.GetStaticIDCount(), before);
        }

        // Closing every document gives back each one's IDs and its panels'.
        TEST_F(StaticIDReleaseTest, ClosingAllDocumentsGivesBackTheirIDs)
        {
            const size_t before = app.idManager.GetStaticIDCount();
            docking::DocumentSet set;
            for (const char* name : { "Forest", "Desert" })
            {
                docking::Document& document = docking::CreateDocument(app, dockingContext, set, name, ".level", "level", IconID::Invalid);
                document.layout.root = docking::MakeLeaf({ docking::CreatePanel(app, dockingContext, document.layout.panels, "Scene", IconID::Invalid, [] {}) });
            }
            docking::CloseAllDocuments(app, dockingContext, set);
            EXPECT_TRUE(set.documents.empty());
            EXPECT_EQ(app.idManager.GetStaticIDCount(), before);
        }

        // What the application keeps for itself (its popup and drag windows, menus, toasts,
        // torn-off windows) goes back at Cleanup: none is left.
        TEST_F(StaticIDReleaseTest, CleanupGivesBackTheApplicationsOwnIDs)
        {
            dialogs::ShowToast(app, dialogContext, { .title = "Saved" });
            app.Frame([&] {
                app.BeginRootWindow();
                dialogs::Toasts(app, dialogContext);
                app.EndRootWindow();
                dialogs::EndGUI(app, dialogContext);
            });
            const ID trigger = app.idManager.CreateStaticID();
            (void)app.menuManager.PopupWindowFor(trigger, app.idManager);
            (void)app.menuManager.GetOrCreateNextLevel(app.idManager);
            app.idManager.ReleaseStaticID(trigger);
            colorContext.picker.windowID    = app.idManager.CreateStaticID();
            colorContext.gradientEditor.windowID = app.idManager.CreateStaticID();

            docking::DockingLayout home;
            auto fw = std::make_unique<docking::FloatingDockWindow>();
            fw->windowID = app.idManager.CreateStaticID();
            fw->layout.root = docking::MakeLeaf({ docking::CreatePanel(app, dockingContext, fw->layout.panels, "Torn off", IconID::Invalid, [] {}) });
            fw->home = &home;
            dockingContext.floatingDockWindows.push_back(std::move(fw));

            ASSERT_GT(app.idManager.GetStaticIDCount(), 0u);
            docking::Cleanup(app, dockingContext); dialogs::Cleanup(app, dialogContext); color::Cleanup(app, colorContext); app.Cleanup();
            EXPECT_EQ(app.idManager.GetStaticIDCount(), 0u);
            EXPECT_TRUE(dockingContext.floatingDockWindows.empty());
        }
    }
}
