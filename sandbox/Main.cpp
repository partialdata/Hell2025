#include "StandaloneScene.h"

#include "Hell/Backend/BackEnd.h"

int main() {
    const Hell::BackEnd::StartupSettings settings{
        .title = "Hell Sandbox",
        .windowedWidth = 960,
        .windowedHeight = 540,
        .loadAssets = false,
    };
    return RunStandaloneScene("res/sandbox-room.json", settings);
}
