#include "Parser.h"
#include "AST.h"

#include <stdexcept>

namespace Transdersal::Scripting::TSL {
namespace {

bool MatchType(TokenType expected, const Token& tok) noexcept {
    return tok.type == expected;
}

} // namespace

Parser::Parser(std::vector<Token> tokens, std::string fileName)
    : tokens_(std::move(tokens)), fileName_(std::move(fileName)) {}

std::unique_ptr<ASTNode> Parser::Parse(std::string* error) {
    try {
        auto program = std::make_unique<ASTNode>();
        program->type = NodeType::Program;
        program->location = CurrentLocation();

        while (!IsAtEnd()) {
            if (Current().type == TokenType::Include) {
                program->children.push_back(ParseInclude());
            } else if (Current().type == TokenType::Class) {
                program->children.push_back(ParseClassDecl());
            } else {
                if (error) *error = "Unexpected token '" + Current().text +
                                    "' at " + fileName_ + ":" + std::to_string(Current().line) +
                                    ":" + std::to_string(Current().column);
                return program;
            }
        }

        if (error) error->clear();
        return program;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return nullptr;
    }
}

bool Parser::Match(TokenType type) {
    if (IsAtEnd()) return false;
    if (Current().type != type) return false;
    Advance();
    return true;
}

Token Parser::Advance() {
    if (!IsAtEnd()) current_++;
    return Previous();
}

bool Parser::IsAtEnd() const noexcept {
    return current_ >= tokens_.size() || Current().type == TokenType::EndOfFile;
}

Token Parser::Current() const noexcept {
    return tokens_[current_];
}

Token Parser::Previous() const noexcept {
    return tokens_[current_ - 1];
}

SourceLocation Parser::CurrentLocation() const noexcept {
    const auto& tok = Current();
    return {tok.file, tok.line, tok.column};
}

std::unique_ptr<ASTNode> Parser::ParseInclude() {
    auto node = std::make_unique<ASTNode>();
    node->type = NodeType::IncludeDecl;
    node->location = CurrentLocation();

    if (!Match(TokenType::StringLiteral)) {
        throw std::runtime_error("Expected string literal after 'include'");
    }
    node->text = Previous().text;

    Match(TokenType::Semicolon);
    return node;
}

std::unique_ptr<ASTNode> Parser::ParseClassDecl() {
    auto node = std::make_unique<ASTNode>();
    node->type = NodeType::ClassDecl;
    node->location = CurrentLocation();

    if (!Match(TokenType::Class)) {
        throw std::runtime_error("Expected 'class' keyword");
    }
    if (!Match(TokenType::StringLiteral)) {
        throw std::runtime_error("Expected class name string after 'class'");
    }
    node->text = Previous().text;

    if (!Match(TokenType::LeftBrace)) {
        throw std::runtime_error("Expected '{' after class name");
    }

    while (!IsAtEnd() && Current().type != TokenType::RightBrace) {
        if (Current().type == TokenType::Variable) {
            node->children.push_back(ParseVariableDecl(TokenType::Public));
        } else if (Current().type == TokenType::Event) {
            Advance();
            node->children.push_back(ParseEventDecl());
        } else if (Current().type == TokenType::Tick) {
            Advance();
            node->children.push_back(ParseTickBlock());
        } else if (Current().type == TokenType::Input) {
            Advance();
            node->children.push_back(ParseInputHandler());
        } else {
            throw std::runtime_error("Unexpected member '" + Current().text +
                                     "' in class at " + fileName_ + ":" +
                                     std::to_string(Current().line));
        }
    }

    if (!IsAtEnd()) Match(TokenType::RightBrace);
    return node;
}

std::unique_ptr<ASTNode> Parser::ParseAccessModifierBlock(TokenType modifierType) {
    auto node = std::make_unique<ASTNode>();
    switch (modifierType) {
    case TokenType::Public: node->type = NodeType::AccessModifierBlock; break;
    case TokenType::Private: node->type = NodeType::AccessModifierBlock; break;
    case TokenType::Exposed: node->type = NodeType::ExposedBlock; break;
    default: node->type = NodeType::AccessModifierBlock; break;
    }
    node->location = CurrentLocation();

    switch (modifierType) {
    case TokenType::Public: node->text = "public"; break;
    case TokenType::Private: node->text = "private"; break;
    case TokenType::Exposed: node->text = "exposed"; break;
    default: break;
    }

    if (!Match(TokenType::LeftBrace)) {
        throw std::runtime_error("Expected '{' after access modifier");
    }

    while (!IsAtEnd() && Current().type != TokenType::RightBrace) {
        if (Current().type == TokenType::Variable) {
            node->children.push_back(ParseVariableDecl(modifierType));
        } else if (Current().type == TokenType::Event) {
            Advance();
            node->children.push_back(ParseEventDecl());
        } else {
            throw std::runtime_error("Unexpected member '" + Current().text +
                                     "' in block at " + fileName_ + ":" +
                                     std::to_string(Current().line));
        }
    }

    if (!IsAtEnd()) Match(TokenType::RightBrace);
    return node;
}

std::unique_ptr<ASTNode> Parser::ParseVariableDecl(TokenType modifierType) {
    auto node = std::make_unique<ASTNode>();
    node->type = NodeType::VariableDecl;
    node->location = CurrentLocation();

    // Consume the 'variable' keyword
    if (!Match(TokenType::Variable)) {
        throw std::runtime_error("Expected 'variable' keyword");
    }

    std::string explicitType;
    if (Current().type == TokenType::Identifier) {
        const std::string& peek = Current().text;
        if (peek == "integer" || peek == "float" || peek == "boolean" || peek == "string") {
            explicitType = peek;
            Advance();
        } else {
            node->text = Previous().text;
        }
    }

    if (node->text.empty()) {
        if (!Match(TokenType::Identifier)) {
            throw std::runtime_error("Expected variable name");
        }
        node->text = Previous().text;
    }

    if (Match(TokenType::Assign)) {
        node->children.push_back(ParseExpression());
    }

    Match(TokenType::Semicolon);

    if (!explicitType.empty()) {
        node->text = explicitType + "::" + node->text;
    }

    return node;
}

std::unique_ptr<ASTNode> Parser::ParseEventDecl() {
    auto node = std::make_unique<ASTNode>();
    node->type = NodeType::EventDecl;
    node->location = CurrentLocation();

    if (!Match(TokenType::StringLiteral)) {
        throw std::runtime_error("Expected event name string after 'event'");
    }
    node->text = Previous().text;

    Match(TokenType::Semicolon);
    return node;
}

std::unique_ptr<ASTNode> Parser::ParseTickBlock() {
    auto node = std::make_unique<ASTNode>();
    node->type = NodeType::TickBlock;
    node->location = CurrentLocation();

    if (!Match(TokenType::LeftBrace)) {
        throw std::runtime_error("Expected '{' after 'tick'");
    }

    while (!IsAtEnd() && Current().type != TokenType::RightBrace) {
        node->children.push_back(ParseStatement());
    }

    if (!IsAtEnd()) Match(TokenType::RightBrace);
    return node;
}

std::unique_ptr<ASTNode> Parser::ParseInputHandler() {
    auto node = std::make_unique<ASTNode>();
    node->type = NodeType::InputHandler;
    node->location = CurrentLocation();

    if (!Match(TokenType::StringLiteral)) {
        throw std::runtime_error("Expected input name string after 'input'");
    }
    node->text = Previous().text;

    if (!Match(TokenType::LeftBrace)) {
        throw std::runtime_error("Expected '{' after input name");
    }

    while (!IsAtEnd() && Current().type != TokenType::RightBrace) {
        if (Current().type == TokenType::Press) {
            Advance();
            auto block = std::make_unique<ASTNode>();
            block->type = NodeType::InputStateBlock;
            block->location = CurrentLocation();
            block->text = "Press";
            if (Match(TokenType::LeftBrace)) {
                while (!IsAtEnd() && Current().type != TokenType::RightBrace) {
                    block->children.push_back(ParseStatement());
                }
                Match(TokenType::RightBrace);
            }
            node->children.push_back(std::move(block));
        } else if (Current().type == TokenType::Hold) {
            Advance();
            auto block = std::make_unique<ASTNode>();
            block->type = NodeType::InputStateBlock;
            block->location = CurrentLocation();
            block->text = "Hold";
            if (Match(TokenType::LeftBrace)) {
                while (!IsAtEnd() && Current().type != TokenType::RightBrace) {
                    block->children.push_back(ParseStatement());
                }
                Match(TokenType::RightBrace);
            }
            node->children.push_back(std::move(block));
        } else if (Current().type == TokenType::Release) {
            Advance();
            auto block = std::make_unique<ASTNode>();
            block->type = NodeType::InputStateBlock;
            block->location = CurrentLocation();
            block->text = "Release";
            if (Match(TokenType::LeftBrace)) {
                while (!IsAtEnd() && Current().type != TokenType::RightBrace) {
                    block->children.push_back(ParseStatement());
                }
                Match(TokenType::RightBrace);
            }
            node->children.push_back(std::move(block));
        } else {
            throw std::runtime_error("Unexpected input state '" + Current().text +
                                     "' at " + fileName_ + ":" +
                                     std::to_string(Current().line));
        }
    }

    if (!IsAtEnd()) Match(TokenType::RightBrace);
    return node;
}

std::unique_ptr<ASTNode> Parser::ParseStatement() {
    if (Current().type == TokenType::If) {
        return ParseIfStatement();
    }
    if (Current().type == TokenType::Variable) {
        return ParseVariableDecl(TokenType::Public);
    }
    if (Current().type == TokenType::Identifier) {
        if (current_ + 1 < tokens_.size() && tokens_[current_ + 1].type == TokenType::Assign) {
            return ParseAssignment();
        }
        auto call = ParseExpression();
        Match(TokenType::Semicolon);
        return call;
    }
    if (Current().type == TokenType::LeftBrace) {
        return ParseBlock();
    }

    throw std::runtime_error("Unexpected statement '" + Current().text +
                             "' at " + fileName_ + ":" + std::to_string(Current().line));
}

std::unique_ptr<ASTNode> Parser::ParseIfStatement() {
    auto node = std::make_unique<ASTNode>();
    node->type = NodeType::IfStatement;
    node->location = CurrentLocation();

    Advance();
    node->children.push_back(ParseExpression());

    if (!Match(TokenType::LeftBrace)) {
        throw std::runtime_error("Expected '{' after 'if' condition");
    }
    auto trueBlock = std::make_unique<ASTNode>();
    trueBlock->type = NodeType::Block;
    while (!IsAtEnd() && Current().type != TokenType::RightBrace) {
        trueBlock->children.push_back(ParseStatement());
    }
    Match(TokenType::RightBrace);
    node->children.push_back(std::move(trueBlock));

    if (Current().type == TokenType::False) {
        Advance();
        if (!Match(TokenType::LeftBrace)) {
            throw std::runtime_error("Expected '{' after 'false'");
        }
        auto falseBlock = std::make_unique<ASTNode>();
        falseBlock->type = NodeType::Block;
        while (!IsAtEnd() && Current().type != TokenType::RightBrace) {
            falseBlock->children.push_back(ParseStatement());
        }
        Match(TokenType::RightBrace);
        node->children.push_back(std::move(falseBlock));
    }

    return node;
}

std::unique_ptr<ASTNode> Parser::ParseExpression() {
    return ParseLogicalOr();
}

std::unique_ptr<ASTNode> Parser::ParseLogicalOr() {
    auto left = ParseLogicalAnd();
    while (Match(TokenType::Or)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::BinaryExpr;
        node->text = "OR";
        node->children.push_back(std::move(left));
        node->children.push_back(ParseLogicalAnd());
        left = std::move(node);
    }
    return left;
}

std::unique_ptr<ASTNode> Parser::ParseLogicalAnd() {
    auto left = ParseEquality();
    while (Match(TokenType::And)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::BinaryExpr;
        node->text = "AND";
        node->children.push_back(std::move(left));
        node->children.push_back(ParseEquality());
        left = std::move(node);
    }
    return left;
}

std::unique_ptr<ASTNode> Parser::ParseEquality() {
    auto left = ParseComparison();
    while (Match(TokenType::Equal) || Match(TokenType::NotEqual)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::BinaryExpr;
        node->text = Previous().text;
        node->children.push_back(std::move(left));
        node->children.push_back(ParseComparison());
        left = std::move(node);
    }
    return left;
}

std::unique_ptr<ASTNode> Parser::ParseComparison() {
    auto left = ParseTerm();
    while (Match(TokenType::Greater) || Match(TokenType::Less) ||
           Match(TokenType::GreaterEqual) || Match(TokenType::LessEqual)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::BinaryExpr;
        node->text = Previous().text;
        node->children.push_back(std::move(left));
        node->children.push_back(ParseTerm());
        left = std::move(node);
    }
    return left;
}

std::unique_ptr<ASTNode> Parser::ParseTerm() {
    auto left = ParseFactor();
    while (Match(TokenType::Plus) || Match(TokenType::Minus)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::BinaryExpr;
        node->text = Previous().text;
        node->children.push_back(std::move(left));
        node->children.push_back(ParseFactor());
        left = std::move(node);
    }
    return left;
}

std::unique_ptr<ASTNode> Parser::ParseFactor() {
    auto left = ParseUnary();
    while (Match(TokenType::Multiply) || Match(TokenType::Divide) || Match(TokenType::Modulo)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::BinaryExpr;
        node->text = Previous().text;
        node->children.push_back(std::move(left));
        node->children.push_back(ParseUnary());
        left = std::move(node);
    }
    return left;
}

std::unique_ptr<ASTNode> Parser::ParseUnary() {
    if (Match(TokenType::Not) || Match(TokenType::Minus)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::UnaryExpr;
        node->text = Previous().text;
        node->children.push_back(ParseUnary());
        return node;
    }
    return ParsePrimary();
}

std::unique_ptr<ASTNode> Parser::ParsePrimary() {
    if (Match(TokenType::IntegerLiteral)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::LiteralExpr;
        node->text = Previous().text;
        node->numberValue = std::stod(Previous().text);
        return node;
    }
    if (Match(TokenType::FloatLiteral)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::LiteralExpr;
        node->text = Previous().text;
        node->numberValue = std::stod(Previous().text);
        return node;
    }
    if (Match(TokenType::StringLiteral)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::LiteralExpr;
        node->isString = true;
        node->stringValue = Previous().text;
        return node;
    }
    if (Match(TokenType::True)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::LiteralExpr;
        node->boolValue = true;
        return node;
    }
    if (Match(TokenType::False)) {
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::LiteralExpr;
        node->boolValue = false;
        return node;
    }
    if (Match(TokenType::Identifier)) {
        const std::string& name = Previous().text;
        if (Match(TokenType::LeftParen)) {
            auto node = std::make_unique<ASTNode>();
            node->type = NodeType::FunctionCallExpr;
            node->text = name;
            if (!Match(TokenType::RightParen)) {
                while (true) {
                    node->children.push_back(ParseExpression());
                    if (Match(TokenType::Comma)) continue;
                    break;
                }
                Match(TokenType::RightParen);
            }
            Match(TokenType::Semicolon);
            return node;
        }
        if (Match(TokenType::Assign)) {
            auto node = std::make_unique<ASTNode>();
            node->type = NodeType::AssignmentExpr;
            node->text = name;
            node->children.push_back(ParseExpression());
            Match(TokenType::Semicolon);
            return node;
        }
        auto node = std::make_unique<ASTNode>();
        node->type = NodeType::VariableRefExpr;
        node->text = name;
        return node;
    }
    if (Match(TokenType::LeftParen)) {
        auto node = ParseExpression();
        Match(TokenType::RightParen);
        return node;
    }

    throw std::runtime_error("Unexpected token '" + Current().text +
                             "' in expression at " + fileName_ + ":" +
                             std::to_string(Current().line));
}

std::unique_ptr<ASTNode> Parser::ParseBlock() {
    auto node = std::make_unique<ASTNode>();
    node->type = NodeType::Block;
    while (!IsAtEnd() && Current().type != TokenType::RightBrace) {
        node->children.push_back(ParseStatement());
    }
    return node;
}

std::unique_ptr<ASTNode> Parser::ParseAssignment() {
    auto node = std::make_unique<ASTNode>();
    node->type = NodeType::AssignmentExpr;
    node->text = Previous().text;
    Advance();
    node->children.push_back(ParseExpression());
    Match(TokenType::Semicolon);
    return node;
}

} // namespace Transdersal::Scripting::TSL
