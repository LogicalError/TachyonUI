#include "application.h"

#include <gui_core/diagnostics/gui_logging.h>

#if TACHYON_SDL
#include <gui_core/windows/sdl/gui_window_backend_sdl.h>
#include <gui_docking/gui_docking.h>
#endif

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string_view>

static constexpr tachyon::Diagnostics::LogCategory kLogShowcase = tachyon::Diagnostics::MakeLogCategory("showcase");

//
// This project is for testing and prototyping GUI features, so we can iterate on them quickly without worrying about organization / structure / etc. 
//

int main(int argc, char* argv[])
{
    tachyon::Application* application = new tachyon::Application();
    // Its own style file, icons, fallback fonts and saved state live in workdirectory/,
    // so it runs from any folder.
    application->SetResourceRoot(TACHYON_RESOURCE_DIR);

    // --ui-scale <factor>: zoom the UI on top of the OS display scale (e.g. 1.5).
    // --theme <palette>: start with another palette, e.g. themes/light.css.
    // --panel <title>: bring that panel to the front of its tab group, e.g. Inspector
    //                  (repeatable).
    // --float <title>: start with that panel in its own window (repeatable).
    // --files <folder>: the folder the Files panel shows (a copy: it's never written to);
    //                   the workdirectory without it.
    // --capture <folder>: saves every panel, in the dark and the light theme, as
    //                     <folder>/<theme>/<docking::Panel>.png, and quits.
    // --bench <frames>: draws every frame with the profiler on, prints each scope's mean
    //                   time per frame over <frames> frames, and quits.
    // --graphics <api>: render with vulkan, d3d12, metal, sdlgpu or none (no GPU); the default backend
    //                   without it.
    tachyon::GUIApplication::InitializeOptions initializeOptions;
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (std::string_view(argv[i]) == "--ui-scale")
            application->SetUIScale(std::strtof(argv[i + 1], nullptr));
        else if (std::string_view(argv[i]) == "--theme")
            application->SetStartTheme(argv[i + 1]);
        else if (std::string_view(argv[i]) == "--panel")
            application->AddStartPanel(argv[i + 1]);
        else if (std::string_view(argv[i]) == "--float")
            application->AddFloatPanel(argv[i + 1]);
        else if (std::string_view(argv[i]) == "--files")
            application->SetFilesRoot(argv[i + 1]);
        else if (std::string_view(argv[i]) == "--capture")
            application->SetCaptureDir(argv[i + 1]);
        else if (std::string_view(argv[i]) == "--bench")
        {
            const int frames = std::atoi(argv[i + 1]);
            if (frames <= 0)
                TACHYON_LOG_WARNING(kLogShowcase, "--bench {}: not a number of frames (1 frame)", argv[i + 1]);
            application->SetBenchFrames(std::max(1, frames));
        }
        else if (std::string_view(argv[i]) == "--graphics")
        {
            const std::string_view api = argv[i + 1];
            if (api == "vulkan")      initializeOptions.graphicsAPI = tachyon::GraphicsAPI::Vulkan;
            else if (api == "d3d12")  initializeOptions.graphicsAPI = tachyon::GraphicsAPI::D3D12;
            else if (api == "metal")  initializeOptions.graphicsAPI = tachyon::GraphicsAPI::Metal;
            else if (api == "sdlgpu") initializeOptions.graphicsAPI = tachyon::GraphicsAPI::SDLGPU;
            else if (api == "none")   initializeOptions.graphicsAPI = tachyon::GraphicsAPI::None;
            else TACHYON_LOG_WARNING(kLogShowcase, "--graphics {}: not vulkan, d3d12, sdlgpu or none (ignored)", api);
        }
    }
#if TACHYON_SDL
    // A capture drives itself with injected input: a click elsewhere on the desktop while it
    // runs mustn't reach the menus and dialogs it opened.
    if (application->IsCapturing())
    {
        tachyon::SDLWindowBackend::Options options;
        options.physicalButtons = false;
        application->SetWindowBackend(std::make_unique<tachyon::SDLWindowBackend>(options));
    }
#endif

    int returnCode = EXIT_FAILURE;
    try
    {
        if (application->Initialize(initializeOptions))
        {
            // A bench drives the frames itself, back to back: Run would pace them to the display,
            // and the CPU would idle between them at a clock that varies run to run.
            tachyon::Result<void> runResult;
            if (application->IsBenching())
            {
                while (runResult && application->UpdateFrame())
                    if ((runResult = application->RecordFrame()))
                        application->PresentFrame();
            }
            else
                runResult = application->Run();
            // A capture or a bench leaves the saved layout and theme as they were.
            if (!application->IsCapturing() && !application->IsBenching())
                if (std::ofstream file(application->ResourceFile(tachyon::kUIStateFile), std::ios::binary); file)
                    file << application->SaveUIState();
            application->Cleanup();
            if (runResult)
            {
				returnCode = EXIT_SUCCESS;
			} else
			{
				TACHYON_LOG_ERROR(kLogShowcase, "Application::Run failed: {}", runResult.GetError().message);
				fflush(stderr);
            }
        } else
        {
            TACHYON_LOG_ERROR(kLogShowcase, "Application::Initialize failed");
            fflush(stderr);
        }
    }
    catch (const std::exception& e)
    {
        TACHYON_LOG_CRITICAL(kLogShowcase, "Unhandled exception: {}", e.what());
        fflush(stderr);
        returnCode = EXIT_FAILURE;
    }
	delete application;
    return returnCode;
}

