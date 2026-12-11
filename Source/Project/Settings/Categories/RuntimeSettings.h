#pragma once

#include "../ProjectSettingsCore.h"

namespace Transdersal::ProjectSettings::Categories {

// Registers runtime settings into the given registry.
void RegisterRuntimeSettings(ProjectSettingsRegistry& registry);

} // namespace Transdersal::ProjectSettings::Categories
