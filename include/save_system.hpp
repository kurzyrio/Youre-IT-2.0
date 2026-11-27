#pragma once

#include "game_types.hpp"
#include <string>

namespace yit {

bool SaveGameToDisk(const GameContext& ctx, const std::string& path = "save_slot.json");
bool LoadGameFromDisk(GameContext& ctx, const std::string& path = "save_slot.json");
void RefreshSaveSummary(SaveSummary& out, const std::string& path = "save_slot.json");

bool SaveSettingsToDisk(const SettingsState& settings, bool borderlessFullscreen,
                        const std::string& path = "settings.json");
bool LoadSettingsFromDisk(SettingsState& settings, bool& borderlessFullscreen,
                          const std::string& path = "settings.json");

} // namespace yit
