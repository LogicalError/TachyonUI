// Extensions: state and hooks a library outside GUIApplication keeps per application
// (GUIApplication::Extension<T>), made on first use and run along with the app's frames,
// theme loads and cleanup.

#include <gtest/gtest.h>

#include "headless_gui_app.h"

#include <gui_controls/gui_app_extension.h>

#include <string>
#include <vector>

namespace
{
    using namespace tachyon;
    using GUITest::HeadlessGUIApp;

    // What the extensions did, in order, across every app in a test.
    std::vector<std::string>& Calls()
    {
        static std::vector<std::string> calls;
        return calls;
    }

    class Recorder : public AppExtension
    {
    public:
        explicit Recorder(GUIApplication& app) : AppExtension(app) { Calls().push_back("made"); }
        ~Recorder() override { Calls().push_back("destroyed"); }

        void OnStylesLoaded() override
        {
            // Looked up here, as an extension's own styles are.
            buttonStyle = app.theme.GetStyle("button");
            Calls().push_back("styles");
        }
        void OnPostConstruct(float) override { Calls().push_back("post-construct"); }
        void OnEndFrame() override           { Calls().push_back("end-frame"); }
        void OnCleanup() override            { Calls().push_back("cleanup"); }

        StyleRef buttonStyle{};
        int      value = 0;
    };

    class Other : public AppExtension
    {
    public:
        explicit Other(GUIApplication& app) : AppExtension(app) {}
    };

    class AppExtensionTest : public ::testing::Test
    {
    protected:
        void SetUp() override { Calls().clear(); }
    };

    TEST_F(AppExtensionTest, OneObjectPerTypeAndApp)
    {
        HeadlessGUIApp a, b;
        ASSERT_TRUE(a.Initialize());
        ASSERT_TRUE(b.Initialize());
        Recorder& first = a.Extension<Recorder>();
        first.value = 7;
        EXPECT_EQ(&a.Extension<Recorder>(), &first);
        EXPECT_EQ(a.Extension<Recorder>().value, 7);
        EXPECT_NE(&b.Extension<Recorder>(), &first);
        EXPECT_EQ(b.Extension<Recorder>().value, 0);
        EXPECT_NE(static_cast<AppExtension*>(&a.Extension<Other>()), static_cast<AppExtension*>(&first));
        EXPECT_EQ(&first.app, &a);
    }

    TEST_F(AppExtensionTest, MadeOnFirstUseWithTheStylesAlreadyLoaded)
    {
        HeadlessGUIApp app;
        ASSERT_TRUE(app.Initialize());
        EXPECT_TRUE(Calls().empty());
        const Recorder& recorder = app.Extension<Recorder>();
        EXPECT_EQ(Calls(), (std::vector<std::string>{ "made", "styles" }));
        EXPECT_EQ(recorder.buttonStyle, app.theme.GetStyle("button"));
    }

    TEST_F(AppExtensionTest, MadeBeforeTheStylesLoadGetsThemWhenTheyDo)
    {
        HeadlessGUIApp app;
        GUIApplication::InitializeOptions options;
        options.loadStyles = false;
        ASSERT_TRUE(app.Initialize(options));
        app.Extension<Recorder>();
        EXPECT_EQ(Calls(), (std::vector<std::string>{ "made" }));
        ASSERT_TRUE(app.InitializeStyles());
        EXPECT_EQ(Calls(), (std::vector<std::string>{ "made", "styles" }));
    }

    TEST_F(AppExtensionTest, RunsWithEachFrame)
    {
        HeadlessGUIApp app;
        ASSERT_TRUE(app.Initialize());
        app.Extension<Recorder>();
        Calls().clear();
        app.Frame([] {});
        EXPECT_EQ(Calls(), (std::vector<std::string>{ "post-construct", "end-frame" }));
    }

    TEST_F(AppExtensionTest, CleanedUpAndDestroyedWithTheApp)
    {
        HeadlessGUIApp app;
        ASSERT_TRUE(app.Initialize());
        app.Extension<Recorder>();
        Calls().clear();
        app.Cleanup();
        EXPECT_EQ(Calls(), (std::vector<std::string>{ "cleanup", "destroyed" }));
        // Used again after cleanup, it's a new one.
        Calls().clear();
        app.Extension<Recorder>();
        EXPECT_EQ(Calls().front(), "made");
    }
}
