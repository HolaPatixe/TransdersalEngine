#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Transdersal::Scripting::TSL {

enum class TokenType : std::uint8_t {
    // Keywords
    Class,
    Variable,
    Public,
    Private,
    Exposed,
    Event,
    On,
    Tick,
    Input,
    Include,
    If,
    True,
    False,
    And,
    Or,
    Not,
    Press,
    Hold,
    Release,

    // Literals
    Identifier,
    StringLiteral,
    IntegerLiteral,
    FloatLiteral,

    // Operators
    Plus,
    Minus,
    Multiply,
    Divide,
    Modulo,
    Assign,
    Equal,
    NotEqual,
    Greater,
    Less,
    GreaterEqual,
    LessEqual,
    Dot,
    Colon,

    // Punctuation
    LeftBrace,
    RightBrace,
    LeftParen,
    RightParen,
    Semicolon,
    Comma,

    // Special
    EndOfFile,
    Invalid
};

struct Token {
    TokenType type = TokenType::Invalid;
    std::string text;
    std::string file;
    int line = 0;
    int column = 0;

    [[nodiscard]] bool IsKeyword() const noexcept;
    [[nodiscard]] bool IsOperator() const noexcept;
    [[nodiscard]] bool IsLiteral() const noexcept;
};

} // namespace Transdersal::Scripting::TSL
