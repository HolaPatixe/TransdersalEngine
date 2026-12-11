#include "Token.h"

#include <cctype>
#include <string>
#include <unordered_map>
#include <vector>

namespace Transdersal::Scripting::TSL {
namespace {

bool IsIdentifierStart(char c) noexcept {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}

bool IsIdentifierChar(char c) noexcept {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

bool IsDigit(char c) noexcept {
    return std::isdigit(static_cast<unsigned char>(c));
}

TokenType KeywordType(const std::string& text) {
    static const std::unordered_map<std::string, TokenType> keywords = {
        {"class", TokenType::Class},
        {"variable", TokenType::Variable},
        {"public", TokenType::Public},
        {"private", TokenType::Private},
        {"exposed", TokenType::Exposed},
        {"event", TokenType::Event},
        {"on", TokenType::On},
        {"tick", TokenType::Tick},
        {"input", TokenType::Input},
        {"include", TokenType::Include},
        {"if", TokenType::If},
        {"true", TokenType::True},
        {"false", TokenType::False},
        {"and", TokenType::And},
        {"or", TokenType::Or},
        {"not", TokenType::Not},
        {"Press", TokenType::Press},
        {"Hold", TokenType::Hold},
        {"Release", TokenType::Release},
    };
    auto it = keywords.find(text);
    return (it != keywords.end()) ? it->second : TokenType::Identifier;
}

} // namespace

std::vector<Token> Tokenize(std::string source, std::string fileName, std::string* error) {
    std::vector<Token> tokens;
    std::string file = fileName;
    std::size_t pos = 0;
    int line = 1;
    int column = 1;

    while (pos < source.size()) {
        char c = source[pos];

        if (std::isspace(static_cast<unsigned char>(c))) {
            if (c == '\n') {
                line++;
                column = 1;
            } else {
                column++;
            }
            pos++;
            continue;
        }

        if (c == '/' && pos + 1 < source.size() && source[pos + 1] == '/') {
            while (pos < source.size() && source[pos] != '\n') {
                pos++;
                column++;
            }
            continue;
        }

        if (c == '"') {
            Token tok;
            tok.type = TokenType::StringLiteral;
            tok.file = file;
            tok.line = line;
            tok.column = column;
            pos++;
            column++;

            std::string value;
            while (pos < source.size() && source[pos] != '"') {
                if (source[pos] == '\n') {
                    line++;
                    column = 1;
                } else {
                    column++;
                }
                if (source[pos] == '\\' && pos + 1 < source.size()) {
                    pos++;
                    column++;
                    char next = source[pos];
                    switch (next) {
                    case 'n': value += '\n'; break;
                    case 't': value += '\t'; break;
                    case 'r': value += '\r'; break;
                    case '"': value += '"'; break;
                    case '\\': value += '\\'; break;
                    default: value += next; break;
                    }
                } else {
                    value += source[pos];
                }
                pos++;
                column++;
            }

            if (pos < source.size()) {
                pos++;
                column++;
            }
            tok.text = std::move(value);
            tokens.push_back(std::move(tok));
            continue;
        }

        if (IsIdentifierStart(c)) {
            Token tok;
            tok.file = file;
            tok.line = line;
            tok.column = column;
            std::string text;
            while (pos < source.size() && IsIdentifierChar(source[pos])) {
                text += source[pos];
                pos++;
                column++;
            }
            tok.text = std::move(text);
            tok.type = KeywordType(tok.text);
            tokens.push_back(std::move(tok));
            continue;
        }

        if (IsDigit(c) || (c == '.' && pos + 1 < source.size() && IsDigit(source[pos + 1]))) {
            Token tok;
            tok.file = file;
            tok.line = line;
            tok.column = column;
            std::string text;
            bool isFloat = false;

            while (pos < source.size() && IsDigit(source[pos])) {
                text += source[pos];
                pos++;
                column++;
            }

            if (pos < source.size() && source[pos] == '.') {
                isFloat = true;
                text += source[pos];
                pos++;
                column++;
                while (pos < source.size() && IsDigit(source[pos])) {
                    text += source[pos];
                    pos++;
                    column++;
                }
            }

            tok.text = std::move(text);
            tok.type = isFloat ? TokenType::FloatLiteral : TokenType::IntegerLiteral;
            tokens.push_back(std::move(tok));
            continue;
        }

        Token tok;
        tok.file = file;
        tok.line = line;
        tok.column = column;
        char ch = source[pos];

        if (pos + 1 < source.size()) {
            std::string twoChar(1, ch);
            twoChar += source[pos + 1];
            if (twoChar == "==") { tok.type = TokenType::Equal; pos += 2; column += 2; tok.text = "=="; tokens.push_back(std::move(tok)); continue; }
            if (twoChar == "!=") { tok.type = TokenType::NotEqual; pos += 2; column += 2; tok.text = "!="; tokens.push_back(std::move(tok)); continue; }
            if (twoChar == ">=") { tok.type = TokenType::GreaterEqual; pos += 2; column += 2; tok.text = ">="; tokens.push_back(std::move(tok)); continue; }
            if (twoChar == "<=") { tok.type = TokenType::LessEqual; pos += 2; column += 2; tok.text = "<="; tokens.push_back(std::move(tok)); continue; }
            if (twoChar == "::") { tok.type = TokenType::Colon; pos += 2; column += 2; tok.text = "::"; tokens.push_back(std::move(tok)); continue; }
        }

        switch (ch) {
        case '+': tok.type = TokenType::Plus; pos++; column++; tok.text = "+"; break;
        case '-': tok.type = TokenType::Minus; pos++; column++; tok.text = "-"; break;
        case '*': tok.type = TokenType::Multiply; pos++; column++; tok.text = "*"; break;
        case '/': tok.type = TokenType::Divide; pos++; column++; tok.text = "/"; break;
        case '%': tok.type = TokenType::Modulo; pos++; column++; tok.text = "%"; break;
        case '=': tok.type = TokenType::Assign; pos++; column++; tok.text = "="; break;
        case '>': tok.type = TokenType::Greater; pos++; column++; tok.text = ">"; break;
        case '<': tok.type = TokenType::Less; pos++; column++; tok.text = "<"; break;
        case '.': tok.type = TokenType::Dot; pos++; column++; tok.text = "."; break;
        case '{': tok.type = TokenType::LeftBrace; pos++; column++; tok.text = "{"; break;
        case '}': tok.type = TokenType::RightBrace; pos++; column++; tok.text = "}"; break;
        case '(': tok.type = TokenType::LeftParen; pos++; column++; tok.text = "("; break;
        case ')': tok.type = TokenType::RightParen; pos++; column++; tok.text = ")"; break;
        case ';': tok.type = TokenType::Semicolon; pos++; column++; tok.text = ";"; break;
        case ',': tok.type = TokenType::Comma; pos++; column++; tok.text = ","; break;
        default: tok.type = TokenType::Invalid; break;
        }
        tokens.push_back(std::move(tok));
    }

    tokens.push_back({TokenType::EndOfFile, "", file, line, column});
    if (error) error->clear();
    return tokens;
}

} // namespace Transdersal::Scripting::TSL
