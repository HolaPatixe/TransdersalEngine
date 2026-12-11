#include "SemanticAnalyzer.h"

#include <algorithm>
#include <iostream>

namespace Transdersal::Scripting {

bool SemanticAnalyzer::Analyze(TSL::ASTNode* program, Diagnostics::DiagnosticCollector& collector) {
    if (!program) return false;

    declaredVariables_.clear();
    declaredEvents_.clear();
    currentClassName_.clear();

    for (auto& child : program->children) {
        if (child->type == TSL::NodeType::IncludeDecl) {
            continue;
        }
        if (child->type == TSL::NodeType::ClassDecl) {
            AnalyzeClass(child.get(), collector);
        }
    }

    return !collector.HasErrors();
}

bool SemanticAnalyzer::IsPublic(TSL::ASTNode* decl) const noexcept {
    return decl->text == "public";
}

bool SemanticAnalyzer::IsPrivate(TSL::ASTNode* decl) const noexcept {
    return decl->text == "private";
}

bool SemanticAnalyzer::IsExposed(TSL::ASTNode* decl) const noexcept {
    return decl->text == "exposed";
}

void SemanticAnalyzer::AnalyzeClass(TSL::ASTNode* classNode, Diagnostics::DiagnosticCollector& collector) {
    currentClassName_ = classNode->text;
    declaredVariables_.clear();
    declaredEvents_.clear();

    for (auto& member : classNode->children) {
        if (member->type == TSL::NodeType::AccessModifierBlock ||
            member->type == TSL::NodeType::ExposedBlock) {
            bool isPublic = member->text == "public";
            bool isPrivate = member->text == "private";
            bool isExposed = member->text == "exposed";

            inPublicBlock_ = isPublic;
            inPrivateBlock_ = isPrivate;

            for (auto& child : member->children) {
                if (child->type == TSL::NodeType::VariableDecl) {
                    AnalyzeVariableDecl(child.get(), collector, isPublic, isPrivate, isExposed);
                } else if (child->type == TSL::NodeType::EventDecl) {
                    AnalyzeEventDecl(child.get(), collector);
                }
            }

            inPublicBlock_ = false;
            inPrivateBlock_ = false;
        } else if (member->type == TSL::NodeType::VariableDecl) {
            AnalyzeVariableDecl(member.get(), collector, false, false, false);
        } else if (member->type == TSL::NodeType::EventDecl) {
            AnalyzeEventDecl(member.get(), collector);
        }
    }
}

void SemanticAnalyzer::AnalyzeVariableDecl(TSL::ASTNode* decl, Diagnostics::DiagnosticCollector& collector,
    bool isPublic, bool isPrivate, bool isExposed) {
    std::string varName = decl->text;
    size_t colonPos = varName.find("::");
    if (colonPos != std::string::npos) {
        varName = varName.substr(colonPos + 2);
    }

    if (declaredVariables_.count(varName)) {
        collector.AddError(decl->location.file, decl->location.line, decl->location.column,
            "Duplicate variable declaration '" + varName + "'", "TSL001");
        return;
    }
    declaredVariables_.insert(varName);

    if (decl->children.empty()) {
        collector.AddWarning(decl->location.file, decl->location.line, decl->location.column,
            "Variable '" + varName + "' has no initializer", "TSL002");
    }

    (void)isPublic; (void)isPrivate; (void)isExposed;
}

void SemanticAnalyzer::AnalyzeEventDecl(TSL::ASTNode* decl, Diagnostics::DiagnosticCollector& collector) {
    std::string eventName = decl->text;
    if (declaredEvents_.count(eventName)) {
        collector.AddError(decl->location.file, decl->location.line, decl->location.column,
            "Duplicate event declaration '" + eventName + "'", "TSL003");
        return;
    }
    declaredEvents_.insert(eventName);
}

void SemanticAnalyzer::AnalyzeExpression(TSL::ASTNode* expr, Diagnostics::DiagnosticCollector& collector) {
    if (!expr) return;

    switch (expr->type) {
    case TSL::NodeType::VariableRefExpr: {
        if (!declaredVariables_.count(expr->text)) {
            collector.AddError(expr->location.file, expr->location.line, expr->location.column,
                "Undefined variable '" + expr->text + "'", "TSL004");
        }
        break;
    }
    case TSL::NodeType::BinaryExpr: {
        AnalyzeExpression(expr->children[0].get(), collector);
        AnalyzeExpression(expr->children[1].get(), collector);
        break;
    }
    case TSL::NodeType::UnaryExpr: {
        AnalyzeExpression(expr->children[0].get(), collector);
        break;
    }
    case TSL::NodeType::LiteralExpr:
    case TSL::NodeType::AssignmentExpr:
        break;
    case TSL::NodeType::FunctionCallExpr:
        for (auto& arg : expr->children) {
            AnalyzeExpression(arg.get(), collector);
        }
        break;
    default:
        break;
    }
}

void SemanticAnalyzer::AnalyzeStatement(TSL::ASTNode* stmt, Diagnostics::DiagnosticCollector& collector) {
    if (!stmt) return;

    switch (stmt->type) {
    case TSL::NodeType::IfStatement: {
        AnalyzeExpression(stmt->children[0].get(), collector);
        AnalyzeStatement(stmt->children[1].get(), collector);
        if (stmt->children.size() > 2) {
            AnalyzeStatement(stmt->children[2].get(), collector);
        }
        break;
    }
    case TSL::NodeType::Block: {
        for (auto& child : stmt->children) {
            AnalyzeStatement(child.get(), collector);
        }
        break;
    }
    case TSL::NodeType::AssignmentExpr: {
        if (!declaredVariables_.count(stmt->text)) {
            collector.AddError(stmt->location.file, stmt->location.line, stmt->location.column,
                "Assignment to undeclared variable '" + stmt->text + "'", "TSL005");
        }
        AnalyzeExpression(stmt->children[0].get(), collector);
        break;
    }
    case TSL::NodeType::FunctionCallExpr: {
        AnalyzeExpression(stmt, collector);
        break;
    }
    default:
        break;
    }
}

} // namespace Transdersal::Scripting
