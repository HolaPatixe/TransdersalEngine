#pragma once

#include "AST.h"
#include "../Diagnostics/Diagnostic.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Transdersal::Scripting {

class SemanticAnalyzer {
public:
    SemanticAnalyzer() = default;
    ~SemanticAnalyzer() = default;

    bool Analyze(TSL::ASTNode* program, Diagnostics::DiagnosticCollector& collector);

private:
    void AnalyzeClass(TSL::ASTNode* classNode, Diagnostics::DiagnosticCollector& collector);
    void AnalyzeExpression(TSL::ASTNode* expr, Diagnostics::DiagnosticCollector& collector);
    void AnalyzeStatement(TSL::ASTNode* stmt, Diagnostics::DiagnosticCollector& collector);
    void AnalyzeVariableDecl(TSL::ASTNode* decl, Diagnostics::DiagnosticCollector& collector,
        bool isPublic, bool isPrivate, bool isExposed);
    void AnalyzeEventDecl(TSL::ASTNode* decl, Diagnostics::DiagnosticCollector& collector);

    bool IsPublic(TSL::ASTNode* decl) const noexcept;
    bool IsPrivate(TSL::ASTNode* decl) const noexcept;
    bool IsExposed(TSL::ASTNode* decl) const noexcept;

    std::unordered_set<std::string> declaredVariables_;
    std::unordered_set<std::string> declaredEvents_;
    std::string currentClassName_;
    bool inPublicBlock_ = false;
    bool inPrivateBlock_ = false;
};

} // namespace Transdersal::Scripting
