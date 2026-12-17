#pragma once
#include "ProgramState.h"

namespace Hell::BackEnd { struct StartupSettings; }

namespace Unloved {
    Hell::BackEnd::StartupSettings GetEngineStartupSettings();
    bool Init();
    void CleanUp();

    void BeginFrame();
    void Update();
    void Render();
    void EndFrame();

    void SetProgramState(ProgramState programState);
    ProgramState GetProgramState();
}
