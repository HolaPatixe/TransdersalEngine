#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace Transdersal::Scripting {

struct SourceLocation {
    std::string file;
    int line = 0;
    int column = 0;
};

struct SourceMapEntry {
    int luaLine = 0;
    int luaColumn = 0;
    SourceLocation tslLocation;
};

class SourceMap {
public:
    SourceMap() = default;
    ~SourceMap() = default;

    void AddEntry(int luaLine, int luaColumn, const std::string& tslFile,
        int tslLine, int tslColumn);

    SourceLocation Lookup(int luaLine, int luaColumn) const noexcept;

    bool Empty() const noexcept { return entries_.empty(); }

private:
    std::vector<SourceMapEntry> entries_;
};

} // namespace Transdersal::Scripting
