#include "Diagnostic.h"

#include <sstream>

namespace Transdersal::Scripting::Diagnostics {

void DiagnosticCollector::AddError(const std::string& file, int line, int column,
    const std::string& message, const std::string& code) {
    diagnostics_.push_back({DiagnosticSeverity::Error, file, line, column, message, code});
    errorCount_++;
}

void DiagnosticCollector::AddWarning(const std::string& file, int line, int column,
    const std::string& message, const std::string& code) {
    diagnostics_.push_back({DiagnosticSeverity::Warning, file, line, column, message, code});
    warningCount_++;
}

void DiagnosticCollector::AddInfo(const std::string& file, int line, int column,
    const std::string& message, const std::string& code) {
    diagnostics_.push_back({DiagnosticSeverity::Info, file, line, column, message, code});
}

void DiagnosticCollector::Clear() noexcept {
    diagnostics_.clear();
    errorCount_ = 0;
    warningCount_ = 0;
}

std::string DiagnosticCollector::Format() const noexcept {
    std::ostringstream oss;
    for (const auto& d : diagnostics_) {
        const char* sev = (d.severity == DiagnosticSeverity::Error) ? "Error" :
                          (d.severity == DiagnosticSeverity::Warning) ? "Warning" : "Info";
        oss << d.file << ":" << d.line << ":" << d.column << " "
            << sev << ": " << d.message << "\n";
    }
    return oss.str();
}

} // namespace Transdersal::Scripting::Diagnostics
