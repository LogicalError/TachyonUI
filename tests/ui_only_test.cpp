// An app that links the UI libraries alone (gui_core and gui_controls) and brings its own
// backends: no backend library is linked into this program, so none is registered, and the
// app runs on backends of its own (here the null ones).

#include <gtest/gtest.h>

#include <gui_controls/gui_application.h>
#include <gui_core/graphics/gui_default_graphics_context.h>
#include <gui_core/graphics/null/gui_null_graphics_context.h>
#include <gui_core/windows/null/gui_null_window_backend.h>

#include <memory>
#include <string>

namespace
{
    using namespace tachyon;

    class UIOnlyApp : public GUIApplication
    {
    public:
        ID  windowID = ID::Invalid();
        int frames   = 0;
        int clicks   = 0;

        void OnGUI() override
        {
            if (windowID == ID::Invalid())
                windowID = idManager.CreateStaticID();
            if (BeginWindow(windowID, "UI only", LayoutOverride{}.Size(320, 160)))
                Button("Count", [this] { ++clicks; });
            EndWindow();
            if (++frames == 3)
                applicationQuit = true;
        }
    };

    TEST(UIOnly, NoGraphicsBackendIsRegistered)
    {
        EXPECT_EQ(CreateGraphicsContext(GraphicsAPI::Vulkan), nullptr);
        EXPECT_EQ(CreateGraphicsContext(GraphicsAPI::D3D12), nullptr);
        EXPECT_EQ(CreateGraphicsContext(GraphicsAPI::SDLGPU), nullptr);
        EXPECT_EQ(CreateGraphicsContext(GraphicsAPI::Metal), nullptr);
        const std::unique_ptr<GraphicsContext> fallback = CreateDefaultGraphicsContext();
        ASSERT_NE(fallback, nullptr);
        EXPECT_EQ(fallback->GetAPI(), GraphicsAPI::None) << "the null backend, the only one there";
    }

    // Without a window backend of its own, an app that links no backend library is told which
    // library to link, rather than starting with nothing on screen.
    TEST(UIOnly, InitializeNamesTheDefaultsWhenNoWindowBackendIsSet)
    {
        UIOnlyApp app;
        app.SetGraphicsBackend(std::make_unique<NullGraphicsContext>());
        const Result<void> result = app.Initialize();
        EXPECT_FALSE(result);
        if (!result)
        {
            EXPECT_NE(result.GetError().message.find("gui_backend_default"), std::string::npos) << result.GetError().message;
        }
        app.Cleanup();
    }

    TEST(UIOnly, RunsOnBackendsOfItsOwn)
    {
        UIOnlyApp app;
        app.SetGraphicsBackend(std::make_unique<NullGraphicsContext>());
        app.SetWindowBackend(std::make_unique<NullWindowBackend>());
        const Result<void> init = app.Initialize();
        ASSERT_TRUE(init) << init.GetError().message;
        EXPECT_EQ(app.graphicsContext->GetAPI(), GraphicsAPI::None);
        // Nothing here wakes an app that sleeps until something changes.
        app.SetRedrawMode(RedrawMode::Always);
        EXPECT_TRUE(app.Run());
        EXPECT_EQ(app.frames, 3);
        app.Cleanup();
    }
}
