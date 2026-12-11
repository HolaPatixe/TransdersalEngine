#pragma once

#include "AST.h"
#include "Token.h"
#include <memory>
#include <string>
#include <vector>

namespace Transdersal::Scripting::TSL {

class Parser {
public:
    Parser(std::vector<Token> tokens, std::string fileName);

    std::unique_ptr<ASTNode> Parse(std::string* error = nullptr);

private:
    bool Match(TokenType type);
    Token Advance();
    bool IsAtEnd() const noexcept;
    Token Current() const noexcept;
    Token Previous() const noexcept;
    SourceLocation CurrentLocation() const noexcept;

    std::unique_ptr<ASTNode> ParseInclude();
    std::unique_ptr<ASTNode> ParseClassDecl();
    std::unique_ptr<ASTNode> ParseAccessModifierBlock(TokenType modifierType);
    std::unique_ptr<ASTNode> ParseVariableDecl(TokenType modifierType);
    std::unique_ptr<ASTNode> ParseEventDecl();
    std::unique_ptr<ASTNode> ParseTickBlock();
    std::unique_ptr<ASTNode> ParseInputHandler();
    std::unique_ptr<ASTNode> ParseStatement();
    std::unique_ptr<ASTNode> ParseIfStatement();
    std::unique_ptr<ASTNode> ParseExpression();
    std::unique_ptr<ASTNode> ParseLogicalOr();
    std::unique_ptr<ASTNode> ParseLogicalAnd();
    std::unique_ptr<ASTNode> ParseEquality();
    std::unique_ptr<ASTNode> ParseComparison();
    std::unique_ptr<ASTNode> ParseTerm();
    std::unique_ptr<ASTNode> ParseFactor();
    std::unique_ptr<ASTNode> ParseUnary();
    std::unique_ptr<ASTNode> ParsePrimary();
    std::unique_ptr<ASTNode> ParseBlock();
    std::unique_ptr<ASTNode> ParseAssignment();

    std::vector<Token> tokens_;
    std::string fileName_;
    std::size_t current_ = 0;
};

} // namespace Transdersal::Scripting::TSL
