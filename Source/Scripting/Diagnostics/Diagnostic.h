#pragma once

#include <string>
#include <vector>

namespace Transdersal::Scripting::Diagnostics {

enum class DiagnosticSeverity : std::uint8_t {
    Info,
    Warning,
    Error
};

struct Diagnostic {
    DiagnosticSeverity severity = DiagnosticSeverity::Error;
    std::string file;
    int line = 0;
    int column = 0;
    std::string message;
    std::string code;
};

class DiagnosticCollector {
public:
    DiagnosticCollector() = default;
    ~DiagnosticCollector() = default;

    void AddError(const std::string& file, int line, int column,
                  const std::string& message, const std::string& code = "");
    void AddWarning(const std::string& file, int line, int column,
                    const std::string& message, const std::string& code = "");
    void AddInfo(const std::string& file, int line, int column,
                 const std::string& message, const std::string& code = "");

    bool HasErrors() const noexcept { return errorCount_ > 0; }
    int ErrorCount() const noexcept { return errorCount_; }
    int WarningCount() const noexcept { return warningCount_; }

    const std::vector<Diagnostic>& Diagnostics() const noexcept { return diagnostics_; }
    void Clear() noexcept;

    std::string Format() const noexcept;

private:
    std::vector<Diagnostic> diagnostics_;
    int errorCount_ = 0;
    int warningCount_ = 0;
};

} // namespace Transdersal::Scripting::Diagnostics
