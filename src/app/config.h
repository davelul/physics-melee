#pragma once
#include <string>
#include "ui/ui.h"
// Settings as "key=value" lines next to the program.
void loadSettings(Settings& s, const std::string& path);
void saveSettings(const Settings& s, const std::string& path);
