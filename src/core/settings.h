#pragma once
// Saves/loads EngineConfig as a small key=value file:
//   Windows: %APPDATA%\ddp2colorlight\settings.ini
//   Linux:   $XDG_CONFIG_HOME/ddp2colorlight/settings.ini (~/.config/...)

#include "engine.h"

#include <string>

std::string settingsPath();
bool loadSettings(EngineConfig& cfg);
bool saveSettings(const EngineConfig& cfg);
