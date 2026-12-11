#include "ExtensionRegistries.h"

#include <algorithm>

namespace Transdersal::Plugin {

std::size_t ExtensionRegistries::PurgePlugin(const std::string& plugin_id) noexcept {
    std::size_t removed = 0;
    auto purge = [&](auto& vec) {
        const auto before = vec.size();
        vec.erase(std::remove_if(vec.begin(), vec.end(),
            [&](const auto& entry) { return entry.plugin_id == plugin_id; }),
            vec.end());
        removed += before - vec.size();
    };
    purge(editor_panels);
    purge(editor_menus);
    purge(asset_importers);
    purge(asset_types);
    purge(component_types);
    purge(runtime_subsystems);
    purge(engine_services);
    return removed;
}

bool ExtensionRegistries::HasActiveEntries(const std::string& plugin_id) const noexcept {
    const auto any_active = [&](const auto& vec) {
        return std::any_of(vec.begin(), vec.end(),
            [&](const auto& entry) { return entry.plugin_id == plugin_id && entry.active; });
    };
    return any_active(editor_panels) || any_active(editor_menus) ||
        any_active(asset_importers) || any_active(asset_types) ||
        any_active(component_types) || any_active(runtime_subsystems) ||
        any_active(engine_services);
}

} // namespace Transdersal::Plugin
