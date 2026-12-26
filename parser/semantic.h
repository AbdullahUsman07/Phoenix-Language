// semantic.h
#pragma once

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>
#include "ast.h"
#include "diagnostic.h"
#include "symbol_table.h"

class PhoenixSemanticAnalyzer
{
private:
    SymbolTable symTable;
    int errorCount = 0;
    std::vector<PhoenixDiagnostic> diagnostics;

    // Contextual state for the currently analyzed routine
    PhoenixType currentReturnType = PhoenixType::makePrimitive(TypeKind::NOTHING);
    std::string currentRoutineName;
    int loopDepth = 0;

    void reportError(int line, int col, const std::string &message)
    {
        errorCount++;
        diagnostics.push_back({DiagnosticStage::SEMANTIC, line, col, message});
    }

    // 'Nothing' is only valid as a routine return type, never for variables, parameters, or List elements
    bool isValidDataType(const PhoenixType &type) const
    {
        if (type.kind == TypeKind::NOTHING)
            return false;
        if (type.kind == TypeKind::LIST)
        {
            if (!type.elementType)
                return false;
            return isValidDataType(*type.elementType);
        }
        return true;
    }

    bool isNumeric(const PhoenixType &type) const
    {
        return type.kind == TypeKind::INTEGER || type.kind == TypeKind::FLOAT;
    }

    // Checks whether `actual` can be assigned/passed where `expected` is required
    bool isAssignable(const PhoenixType &expected, const PhoenixType &actual) const
    {
        if (expected.kind == TypeKind::ERROR || actual.kind == TypeKind::ERROR)
            return true;

        if (expected.equals(actual))
            return true;

        // Implicit numeric widening: Integer -> Float
        if (expected.kind == TypeKind::FLOAT && actual.kind == TypeKind::INTEGER)
            return true;

        return false;
    }

    // ========================================================================
    // Pass 1: Global Routine Registration
    // ========================================================================

    void registerRoutines(ProgramNode &program)
    {
        for (const auto &routine : program.routines)
        {
            if (!routine || routine->name == "<invalid_routine>")
                continue;

            if (routine->returnType.kind == TypeKind::LIST && !isValidDataType(routine->returnType))
            {
                reportError(routine->line, routine->col,
                            "Invalid return type '" + routine->returnType.toString() +
                                "' for routine '" + routine->name + "'.");
            }

            std::vector<PhoenixType> paramTypes;
            paramTypes.reserve(routine->params.size());

            for (const auto &param : routine->params)
            {
                if (!isValidDataType(param.type))
                {
                    reportError(param.line, param.col,
                                "Parameter '" + param.name + "' cannot have type '" +
                                    param.type.toString() + "'.");
                    paramTypes.push_back(PhoenixType::makePrimitive(TypeKind::ERROR));
                }
                else
                {
                    paramTypes.push_back(param.type);
                }
            }

            Symbol routineSym;
            routineSym.name = routine->name;
            routineSym.kind = SymbolKind::ROUTINE;
            routineSym.type = routine->returnType;
            routineSym.isConst = true;
            routineSym.isInitialized = true;
            routineSym.paramTypes = std::move(paramTypes);
            routineSym.line = routine->line;
            routineSym.col = routine->col;

            if (!symTable.defineGlobal(routineSym))
            {
                reportError(routine->line, routine->col,
                            "Duplicate routine definition '" + routine->name + "'.");
            }
        }
    }

    // ========================================================================
    // Pass 2: Routine Body, Scope & Type Verification
    // ========================================================================

    void analyzeRoutine(RoutineDeclNode &routine)
    {
        if (routine.name == "<invalid_routine>")
            return;

        currentRoutineName = routine.name;
        currentReturnType = routine.returnType;
        loopDepth = 0;

        routine.scope = symTable.enterScope("Routine '" + routine.name + "'");

        // Register parameters in the routine's top-level scope
        for (const auto &param : routine.params)
        {
            PhoenixType pType = isValidDataType(param.type)
                                    ? param.type
                                    : PhoenixType::makePrimitive(TypeKind::ERROR);

            Symbol paramSym;
            paramSym.name = param.name;
            paramSym.kind = SymbolKind::PARAMETER;
            paramSym.type = pType;
            paramSym.isConst = false;
            paramSym.isInitialized = true;
            paramSym.line = param.line;
            paramSym.col = param.col;

            if (!symTable.define(paramSym))
            {
                reportError(param.line, param.col,
                            "Duplicate parameter '" + param.name + "' in routine '" +
                                routine.name + "'.");
            }
        }

        // Analyze body in the same scope so local variables cannot shadow parameter names at top level
        if (routine.body)
        {
            analyzeBlock(*routine.body, /*createNewScope=*/false);

            if (routine.returnType.kind != TypeKind::NOTHING &&
                routine.returnType.kind != TypeKind::ERROR &&
                !blockAlwaysReturns(*routine.body))
            {
                reportError(routine.line, routine.col,
                            "Non-Nothing routine '" + routine.name +
                                "' may exit without returning a value of type '" +
                                routine.returnType.toString() + "'.");
            }
        }

        // Scope stays preserved in the tree; cursor simply returns to Global
        symTable.exitScope();
    }

    void analyzeBlock(BlockStmt &block,
                      bool createNewScope = true,
                      const std::string &scopeLabel = "Block")
    {
        if (createNewScope)
        {
            block.scope = symTable.enterScope(scopeLabel);
        }
        else
        {
            block.scope = symTable.getCurrent();
        }

        for (const auto &stmt : block.statements)
        {
            if (stmt)
            {
                analyzeStatement(*stmt);
            }
        }

        if (createNewScope)
        {
            symTable.exitScope();
        }
    }

    // Conservative control-flow check ensuring all execution paths hit a Return statement
    bool blockAlwaysReturns(const BlockStmt &block) const
    {
        for (const auto &stmt : block.statements)
        {
            if (!stmt)
                continue;

            if (dynamic_cast<const ReturnStmt *>(stmt.get()))
            {
                return true;
            }

            if (const auto *chk = dynamic_cast<const CheckStmt *>(stmt.get()))
            {
                if (!chk->otherwiseBlock)
                    continue;

                bool allBranchesReturn = true;
                for (const auto &br : chk->branches)
                {
                    if (!br.block || !blockAlwaysReturns(*br.block))
                    {
                        allBranchesReturn = false;
                        break;
                    }
                }
                if (allBranchesReturn && blockAlwaysReturns(*chk->otherwiseBlock))
                {
                    return true;
                }
            }

            if (const auto *mc = dynamic_cast<const MulticaseStmt *>(stmt.get()))
            {
                if (!mc->defaultBlock)
                    continue;

                bool allCasesReturn = true;
                for (const auto &wc : mc->cases)
                {
                    if (!wc.block || !blockAlwaysReturns(*wc.block))
                    {
                        allCasesReturn = false;
                        break;
                    }
                }
                if (allCasesReturn && blockAlwaysReturns(*mc->defaultBlock))
                {
                    return true;
                }
            }
        }
        return false;
    }

    // ========================================================================
    // Statement Analysis
    // ========================================================================

    void analyzeStatement(StmtNode &stmt)
    {
        if (auto *decl = dynamic_cast<VarDeclStmt *>(&stmt))
        {
            analyzeVarDecl(*decl);
        }
        else if (auto *assign = dynamic_cast<AssignStmt *>(&stmt))
        {
            analyzeAssign(*assign);
        }
        else if (auto *call = dynamic_cast<CallStmt *>(&stmt))
        {
            analyzeCallStmt(*call);
        }
        else if (auto *chk = dynamic_cast<CheckStmt *>(&stmt))
        {
            analyzeCheckStmt(*chk);
        }
        else if (auto *whl = dynamic_cast<WhileStmt *>(&stmt))
        {
            analyzeWhileStmt(*whl);
        }
        else if (auto *fr = dynamic_cast<ForStmt *>(&stmt))
        {
            analyzeForStmt(*fr);
        }
        else if (auto *mc = dynamic_cast<MulticaseStmt *>(&stmt))
        {
            analyzeMulticaseStmt(*mc);
        }
        else if (auto *shw = dynamic_cast<ShowStmt *>(&stmt))
        {
            analyzeShowStmt(*shw);
        }
        else if (auto *inp = dynamic_cast<InputStmt *>(&stmt))
        {
            analyzeInputStmt(*inp);
        }
        else if (auto *ret = dynamic_cast<ReturnStmt *>(&stmt))
        {
            analyzeReturnStmt(*ret);
        }
        else if (auto *hlt = dynamic_cast<HaltStmt *>(&stmt))
        {
            if (loopDepth == 0)
            {
                reportError(hlt->line, hlt->col,
                            "'Halt~' can only be used inside a 'WhileLoop' or 'ForLoop'.");
            }
        }
        else if (auto *skp = dynamic_cast<SkipStmt *>(&stmt))
        {
            if (loopDepth == 0)
            {
                reportError(skp->line, skp->col,
                            "'Skip~' can only be used inside a 'WhileLoop' or 'ForLoop'.");
            }
        }
    }

    void analyzeVarDecl(VarDeclStmt &decl)
    {
        PhoenixType effectiveType = decl.declaredType;
        if (!isValidDataType(decl.declaredType))
        {
            reportError(decl.line, decl.col,
                        "Identifier '" + decl.name + "' cannot be declared with type '" +
                            decl.declaredType.toString() + "'.");
            effectiveType = PhoenixType::makePrimitive(TypeKind::ERROR);
        }

        if (decl.isConst && !decl.initializer)
        {
            reportError(decl.line, decl.col,
                        "Constant '" + decl.name + "' must be initialized at declaration.");
        }

        if (decl.initializer)
        {
            analyzeExpression(*decl.initializer, &effectiveType);
            if (!isAssignable(effectiveType, decl.initializer->inferredType))
            {
                reportError(decl.line, decl.col,
                            "Type mismatch in initialization of '" + decl.name +
                                "': expected '" + effectiveType.toString() +
                                "', got '" + decl.initializer->inferredType.toString() + "'.");
            }
        }

        Symbol sym;
        sym.name = decl.name;
        sym.kind = SymbolKind::VARIABLE;
        sym.type = effectiveType;
        sym.isConst = decl.isConst;
        sym.isInitialized = (decl.initializer != nullptr);
        sym.line = decl.line;
        sym.col = decl.col;

        if (!symTable.define(sym))
        {
            reportError(decl.line, decl.col,
                        "Redeclaration of identifier '" + decl.name + "' in the same scope.");
        }
        else
        {
            decl.resolvedSymbol = symTable.resolveLocal(decl.name);
        }
    }

    void analyzeAssign(AssignStmt &assign)
    {
        Symbol *sym = symTable.resolve(assign.targetName);
        if (!sym)
        {
            reportError(assign.line, assign.col,
                        "Undeclared identifier '" + assign.targetName + "'.");
            if (assign.value)
            {
                analyzeExpression(*assign.value);
            }
            return;
        }

        if (sym->kind == SymbolKind::ROUTINE)
        {
            reportError(assign.line, assign.col,
                        "Cannot assign a value to routine '" + assign.targetName + "'.");
            return;
        }

        assign.resolvedSymbol = sym;

        if (sym->isConst)
        {
            if (assign.indices.empty())
            {
                reportError(assign.line, assign.col,
                            "Cannot reassign constant '" + assign.targetName + "'.");
            }
            else
            {
                reportError(assign.line, assign.col,
                            "Cannot modify elements of constant list '" + assign.targetName + "'.");
            }
        }

        PhoenixType targetType = sym->type;
        for (const auto &idxExpr : assign.indices)
        {
            if (!idxExpr)
                continue;

            analyzeExpression(*idxExpr);
            if (idxExpr->inferredType.kind != TypeKind::INTEGER &&
                idxExpr->inferredType.kind != TypeKind::ERROR)
            {
                reportError(idxExpr->line, idxExpr->col,
                            "List index must be 'Integer', got '" +
                                idxExpr->inferredType.toString() + "'.");
            }

            if (targetType.kind == TypeKind::LIST && targetType.elementType)
            {
                targetType = *targetType.elementType;
            }
            else if (targetType.kind != TypeKind::ERROR)
            {
                reportError(idxExpr->line, idxExpr->col,
                            "Cannot index non-list type '" + targetType.toString() + "'.");
                targetType = PhoenixType::makePrimitive(TypeKind::ERROR);
            }
        }

        if (assign.value)
        {
            analyzeExpression(*assign.value, &targetType);
            if (!isAssignable(targetType, assign.value->inferredType))
            {
                reportError(assign.line, assign.col,
                            "Type mismatch in assignment to '" + assign.targetName +
                                "': expected '" + targetType.toString() +
                                "', got '" + assign.value->inferredType.toString() + "'.");
            }
        }

        if (assign.indices.empty())
        {
            sym->isInitialized = true;
        }
    }

    void analyzeCallStmt(CallStmt &call)
    {
        Symbol *sym = symTable.resolve(call.callee);
        if (!sym)
        {
            reportError(call.line, call.col,
                        "Call to undeclared routine '" + call.callee + "'.");
            for (const auto &arg : call.args)
            {
                if (arg)
                    analyzeExpression(*arg);
            }
            return;
        }

        if (sym->kind != SymbolKind::ROUTINE)
        {
            reportError(call.line, call.col,
                        "Identifier '" + call.callee + "' is not a routine and cannot be called.");
            return;
        }

        call.resolvedSymbol = sym;
        verifyArguments(call.callee, sym->paramTypes, call.args, call.line, call.col);
    }

    void analyzeCheckStmt(CheckStmt &chk)
    {
        for (size_t i = 0; i < chk.branches.size(); ++i)
        {
            const auto &branch = chk.branches[i];
            if (branch.condition)
            {
                analyzeExpression(*branch.condition);
                if (branch.condition->inferredType.kind != TypeKind::BOOL &&
                    branch.condition->inferredType.kind != TypeKind::ERROR)
                {
                    reportError(branch.line, branch.col,
                                "Condition in 'Check'/'CheckIf' must be 'Bool', got '" +
                                    branch.condition->inferredType.toString() + "'.");
                }
            }
            if (branch.block)
            {
                std::string label = (i == 0 ? "Check" : "CheckIf") +
                                    std::string(" (L") + std::to_string(branch.line) + ")";
                analyzeBlock(*branch.block, /*createNewScope=*/true, label);
            }
        }

        if (chk.otherwiseBlock)
        {
            analyzeBlock(*chk.otherwiseBlock, /*createNewScope=*/true,
                         "Otherwise (L" + std::to_string(chk.otherwiseBlock->line) + ")");
        }
    }

    void analyzeWhileStmt(WhileStmt &whl)
    {
        if (whl.condition)
        {
            analyzeExpression(*whl.condition);
            if (whl.condition->inferredType.kind != TypeKind::BOOL &&
                whl.condition->inferredType.kind != TypeKind::ERROR)
            {
                reportError(whl.line, whl.col,
                            "Condition in 'WhileLoop' must be 'Bool', got '" +
                                whl.condition->inferredType.toString() + "'.");
            }
        }

        loopDepth++;
        if (whl.body)
        {
            analyzeBlock(*whl.body, /*createNewScope=*/true,
                         "WhileLoop (L" + std::to_string(whl.line) + ")");
        }
        loopDepth--;
    }

    void analyzeForStmt(ForStmt &fr)
    {
        // Preserves loop initializer variables (e.g., Let _i: Integer = 0) in their own scope
        fr.scope = symTable.enterScope("ForLoop Header (L" + std::to_string(fr.line) + ")");

        if (fr.init)
        {
            analyzeStatement(*fr.init);
        }

        if (fr.condition)
        {
            analyzeExpression(*fr.condition);
            if (fr.condition->inferredType.kind != TypeKind::BOOL &&
                fr.condition->inferredType.kind != TypeKind::ERROR)
            {
                reportError(fr.line, fr.col,
                            "Condition in 'ForLoop' must be 'Bool', got '" +
                                fr.condition->inferredType.toString() + "'.");
            }
        }

        if (fr.update)
        {
            analyzeAssign(*fr.update);
        }

        loopDepth++;
        if (fr.body)
        {
            analyzeBlock(*fr.body, /*createNewScope=*/true,
                         "ForLoop Body (L" + std::to_string(fr.line) + ")");
        }
        loopDepth--;

        symTable.exitScope();
    }

    std::string extractCaseKey(ExprNode *node) const
    {
        if (auto *lit = dynamic_cast<LiteralExpr *>(node))
        {
            switch (lit->kind)
            {
            case LiteralKind::INT:
                return "INT:" + std::to_string(lit->intVal);
            case LiteralKind::FLOAT:
                return "FLOAT:" + std::to_string(lit->floatVal);
            case LiteralKind::BOOL:
                return "BOOL:" + std::string(lit->boolVal ? "1" : "0");
            case LiteralKind::STRING:
                return "STR:" + lit->strVal;
            }
        }
        if (auto *un = dynamic_cast<UnaryExpr *>(node))
        {
            if (un->op == UnaryOp::NEGATE)
            {
                if (auto *lit = dynamic_cast<LiteralExpr *>(un->right.get()))
                {
                    if (lit->kind == LiteralKind::INT)
                        return "INT:" + std::to_string(-lit->intVal);
                    if (lit->kind == LiteralKind::FLOAT)
                        return "FLOAT:" + std::to_string(-lit->floatVal);
                }
            }
        }
        return "";
    }

    void analyzeMulticaseStmt(MulticaseStmt &mc)
    {
        PhoenixType selectorType = PhoenixType::makePrimitive(TypeKind::ERROR);
        if (mc.selector)
        {
            analyzeExpression(*mc.selector);
            selectorType = mc.selector->inferredType;

            if (selectorType.kind == TypeKind::NOTHING || selectorType.kind == TypeKind::LIST)
            {
                reportError(mc.line, mc.col,
                            "'Multicase' selector cannot have type '" +
                                selectorType.toString() + "'.");
                selectorType = PhoenixType::makePrimitive(TypeKind::ERROR);
            }
        }

        std::unordered_set<std::string> seenCases;
        for (const auto &wc : mc.cases)
        {
            if (wc.caseLiteral)
            {
                analyzeExpression(*wc.caseLiteral);
                if (!isAssignable(selectorType, wc.caseLiteral->inferredType))
                {
                    reportError(wc.line, wc.col,
                                "'When' literal type '" + wc.caseLiteral->inferredType.toString() +
                                    "' does not match 'Multicase' selector type '" +
                                    selectorType.toString() + "'.");
                }

                std::string key = extractCaseKey(wc.caseLiteral.get());
                if (!key.empty() && !seenCases.insert(key).second)
                {
                    reportError(wc.line, wc.col,
                                "Duplicate 'When' case value in 'Multicase' statement.");
                }
            }

            if (wc.block)
            {
                analyzeBlock(*wc.block, /*createNewScope=*/true,
                             "When (L" + std::to_string(wc.line) + ")");
            }
        }

        if (mc.defaultBlock)
        {
            analyzeBlock(*mc.defaultBlock, /*createNewScope=*/true,
                         "Default (L" + std::to_string(mc.defaultBlock->line) + ")");
        }
    }

    void analyzeShowStmt(ShowStmt &shw)
    {
        if (!shw.expression)
            return;

        analyzeExpression(*shw.expression);
        if (shw.expression->inferredType.kind == TypeKind::NOTHING)
        {
            reportError(shw.line, shw.col,
                        "Cannot pass an expression of type 'Nothing' to 'Show'.");
        }
    }

    void analyzeInputStmt(InputStmt &inp)
    {
        Symbol *sym = symTable.resolve(inp.targetName);
        if (!sym)
        {
            reportError(inp.line, inp.col,
                        "Undeclared identifier '" + inp.targetName + "' in 'Input'.");
            return;
        }

        if (sym->kind == SymbolKind::ROUTINE)
        {
            reportError(inp.line, inp.col,
                        "Cannot read 'Input' into routine '" + inp.targetName + "'.");
            return;
        }

        inp.resolvedSymbol = sym;

        if (sym->isConst)
        {
            reportError(inp.line, inp.col,
                        "Cannot read 'Input' into constant '" + inp.targetName + "'.");
        }

        PhoenixType targetType = sym->type;
        for (const auto &idxExpr : inp.indices)
        {
            if (!idxExpr)
                continue;

            analyzeExpression(*idxExpr);
            if (idxExpr->inferredType.kind != TypeKind::INTEGER &&
                idxExpr->inferredType.kind != TypeKind::ERROR)
            {
                reportError(idxExpr->line, idxExpr->col,
                            "List index in 'Input' must be 'Integer', got '" +
                                idxExpr->inferredType.toString() + "'.");
            }

            if (targetType.kind == TypeKind::LIST && targetType.elementType)
            {
                targetType = *targetType.elementType;
            }
            else if (targetType.kind != TypeKind::ERROR)
            {
                reportError(idxExpr->line, idxExpr->col,
                            "Cannot index non-list type '" + targetType.toString() + "' in 'Input'.");
                targetType = PhoenixType::makePrimitive(TypeKind::ERROR);
            }
        }

        if (targetType.kind == TypeKind::LIST)
        {
            reportError(inp.line, inp.col,
                        "Cannot read 'Input' directly into a whole list '" +
                            targetType.toString() + "'; index an element instead.");
        }

        if (inp.indices.empty())
        {
            sym->isInitialized = true;
        }
    }

    void analyzeReturnStmt(ReturnStmt &ret)
    {
        if (!ret.value)
        {
            if (currentReturnType.kind != TypeKind::NOTHING &&
                currentReturnType.kind != TypeKind::ERROR)
            {
                reportError(ret.line, ret.col,
                            "Routine '" + currentRoutineName + "' must return a value of type '" +
                                currentReturnType.toString() + "'.");
            }
            return;
        }

        if (currentReturnType.kind == TypeKind::NOTHING)
        {
            reportError(ret.line, ret.col,
                        "Routine '" + currentRoutineName +
                            "' has return type 'Nothing' and cannot return a value.");
            analyzeExpression(*ret.value);
            return;
        }

        analyzeExpression(*ret.value, &currentReturnType);
        if (!isAssignable(currentReturnType, ret.value->inferredType))
        {
            reportError(ret.line, ret.col,
                        "Return type mismatch in routine '" + currentRoutineName +
                            "': expected '" + currentReturnType.toString() +
                            "', got '" + ret.value->inferredType.toString() + "'.");
        }
    }

    void verifyArguments(const std::string &routineName,
                         const std::vector<PhoenixType> &paramTypes,
                         const std::vector<std::unique_ptr<ExprNode>> &args,
                         int line,
                         int col)
    {
        if (args.size() != paramTypes.size())
        {
            reportError(line, col,
                        "Routine '" + routineName + "' expects " +
                            std::to_string(paramTypes.size()) + " argument(s), but got " +
                            std::to_string(args.size()) + ".");
        }

        size_t count = std::min(args.size(), paramTypes.size());
        for (size_t i = 0; i < args.size(); ++i)
        {
            if (!args[i])
                continue;

            const PhoenixType *hint = (i < count) ? &paramTypes[i] : nullptr;
            analyzeExpression(*args[i], hint);

            if (i < count && !isAssignable(paramTypes[i], args[i]->inferredType))
            {
                reportError(args[i]->line, args[i]->col,
                            "Argument " + std::to_string(i + 1) + " of routine '" + routineName +
                                "' expects '" + paramTypes[i].toString() +
                                "', got '" + args[i]->inferredType.toString() + "'.");
            }
        }
    }

    // ========================================================================
    // Expression Analysis (Bottom-Up Type Inference)
    // ========================================================================

    void analyzeExpression(ExprNode &expr,
                           const PhoenixType *expectedType = nullptr,
                           bool allowMinimumIntegerMagnitude = false)
    {
        if (auto *lit = dynamic_cast<LiteralExpr *>(&expr))
        {
            switch (lit->kind)
            {
            case LiteralKind::INT:
                lit->inferredType = PhoenixType::makePrimitive(TypeKind::INTEGER);
                if (lit->intVal > std::numeric_limits<std::int32_t>::max() &&
                    !(allowMinimumIntegerMagnitude &&
                      lit->intVal == static_cast<long long>(std::numeric_limits<std::int32_t>::max()) + 1))
                {
                    reportError(lit->line, lit->col,
                                "Integer literal is outside the signed 32-bit range.");
                }
                break;
            case LiteralKind::FLOAT:
                lit->inferredType = PhoenixType::makePrimitive(TypeKind::FLOAT);
                break;
            case LiteralKind::BOOL:
                lit->inferredType = PhoenixType::makePrimitive(TypeKind::BOOL);
                break;
            case LiteralKind::STRING:
                lit->inferredType = PhoenixType::makePrimitive(TypeKind::STRING);
                break;
            }
            return;
        }

        if (auto *var = dynamic_cast<VarExpr *>(&expr))
        {
            Symbol *sym = symTable.resolve(var->name);
            if (!sym)
            {
                reportError(var->line, var->col,
                            "Undeclared identifier '" + var->name + "'.");
                var->inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
                return;
            }
            if (sym->kind == SymbolKind::ROUTINE)
            {
                reportError(var->line, var->col,
                            "Routine '" + var->name + "' cannot be used as a value without '{...}'.");
                var->inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
                return;
            }
            if (!sym->isInitialized)
            {
                reportError(var->line, var->col,
                            "Variable '" + var->name + "' is used before being initialized.");
            }
            var->resolvedSymbol = sym;
            var->inferredType = sym->type;
            return;
        }

        if (auto *un = dynamic_cast<UnaryExpr *>(&expr))
        {
            const auto *intLiteral = dynamic_cast<const LiteralExpr *>(un->right.get());
            const bool allowMinimumIntegerMagnitude =
                un->op == UnaryOp::NEGATE && intLiteral &&
                intLiteral->kind == LiteralKind::INT &&
                intLiteral->intVal ==
                    static_cast<long long>(std::numeric_limits<std::int32_t>::max()) + 1;
            analyzeExpression(*un->right, nullptr, allowMinimumIntegerMagnitude);
            const PhoenixType &rt = un->right->inferredType;

            if (rt.kind == TypeKind::ERROR)
            {
                un->inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
                return;
            }

            if (un->op == UnaryOp::NEGATE)
            {
                if (!isNumeric(rt))
                {
                    reportError(un->line, un->col,
                                "Unary '-' requires 'Integer' or 'Float', got '" +
                                    rt.toString() + "'.");
                    un->inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
                }
                else
                {
                    un->inferredType = rt;
                }
            }
            else if (un->op == UnaryOp::NOT)
            {
                if (rt.kind != TypeKind::BOOL)
                {
                    reportError(un->line, un->col,
                                "Unary '!' requires 'Bool', got '" + rt.toString() + "'.");
                    un->inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
                }
                else
                {
                    un->inferredType = PhoenixType::makePrimitive(TypeKind::BOOL);
                }
            }
            return;
        }

        if (auto *bin = dynamic_cast<BinaryExpr *>(&expr))
        {
            analyzeBinaryExpr(*bin);
            return;
        }

        if (auto *call = dynamic_cast<CallExpr *>(&expr))
        {
            analyzeCallExpr(*call);
            return;
        }

        if (auto *idx = dynamic_cast<IndexExpr *>(&expr))
        {
            analyzeIndexExpr(*idx);
            return;
        }

        if (auto *listLit = dynamic_cast<ListLiteralExpr *>(&expr))
        {
            analyzeListLiteral(*listLit, expectedType);
            return;
        }

        if (auto *inpExpr = dynamic_cast<InputExpr *>(&expr))
        {
            analyzeInputExpr(*inpExpr, expectedType);
            return;
        }
    }

    void analyzeBinaryExpr(BinaryExpr &bin)
    {
        analyzeExpression(*bin.left);
        analyzeExpression(*bin.right);

        const PhoenixType &lt = bin.left->inferredType;
        const PhoenixType &rt = bin.right->inferredType;

        if (lt.kind == TypeKind::ERROR || rt.kind == TypeKind::ERROR)
        {
            bin.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            return;
        }

        switch (bin.op)
        {
        case BinaryOp::ADD:
        case BinaryOp::SUB:
        case BinaryOp::MUL:
        case BinaryOp::DIV:
            if (!isNumeric(lt) || !isNumeric(rt))
            {
                reportError(bin.line, bin.col,
                            "Arithmetic operator requires numeric operands ('Integer' or 'Float'), got '" +
                                lt.toString() + "' and '" + rt.toString() + "'.");
                bin.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            }
            else if (lt.kind == TypeKind::FLOAT || rt.kind == TypeKind::FLOAT)
            {
                bin.inferredType = PhoenixType::makePrimitive(TypeKind::FLOAT);
            }
            else
            {
                bin.inferredType = PhoenixType::makePrimitive(TypeKind::INTEGER);
            }
            break;

        case BinaryOp::LT:
        case BinaryOp::LTE:
        case BinaryOp::GT:
        case BinaryOp::GTE:
            if (!isNumeric(lt) || !isNumeric(rt))
            {
                reportError(bin.line, bin.col,
                            "Relational comparison requires numeric operands, got '" +
                                lt.toString() + "' and '" + rt.toString() + "'.");
                bin.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            }
            else
            {
                bin.inferredType = PhoenixType::makePrimitive(TypeKind::BOOL);
            }
            break;

        case BinaryOp::EQ:
        case BinaryOp::NEQ:
            if (lt.kind == TypeKind::NOTHING || rt.kind == TypeKind::NOTHING ||
                (!isAssignable(lt, rt) && !isAssignable(rt, lt)))
            {
                reportError(bin.line, bin.col,
                            "Cannot compare incompatible types '" + lt.toString() +
                                "' and '" + rt.toString() + "'.");
                bin.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            }
            else
            {
                bin.inferredType = PhoenixType::makePrimitive(TypeKind::BOOL);
            }
            break;

        case BinaryOp::AND:
        case BinaryOp::OR:
            if (lt.kind != TypeKind::BOOL || rt.kind != TypeKind::BOOL)
            {
                reportError(bin.line, bin.col,
                            "Logical operator ('AND'/'OR') requires 'Bool' operands, got '" +
                                lt.toString() + "' and '" + rt.toString() + "'.");
                bin.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            }
            else
            {
                bin.inferredType = PhoenixType::makePrimitive(TypeKind::BOOL);
            }
            break;
        }
    }

    void analyzeCallExpr(CallExpr &call)
    {
        auto *varCallee = dynamic_cast<VarExpr *>(call.callee.get());
        if (!varCallee)
        {
            reportError(call.line, call.col,
                        "Expected a routine identifier before '{...}' in call expression.");
            call.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            return;
        }

        Symbol *sym = symTable.resolve(varCallee->name);
        if (!sym)
        {
            reportError(call.line, call.col,
                        "Call to undeclared routine '" + varCallee->name + "'.");
            for (const auto &arg : call.args)
            {
                if (arg)
                    analyzeExpression(*arg);
            }
            call.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            return;
        }

        if (sym->kind != SymbolKind::ROUTINE)
        {
            reportError(call.line, call.col,
                        "Identifier '" + varCallee->name + "' is not a routine and cannot be called.");
            call.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            return;
        }

        varCallee->resolvedSymbol = sym;
        call.resolvedSymbol = sym;
        verifyArguments(varCallee->name, sym->paramTypes, call.args, call.line, call.col);

        if (sym->type.kind == TypeKind::NOTHING)
        {
            reportError(call.line, call.col,
                        "Routine '" + varCallee->name +
                            "' returns 'Nothing' and cannot be used inside an expression.");
            call.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            return;
        }

        call.inferredType = sym->type;
    }

    void analyzeIndexExpr(IndexExpr &idx)
    {
        analyzeExpression(*idx.target);
        analyzeExpression(*idx.index);

        const PhoenixType &targetType = idx.target->inferredType;
        const PhoenixType &indexType = idx.index->inferredType;

        if (indexType.kind != TypeKind::INTEGER && indexType.kind != TypeKind::ERROR)
        {
            reportError(idx.index->line, idx.index->col,
                        "List index must be 'Integer', got '" + indexType.toString() + "'.");
        }

        if (targetType.kind == TypeKind::ERROR)
        {
            idx.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            return;
        }

        if (targetType.kind != TypeKind::LIST || !targetType.elementType)
        {
            reportError(idx.line, idx.col,
                        "Cannot index non-list expression of type '" + targetType.toString() + "'.");
            idx.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            return;
        }

        idx.inferredType = *targetType.elementType;
    }

    void analyzeListLiteral(ListLiteralExpr &listLit, const PhoenixType *expectedType)
    {
        if (listLit.elements.empty())
        {
            if (expectedType && expectedType->kind == TypeKind::LIST)
            {
                listLit.inferredType = *expectedType;
            }
            else
            {
                reportError(listLit.line, listLit.col,
                            "Cannot infer element type of empty list literal '[]' without type annotation.");
                listLit.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
            }
            return;
        }

        const PhoenixType *elemHint =
            (expectedType && expectedType->kind == TypeKind::LIST && expectedType->elementType)
                ? expectedType->elementType.get()
                : nullptr;

        analyzeExpression(*listLit.elements[0], elemHint);
        PhoenixType unifiedType = listLit.elements[0]->inferredType;

        for (size_t i = 1; i < listLit.elements.size(); ++i)
        {
            if (!listLit.elements[i])
                continue;

            analyzeExpression(*listLit.elements[i], elemHint);
            const PhoenixType &curType = listLit.elements[i]->inferredType;

            if (unifiedType.kind == TypeKind::ERROR || curType.kind == TypeKind::ERROR)
                continue;

            if (unifiedType.kind == TypeKind::INTEGER && curType.kind == TypeKind::FLOAT)
            {
                unifiedType = PhoenixType::makePrimitive(TypeKind::FLOAT);
            }
            else if (!isAssignable(unifiedType, curType))
            {
                reportError(listLit.elements[i]->line, listLit.elements[i]->col,
                            "List element type mismatch: expected '" + unifiedType.toString() +
                                "', got '" + curType.toString() + "'.");
            }
        }

        listLit.inferredType = PhoenixType::makeList(unifiedType);
    }

    void analyzeInputExpr(InputExpr &inpExpr, const PhoenixType *expectedType)
    {
        if (expectedType)
        {
            if (expectedType->kind == TypeKind::INTEGER ||
                expectedType->kind == TypeKind::FLOAT ||
                expectedType->kind == TypeKind::BOOL ||
                expectedType->kind == TypeKind::STRING)
            {
                inpExpr.inferredType = *expectedType;
                return;
            }

            if (expectedType->kind != TypeKind::ERROR)
            {
                reportError(inpExpr.line, inpExpr.col,
                            "Cannot read 'Input{}' directly into type '" +
                                expectedType->toString() + "'.");
                inpExpr.inferredType = PhoenixType::makePrimitive(TypeKind::ERROR);
                return;
            }
        }

        // Default to String when used in an unannotated context such as Show{Input{}}~
        inpExpr.inferredType = PhoenixType::makePrimitive(TypeKind::STRING);
    }

public:
    int getErrorCount() const { return errorCount; }
    const std::vector<PhoenixDiagnostic> &getDiagnostics() const { return diagnostics; }

    const SymbolTable &getSymbolTable() const { return symTable; }
    SymbolTable &getSymbolTable() { return symTable; }

    bool analyze(ProgramNode &program, bool printSummary = true)
    {
        registerRoutines(program);

        for (const auto &routine : program.routines)
        {
            if (routine)
            {
                analyzeRoutine(*routine);
            }
        }

        if (printSummary)
        {
            std::cout << "\n--- Semantic Analysis Finished ---\n";
            if (errorCount == 0)
            {
                std::cout << "Status: Success! 0 Semantic Errors Found.\n";
            }
            else
            {
                std::cout << "Status: Failed! " << errorCount << " Semantic Error(s) Detected.\n";
            }
        }

        return errorCount == 0;
    }
};