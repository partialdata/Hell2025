#pragma once

namespace Hell::BackEnd { struct StartupSettings; }

int RunStandaloneScene(const char* scenePath, const Hell::BackEnd::StartupSettings& settings);
