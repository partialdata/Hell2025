#pragma once
#include "Hell/Common.h"
#include <cstdint>
#include <string>

namespace Hell::BackEnd {
    struct StartupSettings {
        API api = API::OPENGL;
        WindowedMode windowMode = WindowedMode::WINDOWED;
        std::string title = "Hell";
        // Leave both dimensions at zero to size the window from the primary monitor.
        int windowedWidth = 0;
        int windowedHeight = 0;
        uint32_t maxCompressedTextureResolution = 2048;
        bool loadAssets = true;
    };

    // Core
    bool Init(const StartupSettings& settings);
    void BeginFrame();
    void EndFrame();

    void CleanUp(); 

    // API
    void SetAPI(API api);
    const API GetAPI();

    // Cursor
    void SetCursor(int cursor);

    // Window
    void* GetWindowPointer();
    void SetWindowedMode(const WindowedMode& windowedMode);
    void ToggleFullscreen();
    void ForceCloseWindow();
    bool WindowIsOpen();
    bool WindowHasFocus();
    bool WindowHasNotBeenForceClosed();
    bool WindowIsMinimized();
    int GetWindowedWidth();
    int GetWindowedHeight();
    int GetCurrentWindowWidth();
    int GetCurrentWindowHeight();
    int GetDrawableWidth();
    int GetDrawableHeight();
    int GetFullScreenWidth();
    int GetFullScreenHeight();
    const WindowedMode& GetWindowedMode();

    // Render Targets
    void SetPresentTargetSize(int width, int height);
    int GetPresentTargetWidth();
    int GetPresentTargetHeight();
}
