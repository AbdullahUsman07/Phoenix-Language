
// ast_printer.h
#pragma once

#include <iostream>
#include <string>
#include "ast.h"

class ASTPrinter
{
private:
    static std::string unaryOpStr(UnaryOp op)
    {
        return (op == UnaryOp::NEGATE) ? "-" : "!";
    }

    static std::string binaryOpStr(BinaryOp op)
    {
        switch (op)
        {
        case BinaryOp::ADD: return "+";
        case BinaryOp::SUB: return "-";
        case BinaryOp::MUL: return "*";
        case BinaryOp::DIV: return "/";
        case BinaryOp::EQ:  return "==";
        case BinaryOp::NEQ: return "!=";
        case BinaryOp::LT:  return "<";
        case BinaryOp::LTE: return "<=";
        case BinaryOp::GT:  return ">";
        case BinaryOp::GTE: return ">=";
        case BinaryOp::AND: return "AND";
        case BinaryOp::OR:  return "OR";
        }
        return "?";
    }

    static std::string branchPrefix(const std::string &prefix, bool isLast)
    {
        return prefix + (isLast ? "`-- " : "|-- ");
    }

    static std::string childPrefix(const std::string &prefix, bool isLast)
    {
        return prefix + (isLast ? "    " : "|   ");
    }

    void printExpr(const ExprNode *node, const std::string &prefix, bool isLast, const std::string &label = "") const
    {
        std::string head = branchPrefix(prefix, isLast) + (label.empty() ? "" : label + ": ");
        std::string next = childPrefix(prefix, isLast);

        if (!node)
        {
            std::cout << head << "<null-expr>\n";
            return;
        }

        std::string typeTag = " [type: " + node->inferredType.toString() + "]";

        if (const auto *lit = dynamic_cast<const LiteralExpr *>(node))
        {
            std::cout << head << "Literal(";
            switch (lit->kind)
            {
            case LiteralKind::INT:    std::cout << lit->intVal; break;
            case LiteralKind::FLOAT:  std::cout << lit->floatVal; break;
            case LiteralKind::BOOL:   std::cout << (lit->boolVal ? "True" : "False"); break;
            case LiteralKind::STRING: std::cout << "\"" << lit->strVal << "\""; break;
            }
            std::cout << ")" << typeTag << "\n";
        }
        else if (const auto *var = dynamic_cast<const VarExpr *>(node))
        {
            std::cout << head << "Var(" << var->name << ")" << typeTag << "\n";
        }
        else if (const auto *un = dynamic_cast<const UnaryExpr *>(node))
        {
            std::cout << head << "UnaryExpr(" << unaryOpStr(un->op) << ")" << typeTag << "\n";
            printExpr(un->right.get(), next, true, "Operand");
        }
        else if (const auto *bin = dynamic_cast<const BinaryExpr *>(node))
        {
            std::cout << head << "BinaryExpr(" << binaryOpStr(bin->op) << ")" << typeTag << "\n";
            printExpr(bin->left.get(), next, false, "Left");
            printExpr(bin->right.get(), next, true, "Right");
        }
        else if (const auto *call = dynamic_cast<const CallExpr *>(node))
        {
            std::cout << head << "CallExpr" << typeTag << "\n";
            printExpr(call->callee.get(), next, call->args.empty(), "Callee");
            for (size_t i = 0; i < call->args.size(); ++i)
            {
                printExpr(call->args[i].get(), next, i + 1 == call->args.size(),
                          "Arg[" + std::to_string(i) + "]");
            }
        }
        else if (const auto *idx = dynamic_cast<const IndexExpr *>(node))
        {
            std::cout << head << "IndexExpr" << typeTag << "\n";
            printExpr(idx->target.get(), next, false, "Target");
            printExpr(idx->index.get(), next, true, "Index");
        }
        else if (const auto *listLit = dynamic_cast<const ListLiteralExpr *>(node))
        {
            std::cout << head << "ListLiteral(" << listLit->elements.size() << " elems)" << typeTag << "\n";
            for (size_t i = 0; i < listLit->elements.size(); ++i)
            {
                printExpr(listLit->elements[i].get(), next, i + 1 == listLit->elements.size(),
                          "Elem[" + std::to_string(i) + "]");
            }
        }
        else if (dynamic_cast<const InputExpr *>(node))
        {
            std::cout << head << "InputExpr{}" << typeTag << "\n";
        }
    }

    void printStmt(const StmtNode *node, const std::string &prefix, bool isLast) const
    {
        std::string head = branchPrefix(prefix, isLast);
        std::string next = childPrefix(prefix, isLast);

        if (!node)
        {
            std::cout << head << "<null-stmt>\n";
            return;
        }

        if (const auto *blk = dynamic_cast<const BlockStmt *>(node))
        {
            std::cout << head << "BlockStmt (" << blk->statements.size() << " stmts)\n";
            for (size_t i = 0; i < blk->statements.size(); ++i)
            {
                printStmt(blk->statements[i].get(), next, i + 1 == blk->statements.size());
            }
        }
        else if (const auto *decl = dynamic_cast<const VarDeclStmt *>(node))
        {
            std::cout << head << (decl->isConst ? "ConstDecl(" : "VarDecl(")
                      << decl->name << " : " << decl->declaredType.toString() << ")\n";
            if (decl->initializer)
            {
                printExpr(decl->initializer.get(), next, true, "Init");
            }
        }
        else if (const auto *assign = dynamic_cast<const AssignStmt *>(node))
        {
            std::cout << head << "AssignStmt(" << assign->targetName << ")\n";
            for (size_t i = 0; i < assign->indices.size(); ++i)
            {
                printExpr(assign->indices[i].get(), next, false, "Index[" + std::to_string(i) + "]");
            }
            printExpr(assign->value.get(), next, true, "Value");
        }
        else if (const auto *call = dynamic_cast<const CallStmt *>(node))
        {
            std::cout << head << "CallStmt(" << call->callee << ")\n";
            for (size_t i = 0; i < call->args.size(); ++i)
            {
                printExpr(call->args[i].get(), next, i + 1 == call->args.size(),
                          "Arg[" + std::to_string(i) + "]");
            }
        }
        else if (const auto *chk = dynamic_cast<const CheckStmt *>(node))
        {
            std::cout << head << "CheckStmt\n";
            for (size_t i = 0; i < chk->branches.size(); ++i)
            {
                bool lastBranch = (i + 1 == chk->branches.size()) && !chk->otherwiseBlock;
                std::string brTag = (i == 0) ? "Check" : "CheckIf";
                std::cout << branchPrefix(next, lastBranch) << brTag << "Branch\n";
                std::string brNext = childPrefix(next, lastBranch);
                printExpr(chk->branches[i].condition.get(), brNext, false, "Cond");
                printStmt(chk->branches[i].block.get(), brNext, true);
            }
            if (chk->otherwiseBlock)
            {
                std::cout << branchPrefix(next, true) << "OtherwiseBranch\n";
                printStmt(chk->otherwiseBlock.get(), childPrefix(next, true), true);
            }
        }
        else if (const auto *whl = dynamic_cast<const WhileStmt *>(node))
        {
            std::cout << head << "WhileStmt\n";
            printExpr(whl->condition.get(), next, false, "Cond");
            printStmt(whl->body.get(), next, true);
        }
        else if (const auto *fr = dynamic_cast<const ForStmt *>(node))
        {
            std::cout << head << "ForStmt\n";
            printStmt(fr->init.get(), next, false);
            printExpr(fr->condition.get(), next, false, "Cond");
            printStmt(fr->update.get(), next, false);
            printStmt(fr->body.get(), next, true);
        }
        else if (const auto *mc = dynamic_cast<const MulticaseStmt *>(node))
        {
            std::cout << head << "MulticaseStmt\n";
            printExpr(mc->selector.get(), next, mc->cases.empty() && !mc->defaultBlock, "Selector");
            for (size_t i = 0; i < mc->cases.size(); ++i)
            {
                bool lastCase = (i + 1 == mc->cases.size()) && !mc->defaultBlock;
                std::cout << branchPrefix(next, lastCase) << "WhenClause\n";
                std::string cNext = childPrefix(next, lastCase);
                printExpr(mc->cases[i].caseLiteral.get(), cNext, false, "Case");
                printStmt(mc->cases[i].block.get(), cNext, true);
            }
            if (mc->defaultBlock)
            {
                std::cout << branchPrefix(next, true) << "DefaultClause\n";
                printStmt(mc->defaultBlock.get(), childPrefix(next, true), true);
            }
        }
        else if (const auto *shw = dynamic_cast<const ShowStmt *>(node))
        {
            std::cout << head << "ShowStmt\n";
            printExpr(shw->expression.get(), next, true, "Expr");
        }
        else if (const auto *inp = dynamic_cast<const InputStmt *>(node))
        {
            std::cout << head << "InputStmt(" << inp->targetName << ")\n";
            for (size_t i = 0; i < inp->indices.size(); ++i)
            {
                printExpr(inp->indices[i].get(), next, i + 1 == inp->indices.size(),
                          "Index[" + std::to_string(i) + "]");
            }
        }
        else if (const auto *ret = dynamic_cast<const ReturnStmt *>(node))
        {
            std::cout << head << "ReturnStmt\n";
            if (ret->value)
            {
                printExpr(ret->value.get(), next, true, "Value");
            }
        }
        else if (dynamic_cast<const HaltStmt *>(node))
        {
            std::cout << head << "HaltStmt\n";
        }
        else if (dynamic_cast<const SkipStmt *>(node))
        {
            std::cout << head << "SkipStmt\n";
        }
    }

public:
    void print(const ProgramNode &program) const
    {
        std::cout << "\n=== Abstract Syntax Tree (AST) ===\n";
        std::cout << "Program (" << program.routines.size() << " routine(s))\n";

        for (size_t i = 0; i < program.routines.size(); ++i)
        {
            const auto &r = program.routines[i];
            if (!r)
                continue;

            bool isLast = (i + 1 == program.routines.size());
            std::cout << branchPrefix("", isLast) << "RoutineDecl(" << r->name << ") -> "
                      << r->returnType.toString() << "\n";

            std::string next = childPrefix("", isLast);
            std::cout << branchPrefix(next, false) << "Params (" << r->params.size() << ")\n";
            std::string paramPrefix = childPrefix(next, false);
            for (size_t p = 0; p < r->params.size(); ++p)
            {
                std::cout << branchPrefix(paramPrefix, p + 1 == r->params.size())
                          << r->params[p].name << " : " << r->params[p].type.toString() << "\n";
            }

            printStmt(r->body.get(), next, true);
        }
    }
};