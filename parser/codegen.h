#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
#include "ast.h"
#include "symbol_table.h"

class PhoenixCodeGenerator
{
private:
    const SymbolTable &symbolTable;
    std::unordered_map<const Symbol *, std::string> generatedNames;
    std::ostringstream source;
    std::string error;
    int indentation = 0;
    int temporaryIndex = 0;

    static std::string sanitizedName(const std::string &name)
    {
        std::string result;
        for (char ch : name)
        {
            if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_')
                result += ch;
        }
        if (!result.empty() && result.front() == '_')
            result.erase(result.begin());
        return result.empty() ? "unnamed" : result;
    }

    void collectNames(const Scope *scope)
    {
        if (!scope)
            return;

        std::vector<std::string> names;
        names.reserve(scope->symbols.size());
        for (const auto &entry : scope->symbols)
            names.push_back(entry.first);
        std::sort(names.begin(), names.end());

        for (const auto &name : names)
        {
            const auto &symbol = scope->symbols.at(name);
            if (symbol.kind == SymbolKind::ROUTINE)
                generatedNames[&symbol] = "phoenix_routine_" + sanitizedName(symbol.name);
            else
                generatedNames[&symbol] = "phoenix_scope_" + std::to_string(scope->id) +
                                          "_" + sanitizedName(symbol.name);
        }

        for (const auto &child : scope->children)
            collectNames(child.get());
    }

    std::string nameFor(const Symbol *symbol)
    {
        if (!symbol)
        {
            fail("Missing resolved symbol while generating C++.");
            return "phoenix_invalid";
        }
        const auto found = generatedNames.find(symbol);
        if (found == generatedNames.end())
        {
            fail("Resolved symbol is not present in the preserved scope tree.");
            return "phoenix_invalid";
        }
        return found->second;
    }

    void fail(const std::string &message)
    {
        if (error.empty())
            error = message;
    }

    std::string typeName(const PhoenixType &type)
    {
        switch (type.kind)
        {
        case TypeKind::INTEGER:
            return "std::int32_t";
        case TypeKind::FLOAT:
            return "double";
        case TypeKind::BOOL:
            return "bool";
        case TypeKind::STRING:
            return "std::string";
        case TypeKind::NOTHING:
            return "void";
        case TypeKind::LIST:
            if (type.elementType)
                return "std::vector<" + typeName(*type.elementType) + ">";
            fail("List type is missing its element type.");
            return "std::vector<int>";
        case TypeKind::ERROR:
            fail("Cannot generate C++ for an error type.");
            return "int";
        }
        fail("Unknown Phoenix type in code generation.");
        return "int";
    }

    static std::string floatLiteral(double value)
    {
        std::ostringstream text;
        text << std::setprecision(std::numeric_limits<double>::max_digits10) << value;
        std::string result = text.str();
        if (result.find('.') == std::string::npos &&
            result.find('e') == std::string::npos &&
            result.find('E') == std::string::npos)
        {
            result += ".0";
        }
        return result;
    }

    static std::string stringLiteral(const std::string &value)
    {
        std::string result = "\"";
        for (size_t i = 0; i < value.size(); ++i)
        {
            const unsigned char ch = static_cast<unsigned char>(value[i]);
            if (ch == '\\' && i + 1 < value.size())
            {
                result += '\\';
                result += value[++i];
            }
            else if (ch == '"')
            {
                result += "\\\"";
            }
            else if (ch == '\n')
            {
                result += "\\n";
            }
            else if (ch == '\r')
            {
                result += "\\r";
            }
            else if (ch == '\t')
            {
                result += "\\t";
            }
            else if (ch < 32 || ch == 127)
            {
                result += '\\';
                result += static_cast<char>('0' + ((ch >> 6) & 7));
                result += static_cast<char>('0' + ((ch >> 3) & 7));
                result += static_cast<char>('0' + (ch & 7));
            }
            else
            {
                result += static_cast<char>(ch);
            }
        }
        result += '"';
        return result;
    }

    static const char *unaryOperator(UnaryOp op)
    {
        return op == UnaryOp::NEGATE ? "-" : "!";
    }

    static const char *binaryOperator(BinaryOp op)
    {
        switch (op)
        {
        case BinaryOp::ADD: return "+";
        case BinaryOp::SUB: return "-";
        case BinaryOp::MUL: return "*";
        case BinaryOp::DIV: return "/";
        case BinaryOp::EQ: return "==";
        case BinaryOp::NEQ: return "!=";
        case BinaryOp::LT: return "<";
        case BinaryOp::LTE: return "<=";
        case BinaryOp::GT: return ">";
        case BinaryOp::GTE: return ">=";
        case BinaryOp::AND: return "&&";
        case BinaryOp::OR: return "||";
        }
        return "?";
    }

    std::string expression(const ExprNode *node)
    {
        if (!node)
        {
            fail("Missing expression in validated AST.");
            return "0";
        }

        if (const auto *literal = dynamic_cast<const LiteralExpr *>(node))
        {
            switch (literal->kind)
            {
            case LiteralKind::INT:
                return std::to_string(literal->intVal);
            case LiteralKind::FLOAT:
                return floatLiteral(literal->floatVal);
            case LiteralKind::BOOL:
                return literal->boolVal ? "true" : "false";
            case LiteralKind::STRING:
                return stringLiteral(literal->strVal);
            }
        }
        if (const auto *variable = dynamic_cast<const VarExpr *>(node))
            return nameFor(variable->resolvedSymbol);
        if (const auto *unary = dynamic_cast<const UnaryExpr *>(node))
            return "(" + std::string(unaryOperator(unary->op)) +
                   expression(unary->right.get()) + ")";
        if (const auto *binary = dynamic_cast<const BinaryExpr *>(node))
            return "(" + expression(binary->left.get()) + " " +
                   binaryOperator(binary->op) + " " +
                   expression(binary->right.get()) + ")";
        if (const auto *call = dynamic_cast<const CallExpr *>(node))
        {
            std::string result = nameFor(call->resolvedSymbol) + "(";
            for (size_t i = 0; i < call->args.size(); ++i)
            {
                if (i)
                    result += ", ";
                result += expression(call->args[i].get());
            }
            return result + ")";
        }
        if (const auto *index = dynamic_cast<const IndexExpr *>(node))
            return expression(index->target.get()) + "[" +
                   expression(index->index.get()) + "]";
        if (const auto *list = dynamic_cast<const ListLiteralExpr *>(node))
        {
            std::string result = typeName(list->inferredType) + "{";
            for (size_t i = 0; i < list->elements.size(); ++i)
            {
                if (i)
                    result += ", ";
                result += expression(list->elements[i].get());
            }
            return result + "}";
        }
        if (const auto *input = dynamic_cast<const InputExpr *>(node))
            return "phoenixRead<" + typeName(input->inferredType) + ">()";

        fail("Unsupported expression node in validated AST.");
        return "0";
    }

    std::string assignmentTarget(const Symbol *symbol,
                                 const std::vector<std::unique_ptr<ExprNode>> &indices)
    {
        std::string result = nameFor(symbol);
        for (const auto &index : indices)
            result += "[" + expression(index.get()) + "]";
        return result;
    }

    std::string declaration(const VarDeclStmt &decl)
    {
        const std::string prefix = decl.isConst ? "const " : "";
        const std::string varName = nameFor(decl.resolvedSymbol);
        if (decl.initializer)
            return prefix + typeName(decl.declaredType) + " " + varName +
                   " = " + expression(decl.initializer.get());
        return prefix + typeName(decl.declaredType) + " " + varName + "{}";
    }

    std::string assignment(const AssignStmt &assign)
    {
        return assignmentTarget(assign.resolvedSymbol, assign.indices) +
               " = " + expression(assign.value.get());
    }

    std::string forInitializer(const StmtNode *stmt)
    {
        if (const auto *decl = dynamic_cast<const VarDeclStmt *>(stmt))
            return declaration(*decl);
        if (const auto *assign = dynamic_cast<const AssignStmt *>(stmt))
            return assignment(*assign);
        fail("Unsupported ForLoop initializer in validated AST.");
        return {};
    }

    void line(const std::string &text = {})
    {
        source << std::string(static_cast<size_t>(indentation) * 4, ' ')
               << text << '\n';
    }

    void emitBlockContents(const BlockStmt *block)
    {
        if (!block)
        {
            fail("Missing block in validated AST.");
            return;
        }
        for (const auto &statement : block->statements)
            emitStatement(statement.get());
    }

    void emitStatement(const StmtNode *statement)
    {
        if (!statement)
            return;

        if (const auto *block = dynamic_cast<const BlockStmt *>(statement))
        {
            line("{");
            ++indentation;
            emitBlockContents(block);
            --indentation;
            line("}");
        }
        else if (const auto *decl = dynamic_cast<const VarDeclStmt *>(statement))
        {
            line(declaration(*decl) + ";");
        }
        else if (const auto *assign = dynamic_cast<const AssignStmt *>(statement))
        {
            line(assignment(*assign) + ";");
        }
        else if (const auto *call = dynamic_cast<const CallStmt *>(statement))
        {
            std::string invocation = nameFor(call->resolvedSymbol) + "(";
            for (size_t i = 0; i < call->args.size(); ++i)
            {
                if (i)
                    invocation += ", ";
                invocation += expression(call->args[i].get());
            }
            line(invocation + ");");
        }
        else if (const auto *check = dynamic_cast<const CheckStmt *>(statement))
        {
            for (size_t i = 0; i < check->branches.size(); ++i)
            {
                const auto &branch = check->branches[i];
                line(std::string(i == 0 ? "if (" : "else if (") +
                     expression(branch.condition.get()) + ") {");
                ++indentation;
                emitBlockContents(branch.block.get());
                --indentation;
                line("}");
            }
            if (check->otherwiseBlock)
            {
                line("else {");
                ++indentation;
                emitBlockContents(check->otherwiseBlock.get());
                --indentation;
                line("}");
            }
        }
        else if (const auto *whileLoop = dynamic_cast<const WhileStmt *>(statement))
        {
            line("while (" + expression(whileLoop->condition.get()) + ") {");
            ++indentation;
            emitBlockContents(whileLoop->body.get());
            --indentation;
            line("}");
        }
        else if (const auto *forLoop = dynamic_cast<const ForStmt *>(statement))
        {
            line("for (" + forInitializer(forLoop->init.get()) + "; " +
                 expression(forLoop->condition.get()) + "; " +
                 assignment(*forLoop->update) + ") {");
            ++indentation;
            emitBlockContents(forLoop->body.get());
            --indentation;
            line("}");
        }
        else if (const auto *multicase = dynamic_cast<const MulticaseStmt *>(statement))
        {
            const std::string selectorName =
                "phoenix_case_value_" + std::to_string(temporaryIndex++);
            line("{");
            ++indentation;
            line("const auto " + selectorName + " = " +
                 expression(multicase->selector.get()) + ";");
            line("(void)" + selectorName + ";");
            for (size_t i = 0; i < multicase->cases.size(); ++i)
            {
                const auto &clause = multicase->cases[i];
                line(std::string(i == 0 ? "if (" : "else if (") +
                     selectorName + " == " + expression(clause.caseLiteral.get()) + ") {");
                ++indentation;
                emitBlockContents(clause.block.get());
                --indentation;
                line("}");
            }
            if (multicase->defaultBlock)
            {
                line(multicase->cases.empty() ? "" : "else {");
                if (!multicase->cases.empty())
                    ++indentation;
                emitBlockContents(multicase->defaultBlock.get());
                if (!multicase->cases.empty())
                    --indentation;
                if (!multicase->cases.empty())
                    line("}");
            }
            --indentation;
            line("}");
        }
        else if (const auto *show = dynamic_cast<const ShowStmt *>(statement))
        {
            line("phoenixShowValue(" + expression(show->expression.get()) + ");");
            line("std::cout << '\\n';");
        }
        else if (const auto *input = dynamic_cast<const InputStmt *>(statement))
        {
            PhoenixType targetType = input->resolvedSymbol->type;
            for (size_t i = 0; i < input->indices.size(); ++i)
            {
                if (targetType.kind != TypeKind::LIST || !targetType.elementType)
                {
                    fail("Input target indexing does not match its resolved list type.");
                    return;
                }
                targetType = *targetType.elementType;
            }
            line(assignmentTarget(input->resolvedSymbol, input->indices) +
                 " = phoenixRead<" + typeName(targetType) + ">();");
        }
        else if (const auto *ret = dynamic_cast<const ReturnStmt *>(statement))
        {
            line(ret->value ? "return " + expression(ret->value.get()) + ";" : "return;");
        }
        else if (dynamic_cast<const HaltStmt *>(statement))
        {
            line("break;");
        }
        else if (dynamic_cast<const SkipStmt *>(statement))
        {
            line("continue;");
        }
        else
        {
            fail("Unsupported statement node in validated AST.");
        }
    }

    std::string routineName(const RoutineDeclNode &routine)
    {
        const Scope *global = symbolTable.getRoot();
        if (!global)
        {
            fail("Missing global scope.");
            return "phoenix_invalid";
        }
        const auto found = global->symbols.find(routine.name);
        if (found == global->symbols.end())
        {
            fail("Routine is missing from the semantic symbol table.");
            return "phoenix_invalid";
        }
        return nameFor(&found->second);
    }

    std::string parameterName(const RoutineDeclNode &routine, const ParamNode &param)
    {
        if (!routine.scope)
        {
            fail("Routine is missing its preserved scope.");
            return "phoenix_invalid";
        }
        const auto found = routine.scope->symbols.find(param.name);
        if (found == routine.scope->symbols.end())
        {
            fail("Routine parameter is missing from its preserved scope.");
            return "phoenix_invalid";
        }
        return nameFor(&found->second);
    }

    std::string prototype(const RoutineDeclNode &routine)
    {
        std::string result = typeName(routine.returnType) + " " + routineName(routine) + "(";
        for (size_t i = 0; i < routine.params.size(); ++i)
        {
            if (i)
                result += ", ";
            result += typeName(routine.params[i].type);
        }
        return result + ")";
    }

    void emitRoutine(const RoutineDeclNode &routine)
    {
        std::string signature = typeName(routine.returnType) + " " +
                                routineName(routine) + "(";
        for (size_t i = 0; i < routine.params.size(); ++i)
        {
            if (i)
                signature += ", ";
            signature += typeName(routine.params[i].type) + " " +
                         parameterName(routine, routine.params[i]);
        }
        line(signature + ") {");
        ++indentation;
        emitBlockContents(routine.body.get());
        --indentation;
        line("}");
        line();
    }

    void emitProgram(const ProgramNode &program)
    {
        source << "#include <cstdint>\n"
                  "#include <iostream>\n"
                  "#include <string>\n"
                  "#include <vector>\n\n"
                  "template <typename T>\n"
                  "void phoenixShowValue(const T &value) { std::cout << value; }\n\n"
                  "inline void phoenixShowValue(bool value) {\n"
                  "    std::cout << (value ? \"True\" : \"False\");\n"
                  "}\n\n"
                  "template <typename T>\n"
                  "void phoenixShowValue(const std::vector<T> &values) {\n"
                  "    std::cout << '[';\n"
                  "    for (std::size_t i = 0; i < values.size(); ++i) {\n"
                  "        if (i != 0) std::cout << \", \";\n"
                  "        phoenixShowValue(static_cast<T>(values[i]));\n"
                  "    }\n"
                  "    std::cout << ']';\n"
                  "}\n\n"
                  "template <typename T>\n"
                  "T phoenixRead() {\n"
                  "    T value{};\n"
                  "    std::cin >> value;\n"
                  "    return value;\n"
                  "}\n\n";

        for (const auto &routine : program.routines)
        {
            if (routine)
                line(prototype(*routine) + ";");
        }
        line();
        for (const auto &routine : program.routines)
        {
            if (routine)
                emitRoutine(*routine);
        }
        line("int main() {");
        ++indentation;
        const Scope *global = symbolTable.getRoot();
        if (!global)
        {
            fail("Missing global scope.");
        }
        else
        {
            const auto entry = global->symbols.find("_main");
            if (entry == global->symbols.end())
                fail("Program has no '_main' routine.");
            else
                line(nameFor(&entry->second) + "();");
        }
        line("return 0;");
        --indentation;
        line("}");
    }

public:
    explicit PhoenixCodeGenerator(const SymbolTable &table) : symbolTable(table) {}

    bool generate(const ProgramNode &program,
                  const std::string &outputPath,
                  std::string &errorMessage)
    {
        generatedNames.clear();
        source.str({});
        source.clear();
        error.clear();
        indentation = 0;
        temporaryIndex = 0;

        const auto entry = std::find_if(
            program.routines.begin(), program.routines.end(),
            [](const std::unique_ptr<RoutineDeclNode> &routine)
            {
                return routine && routine->name == "_main";
            });
        if (entry == program.routines.end())
        {
            errorMessage = "Executable Phoenix programs must define 'Routine _main{} -> Nothing'.";
            return false;
        }
        if (!(*entry)->params.empty() ||
            (*entry)->returnType.kind != TypeKind::NOTHING)
        {
            errorMessage = "Entry routine '_main' must take no parameters and return 'Nothing'.";
            return false;
        }

        collectNames(symbolTable.getRoot());
        emitProgram(program);
        if (!error.empty())
        {
            errorMessage = error;
            return false;
        }

        std::ofstream output(outputPath, std::ios::out | std::ios::binary);
        if (!output.is_open())
        {
            errorMessage = "Unable to open generated C++ file: " + outputPath;
            return false;
        }
        output << source.str();
        output.flush();
        if (!output)
        {
            errorMessage = "Failed while writing generated C++ file: " + outputPath;
            return false;
        }
        return true;
    }
};
