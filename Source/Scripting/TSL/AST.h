#pragma once

#include "../../Core/Types.h"
#include "Token.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Transdersal::Scripting::TSL {

struct SourceLocation {
    std::string file;
    int line = 0;
    int column = 0;
};

enum class NodeType : std::uint8_t {
    Program,
    ClassDecl,
    VariableDecl,
    AccessModifierBlock,
    ExposedBlock,
    EventDecl,
    EventHandler,
    TickBlock,
    InputHandler,
    InputStateBlock,
    IfStatement,
    BinaryExpr,
    UnaryExpr,
    LiteralExpr,
    VariableRefExpr,
    AssignmentExpr,
    FunctionCallExpr,
    Block,
    IncludeDecl,
    DestroyStatement,
    ContinueStatement,
};

struct ASTNode {
    NodeType type = NodeType::Program;
    SourceLocation location;
    std::vector<std::unique_ptr<ASTNode>> children;
    std::string text;
    double numberValue = 0.0;
    bool boolValue = false;
    bool isString = false;
    std::string stringValue;
};

struct ClassDeclNode : ASTNode {
    std::string className;
    std::vector<std::unique_ptr<ASTNode>> members;
};

struct VariableDeclNode : ASTNode {
    std::string name;
    std::string explicitType;
    bool isPublic = false;
    bool isPrivate = false;
    bool isExposed = false;
    std::unique_ptr<ASTNode> initializer;
};

struct EventDeclNode : ASTNode {
    std::string eventName;
};

struct EventHandlerNode : ASTNode {
    std::string eventName;
    std::unique_ptr<ASTNode> body;
};

struct TickBlockNode : ASTNode {
    std::unique_ptr<ASTNode> body;
};

struct InputHandlerNode : ASTNode {
    std::string inputName;
    std::unique_ptr<ASTNode> pressBlock;
    std::unique_ptr<ASTNode> holdBlock;
    std::unique_ptr<ASTNode> releaseBlock;
};

struct InputStateBlockNode : ASTNode {
    std::string stateName;
    std::unique_ptr<ASTNode> body;
};

struct IfStatementNode : ASTNode {
    std::unique_ptr<ASTNode> condition;
    std::unique_ptr<ASTNode> trueBlock;
    std::unique_ptr<ASTNode> falseBlock;
};

struct BinaryExprNode : ASTNode {
    std::string op;
    std::unique_ptr<ASTNode> left;
    std::unique_ptr<ASTNode> right;
};

struct UnaryExprNode : ASTNode {
    std::string op;
    std::unique_ptr<ASTNode> operand;
};

struct LiteralExprNode : ASTNode {
    bool isString = false;
    double numberValue = 0.0;
    bool boolValue = false;
    std::string stringValue;
};

struct VariableRefNode : ASTNode {
    std::string name;
};

struct AssignmentNode : ASTNode {
    std::string name;
    std::unique_ptr<ASTNode> value;
};

struct FunctionCallNode : ASTNode {
    std::string functionName;
    std::vector<std::unique_ptr<ASTNode>> arguments;
};

struct BlockNode : ASTNode {
    std::vector<std::unique_ptr<ASTNode>> statements;
};

struct IncludeDeclNode : ASTNode {
    std::string modulePath;
    std::string namespaceHint;
};

struct DestroyStatementNode : ASTNode {};

struct ContinueStatementNode : ASTNode {};

} // namespace Transdersal::Scripting::TSL
