#include "CodeGenerator.h"

#include <sstream>

namespace Transdersal::Scripting {

void CodeGenerator::MapLocation(int luaLine, const TSL::ASTNode* node) {
    if (node) {
        sourceMap_.AddEntry(luaLine, 1, node->location.file, node->location.line, node->location.column);
    }
}

std::string CodeGenerator::Indent(int level) const noexcept {
    std::string result;
    for (int i = 0; i < level * 4; ++i) result += ' ';
    return result;
}

CodeGenResult CodeGenerator::Generate(TSL::ASTNode* program) {
    luaSource_.clear();
    sourceMap_ = SourceMap();
    currentLuaLine_ = 1;
    hadError_ = false;
    error_.clear();

    if (!program) {
        return {luaSource_, sourceMap_, false, "No program to generate"};
    }

    luaSource_ = GenerateProgram(program);
    return {luaSource_, sourceMap_, true, error_};
}

std::string CodeGenerator::GenerateProgram(TSL::ASTNode* program) {
    std::ostringstream oss;

    oss << "-- Transdersal Script Language generated Lua\n";
    oss << "-- DO NOT EDIT MANUALLY\n\n";

    for (auto& child : program->children) {
        if (child->type == TSL::NodeType::IncludeDecl) {
            continue;
        }
        if (child->type == TSL::NodeType::ClassDecl) {
            oss << GenerateClass(child.get(), 0);
            oss << "\n";
        }
    }

    oss << "\n";
    return oss.str();
}

std::string CodeGenerator::GenerateClass(TSL::ASTNode* classNode, int indentLevel) {
    std::ostringstream oss;
    const std::string indent = Indent(indentLevel);
    const std::string className = classNode->text;

    oss << indent << "local " << className << " = {}\n";
    currentLuaLine_++;
    MapLocation(currentLuaLine_, classNode);

    oss << indent << className << ".__index = " << className << "\n";
    currentLuaLine_++;
    MapLocation(currentLuaLine_, classNode);

    oss << indent << "function " << className << ".new()\n";
    currentLuaLine_++;
    MapLocation(currentLuaLine_, classNode);
    currentLuaLine_++;
    oss << Indent(indentLevel + 1) << "local self = setmetatable({}, " << className << ")\n";
    currentLuaLine_++;
    MapLocation(currentLuaLine_, classNode);
    currentLuaLine_++;

    for (auto& child : classNode->children) {
        if (child->type == TSL::NodeType::AccessModifierBlock ||
            child->type == TSL::NodeType::ExposedBlock) {
            for (auto& member : child->children) {
                if (member->type == TSL::NodeType::VariableDecl) {
                    oss << GenerateVariableDecl(member.get(), indentLevel + 2);
                }
            }
        } else if (child->type == TSL::NodeType::VariableDecl) {
            oss << GenerateVariableDecl(child.get(), indentLevel + 2);
        }
    }

    oss << Indent(indentLevel + 1) << "return self\n";
    currentLuaLine_++;
    MapLocation(currentLuaLine_, classNode);
    currentLuaLine_++;
    oss << indent << "end\n\n";
    currentLuaLine_++;

    for (auto& child : classNode->children) {
        if (child->type == TSL::NodeType::AccessModifierBlock ||
            child->type == TSL::NodeType::ExposedBlock) {
            for (auto& member : child->children) {
                if (member->type == TSL::NodeType::EventHandler) {
                    oss << GenerateEventHandler(member.get(), indentLevel + 1);
                }
            }
        }
    }

    for (auto& child : classNode->children) {
        if (child->type == TSL::NodeType::TickBlock) {
            oss << indent << "function " << className << ":update(dt)\n";
            currentLuaLine_++;
            MapLocation(currentLuaLine_, child.get());
            currentLuaLine_++;
            oss << GenerateBlock(child.get(), indentLevel + 2);
            oss << indent << "end\n\n";
            currentLuaLine_++;
        }
    }

    return oss.str();
}

std::string CodeGenerator::GenerateVariableDecl(TSL::ASTNode* decl, int indentLevel) {
    std::ostringstream oss;
    const std::string indent = Indent(indentLevel);

    std::string varName = decl->text;
    size_t colonPos = varName.find("::");
    if (colonPos != std::string::npos) {
        varName = varName.substr(colonPos + 2);
    }

    std::string initValue = "nil";
    if (!decl->children.empty()) {
        initValue = GenerateExpression(decl->children[0].get());
    }

    oss << indent << "self." << varName << " = " << initValue << "\n";
    currentLuaLine_++;
    MapLocation(currentLuaLine_, decl);
    currentLuaLine_++;

    return oss.str();
}

std::string CodeGenerator::GenerateEventDecl(TSL::ASTNode* /*decl*/, int /*indentLevel*/) {
    return "";
}

std::string CodeGenerator::GenerateEventHandler(TSL::ASTNode* handler, int indentLevel) {
    std::ostringstream oss;
    const std::string indent = Indent(indentLevel);

    oss << "-- Event handler for '" << handler->text << "'\n";
    currentLuaLine_++;

    for (auto& child : handler->children) {
        if (child->type == TSL::NodeType::Block) {
            oss << indent << "function " << handler->text << "_handler(self)\n";
            currentLuaLine_++;
            MapLocation(currentLuaLine_, child.get());
            currentLuaLine_++;
            oss << GenerateBlock(child.get(), indentLevel + 1);
            oss << indent << "end\n\n";
            currentLuaLine_++;
        }
    }

    return oss.str();
}

std::string CodeGenerator::GenerateTickBlock(TSL::ASTNode* tickBlock, int indentLevel) {
    std::ostringstream oss;
    const std::string indent = Indent(indentLevel);

    oss << indent << "function update(self, dt)\n";
    currentLuaLine_++;
    MapLocation(currentLuaLine_, tickBlock);
    currentLuaLine_++;

    if (!tickBlock->children.empty()) {
        auto* block = tickBlock->children[0].get();
        if (block && block->type == TSL::NodeType::Block) {
            oss << GenerateBlock(block, indentLevel + 1);
        }
    }

    oss << indent << "end\n\n";
    currentLuaLine_++;
    return oss.str();
}

std::string CodeGenerator::GenerateInputHandler(TSL::ASTNode* handler, int indentLevel) {
    std::ostringstream oss;
    const std::string indent = Indent(indentLevel);
    const std::string inputName = handler->text;

    oss << "-- Input handler for '" << inputName << "'\n";
    currentLuaLine_++;

    for (auto& child : handler->children) {
        if (child->type == TSL::NodeType::InputStateBlock) {
            const std::string stateName = child->text;
            oss << indent << "-- " << stateName << "\n";
            currentLuaLine_++;
            if (!child->children.empty()) {
                auto* block = child->children[0].get();
                if (block && block->type == TSL::NodeType::Block) {
                    oss << GenerateBlock(block, indentLevel + 1);
                }
            }
        }
    }

    return oss.str();
}

std::string CodeGenerator::GenerateStatement(TSL::ASTNode* stmt, int indentLevel) {
    if (!stmt) return "";

    std::ostringstream oss;
    const std::string indent = Indent(indentLevel);

    switch (stmt->type) {
    case TSL::NodeType::IfStatement:
        return GenerateIfStatement(stmt, indentLevel);
    case TSL::NodeType::Block:
        return GenerateBlock(stmt, indentLevel);
    case TSL::NodeType::AssignmentExpr:
        oss << indent << stmt->text << " = " << GenerateExpression(stmt->children[0].get()) << "\n";
        currentLuaLine_++;
        MapLocation(currentLuaLine_, stmt);
        currentLuaLine_++;
        return oss.str();
    case TSL::NodeType::FunctionCallExpr:
        oss << indent << GenerateExpression(stmt) << "\n";
        currentLuaLine_++;
        MapLocation(currentLuaLine_, stmt);
        currentLuaLine_++;
        return oss.str();
    case TSL::NodeType::DestroyStatement:
        oss << indent << "self = nil\n";
        currentLuaLine_++;
        MapLocation(currentLuaLine_, stmt);
        currentLuaLine_++;
        return oss.str();
    default:
        return "";
    }
}

std::string CodeGenerator::GenerateBlock(TSL::ASTNode* block, int indentLevel) {
    std::ostringstream oss;
    for (auto& child : block->children) {
        oss << GenerateStatement(child.get(), indentLevel);
    }
    return oss.str();
}

std::string CodeGenerator::GenerateIfStatement(TSL::ASTNode* stmt, int indentLevel) {
    std::ostringstream oss;
    const std::string indent = Indent(indentLevel);

    oss << indent << "if " << GenerateExpression(stmt->children[0].get()) << " then\n";
    currentLuaLine_++;
    MapLocation(currentLuaLine_, stmt);
    currentLuaLine_++;

    oss << GenerateBlock(stmt->children[1].get(), indentLevel + 1);

    oss << indent << "else\n";
    currentLuaLine_++;
    MapLocation(currentLuaLine_, stmt);
    currentLuaLine_++;
    oss << GenerateBlock(stmt->children[2].get(), indentLevel + 1);

    oss << indent << "end\n";
    currentLuaLine_++;
    MapLocation(currentLuaLine_, stmt);
    currentLuaLine_++;

    return oss.str();
}

std::string CodeGenerator::GenerateExpression(TSL::ASTNode* expr) {
    if (!expr) return "nil";

    std::ostringstream oss;

    switch (expr->type) {
    case TSL::NodeType::LiteralExpr:
        if (expr->isString) {
            oss << "\"" << expr->stringValue << "\"";
        } else if (expr->text == "true" || expr->text == "false") {
            oss << expr->text;
        } else {
            oss << expr->numberValue;
        }
        break;
    case TSL::NodeType::VariableRefExpr:
        oss << "self." << expr->text;
        break;
    case TSL::NodeType::BinaryExpr:
        oss << "(" << GenerateExpression(expr->children[0].get()) << " " << expr->text
            << " " << GenerateExpression(expr->children[1].get()) << ")";
        break;
    case TSL::NodeType::UnaryExpr:
        if (expr->text == "NOT") {
            oss << "(not " << GenerateExpression(expr->children[0].get()) << ")";
        } else if (expr->text == "-") {
            oss << "(-" << GenerateExpression(expr->children[0].get()) << ")";
        }
        break;
    case TSL::NodeType::AssignmentExpr:
        oss << "self." << expr->text << " = " << GenerateExpression(expr->children[0].get());
        break;
    case TSL::NodeType::FunctionCallExpr:
        oss << expr->text << "(";
        for (std::size_t i = 0; i < expr->children.size(); ++i) {
            if (i > 0) oss << ", ";
            oss << GenerateExpression(expr->children[i].get());
        }
        oss << ")";
        break;
    default:
        oss << "nil";
        break;
    }

    return oss.str();
}

} // namespace Transdersal::Scripting
