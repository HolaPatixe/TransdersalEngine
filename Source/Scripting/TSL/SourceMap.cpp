#include "SourceMap.h"

#include <algorithm>

namespace Transdersal::Scripting {

void SourceMap::AddEntry(int luaLine, int luaColumn, const std::string& tslFile,
    int tslLine, int tslColumn) {
    entries_.push_back({luaLine, luaColumn, {tslFile, tslLine, tslColumn}});
}

SourceLocation SourceMap::Lookup(int luaLine, int luaColumn) const noexcept {
    SourceLocation defaultLoc;
    defaultLoc.line = luaLine;
    defaultLoc.column = luaColumn;

    const SourceMapEntry* best = nullptr;
    for (const auto& entry : entries_) {
        if (entry.luaLine <= luaLine) {
            if (!best || entry.luaLine > best->luaLine) {
                best = &entry;
            }
        }
    }

    if (best) {
        return best->tslLocation;
    }
    return defaultLoc;
}

} // namespace Transdersal::Scripting
