#pragma once

#include "AST.h"
#include "SourceMap.h"
#include <string>

namespace Transdersal::Scripting {

struct CodeGenResult {
    std::string luaSource;
    SourceMap sourceMap;
    bool success = false;
    std::string error;
};

class CodeGenerator {
public:
    CodeGenerator() = default;
    ~CodeGenerator() = default;

    CodeGenResult Generate(TSL::ASTNode* program);

private:
    std::string GenerateProgram(TSL::ASTNode* program);
    std::string GenerateClass(TSL::ASTNode* classNode, int indentLevel);
    std::string GenerateVariableDecl(TSL::ASTNode* decl, int indentLevel);
    std::string GenerateEventDecl(TSL::ASTNode* decl, int indentLevel);
    std::string GenerateEventHandler(TSL::ASTNode* handler, int indentLevel);
    std::string GenerateTickBlock(TSL::ASTNode* tickBlock, int indentLevel);
    std::string GenerateInputHandler(TSL::ASTNode* handler, int indentLevel);
    std::string GenerateStatement(TSL::ASTNode* stmt, int indentLevel);
    std::string GenerateExpression(TSL::ASTNode* expr);
    std::string GenerateIfStatement(TSL::ASTNode* stmt, int indentLevel);
    std::string GenerateBlock(TSL::ASTNode* block, int indentLevel);

    std::string Indent(int level) const noexcept;
    void MapLocation(int luaLine, const TSL::ASTNode* node);

    std::string luaSource_;
    SourceMap sourceMap_;
    int currentLuaLine_ = 1;
    bool hadError_ = false;
    std::string error_;
};

} // namespace Transdersal::Scripting
