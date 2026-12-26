// parser.h
#pragma once

#include <iostream>
#include <vector>
#include <string>
#include <initializer_list>
#include <memory>
#include <utility>
#include <stdexcept>
#include "../scanner/scanner.cpp"
#include "diagnostic.h"
#include "ast.h"

class PhoenixParser
{
private:
    struct ParseError
    {
    };
    std::vector<Token> tokens;
    size_t current = 0;
    int errorCount = 0;
    bool panicMode = false;
    std::vector<PhoenixDiagnostic> diagnostics;

    // Token Navigation Helpers
    bool isAtEnd() const
    {
        return peek().type == TokenType::END_OF_FILE;
    }

    Token peek() const
    {
        return tokens[current];
    }

    Token previous() const
    {
        return tokens[current - 1];
    }

    Token advance()
    {
        if (!isAtEnd())
            current++;
        return previous();
    }

    bool check(TokenType type) const
    {
        if (isAtEnd())
            return false;
        return peek().type == type;
    }

    bool match(TokenType type)
    {
        if (check(type))
        {
            advance();
            return true;
        }
        return false;
    }

    bool matchAny(std::initializer_list<TokenType> types)
    {
        for (TokenType type : types)
        {
            if (check(type))
            {
                advance();
                return true;
            }
        }
        return false;
    }

    // Tokens that reliably begin a statement or top-level routine
    bool isStatementSyncToken(TokenType type) const
    {
        switch (type)
        {
        case TokenType::ROUTINE:
        case TokenType::CONST:
        case TokenType::LET:
        case TokenType::ID:
        case TokenType::CHECK:
        case TokenType::WHILELOOP:
        case TokenType::FORLOOP:
        case TokenType::MULTICASE:
        case TokenType::SHOW:
        case TokenType::INPUT:
        case TokenType::RETURN:
        case TokenType::HALT:
        case TokenType::SKIP:
            return true;
        default:
            return false;
        }
    }

    // Tokens that can legally appear immediately after a block's closing ')'
    bool isBlockEndFollower(TokenType type) const
    {
        switch (type)
        {
        case TokenType::END_OF_FILE:
        case TokenType::ROUTINE:
        case TokenType::CHECKIF:
        case TokenType::OTHERWISE:
        case TokenType::WHEN:
        case TokenType::DEFAULT:
            return true;
        default:
            return isStatementSyncToken(type);
        }
    }

    // Checks whether tokens starting at `pos` match a routine signature: ID "{" ... "}" "->"
    bool hasRoutineSignatureAt(size_t pos) const
    {
        if (pos + 3 >= tokens.size())
            return false;
        if (tokens[pos].type != TokenType::ID || tokens[pos + 1].type != TokenType::LBRACE)
            return false;

        int depth = 0;
        for (size_t i = pos + 1; i < tokens.size(); i++)
        {
            if (tokens[i].type == TokenType::LBRACE)
            {
                depth++;
            }
            else if (tokens[i].type == TokenType::RBRACE)
            {
                depth--;
                if (depth == 0)
                {
                    return (i + 1 < tokens.size() && tokens[i + 1].type == TokenType::ARROW);
                }
            }
            else if (tokens[i].type == TokenType::TILDE || tokens[i].type == TokenType::END_OF_FILE)
            {
                return false;
            }
        }
        return false;
    }

    // True when positioned at the start of a new routine (even if 'Routine' was misspelled/omitted)
    bool isRoutineBoundary() const
    {
        if (check(TokenType::ROUTINE))
            return true;
        if (hasRoutineSignatureAt(current))
            return true;
        if (current + 1 < tokens.size() && hasRoutineSignatureAt(current + 1))
            return true;
        return false;
    }

    // Logs a syntax error without throwing (used for soft/in-place recovery)
    void reportErrorAt(const Token &token, const std::string &message)
    {
        if (panicMode)
            return;
        panicMode = true;
        errorCount++;

        std::string messageWithContext;
        if (token.type == TokenType::END_OF_FILE)
        {
            messageWithContext = "at end of file: ";
        }
        else
        {
            messageWithContext = "at '" + token.lexeme + "': ";
        }
        diagnostics.push_back({DiagnosticStage::SYNTAX, token.line, token.col,
                               messageWithContext + message});
    }

    void reportError(const std::string &message)
    {
        reportErrorAt(peek(), message);
    }

    // Logs a syntax error and unwinds to the nearest recovery handler
    void errorAtCurrent(const std::string &message)
    {
        reportError(message);
        throw ParseError();
    }

    Token consume(TokenType type, const std::string &message)
    {
        if (check(type))
            return advance();

        // Soft recovery: if '~' is omitted right before the next statement, clause, or block end
        if (type == TokenType::TILDE &&
            (isBlockEndFollower(peek().type) || check(TokenType::RPAREN) || isRoutineBoundary()))
        {
            reportError(message);
            panicMode = false;
            return peek();
        }

        errorAtCurrent(message);
        return peek();
    }

    // Statement-level panic-mode recovery with delimiter-depth awareness
    void synchronize()
    {
        panicMode = false;
        int parenDepth = 0;
        int braceDepth = 0;
        int bracketDepth = 0;

        while (!isAtEnd())
        {
            TokenType t = peek().type;

            if (parenDepth == 0 && braceDepth == 0 && bracketDepth == 0)
            {
                if (t == TokenType::RPAREN)
                {
                    TokenType nextType = (current + 1 < tokens.size())
                                             ? tokens[current + 1].type
                                             : TokenType::END_OF_FILE;
                    if (isBlockEndFollower(nextType) || (current + 1 < tokens.size() && hasRoutineSignatureAt(current + 1)))
                    {
                        return;
                    }
                }

                if (isBlockEndFollower(t) || isRoutineBoundary())
                {
                    return;
                }

                if (t == TokenType::TILDE)
                {
                    advance();
                    return;
                }
            }

            if (t == TokenType::LPAREN)
                parenDepth++;
            else if (t == TokenType::RPAREN && parenDepth > 0)
                parenDepth--;
            else if (t == TokenType::LBRACE)
                braceDepth++;
            else if (t == TokenType::RBRACE && braceDepth > 0)
                braceDepth--;
            else if (t == TokenType::LBRACKET)
                bracketDepth++;
            else if (t == TokenType::RBRACKET && bracketDepth > 0)
                bracketDepth--;

            advance();
        }
    }

    // Guard-level recovery for control constructs followed by a '(' block
    void recoverToClosingBrace()
    {
        panicMode = false;
        int braceDepth = 0;

        while (!isAtEnd())
        {
            TokenType t = peek().type;

            if (braceDepth == 0)
            {
                if (t == TokenType::RBRACE)
                {
                    advance();
                    return;
                }
                if (t == TokenType::LPAREN || isRoutineBoundary())
                {
                    return;
                }
            }

            if (t == TokenType::LBRACE)
                braceDepth++;
            else if (t == TokenType::RBRACE && braceDepth > 0)
                braceDepth--;

            advance();
        }
    }

    // Statement-level brace recovery for Show{...}~ and Input{...}~
    void recoverBuiltinStmt()
    {
        panicMode = false;
        int braceDepth = 0;

        while (!isAtEnd())
        {
            TokenType t = peek().type;

            if (braceDepth == 0)
            {
                if (t == TokenType::RBRACE)
                {
                    advance();
                    return;
                }
                if (t == TokenType::TILDE)
                {
                    advance();
                    return;
                }
                if (t == TokenType::RPAREN || isBlockEndFollower(t) || isRoutineBoundary())
                {
                    return;
                }
            }

            if (t == TokenType::LBRACE)
                braceDepth++;
            else if (t == TokenType::RBRACE && braceDepth > 0)
                braceDepth--;

            advance();
        }
    }

    // Top-level recovery: aligns with the next routine header
    void synchronizeTopLevel()
    {
        panicMode = false;
        while (!isAtEnd())
        {
            if (isRoutineBoundary())
                return;
            advance();
        }
    }

    // Helper to strip surrounding double quotes from STRING_LITERAL lexemes
    static std::string unquoteString(const std::string &lexeme)
    {
        if (lexeme.size() >= 2 && lexeme.front() == '"' && lexeme.back() == '"')
        {
            return lexeme.substr(1, lexeme.size() - 2);
        }
        return lexeme;
    }

public:
    PhoenixParser(const std::vector<Token> &tokenList) : tokens(tokenList) {}

    int getErrorCount() const { return errorCount; }
    const std::vector<PhoenixDiagnostic> &getDiagnostics() const { return diagnostics; }

    // ==================================================================
    // (1) Program and Routine Parsing

    // Program = { RoutineDef } EOF;
    std::unique_ptr<ProgramNode> parseProgram(bool printSummary = true)
    {
        std::vector<std::unique_ptr<RoutineDeclNode>> routines;

        while (!isAtEnd())
        {
            size_t startPos = current;
            try
            {
                if (check(TokenType::ROUTINE))
                {
                    auto routine = parseRoutineDef(true);
                    if (routine)
                        routines.push_back(std::move(routine));
                }
                else if (hasRoutineSignatureAt(current))
                {
                    reportError("Expected 'Routine' keyword before routine identifier.");
                    panicMode = false;
                    auto routine = parseRoutineDef(false);
                    if (routine)
                        routines.push_back(std::move(routine));
                }
                else if (current + 1 < tokens.size() && hasRoutineSignatureAt(current + 1))
                {
                    reportError("Expected 'Routine' definition at top level.");
                    panicMode = false;
                    advance(); // Discard the misspelled keyword
                    auto routine = parseRoutineDef(false);
                    if (routine)
                        routines.push_back(std::move(routine));
                }
                else
                {
                    errorAtCurrent("Expected 'Routine' definition at top level.");
                }
            }
            catch (const ParseError &)
            {
                synchronizeTopLevel();
            }

            // Guarantee forward progress at top level
            if (current == startPos && !isAtEnd())
            {
                advance();
            }
        }

        if (printSummary)
        {
            std::cout << "\n--- Parsing Finished ---\n";
            if (errorCount == 0)
            {
                std::cout << "Status: Success! 0 Syntax Errors Found.\n";
            }
            else
            {
                std::cout << "Status: Failed! " << errorCount << " Syntax Error(s) Detected.\n";
            }
        }

        return std::make_unique<ProgramNode>(std::move(routines));
    }

    // RoutineDef = "Routine" ID "{" [ ParamList ] "}" "->" ReturnType Block.
    std::unique_ptr<RoutineDeclNode> parseRoutineDef(bool hasRoutineKeyword = true)
    {
        Token startTok = peek();
        std::string routineName = "<invalid_routine>";
        std::vector<ParamNode> params;
        PhoenixType returnType = PhoenixType::makePrimitive(TypeKind::ERROR);

        try
        {
            if (hasRoutineKeyword)
            {
                startTok = consume(TokenType::ROUTINE, "Expected keyword 'Routine'.");
            }

            if (check(TokenType::ID))
            {
                Token idTok = advance();
                routineName = idTok.lexeme;
                if (!hasRoutineKeyword)
                {
                    startTok = idTok;
                }
            }
            else
            {
                reportError("Expected routine name (Identifier starting with '_').");
                panicMode = false;
                if (!isAtEnd() && !check(TokenType::LBRACE) && !check(TokenType::ARROW) &&
                    !check(TokenType::LPAREN) && !isRoutineBoundary())
                {
                    advance();
                }
            }

            consume(TokenType::LBRACE, "Expected '{' before routine parameter list.");
            if (!check(TokenType::RBRACE))
            {
                params = parseParamList();
            }
            consume(TokenType::RBRACE, "Expected '}' after routine parameter list.");

            consume(TokenType::ARROW, "Expected '->' after routine parameters.");
            returnType = parseType();
        }
        catch (const ParseError &)
        {
            panicMode = false;
            while (!isAtEnd() && !check(TokenType::LPAREN) && !check(TokenType::RPAREN) && !isRoutineBoundary())
            {
                advance();
            }
        }

        auto body = parseBlock();
        return std::make_unique<RoutineDeclNode>(
            std::move(routineName),
            std::move(params),
            std::move(returnType),
            std::move(body),
            startTok.line,
            startTok.col);
    }

    // ParamList = Param { "," Param } .
    std::vector<ParamNode> parseParamList()
    {
        std::vector<ParamNode> params;
        params.push_back(parseParam());
        while (match(TokenType::COMMA))
        {
            params.push_back(parseParam());
        }
        return params;
    }

    // Param = ID ":" Type ;
    ParamNode parseParam()
    {
        Token idTok = consume(TokenType::ID, "Expected parameter identifier starting with '_'.");
        consume(TokenType::COLON, "Expected ':' after parameter name.");
        PhoenixType type = parseType();
        return ParamNode{idTok.lexeme, std::move(type), idTok.line, idTok.col};
    }

    // Type = PrimitiveType | ListType .
    PhoenixType parseType()
    {
        if (match(TokenType::INTEGER))
            return PhoenixType::makePrimitive(TypeKind::INTEGER);
        if (match(TokenType::FLOAT))
            return PhoenixType::makePrimitive(TypeKind::FLOAT);
        if (match(TokenType::BOOL))
            return PhoenixType::makePrimitive(TypeKind::BOOL);
        if (match(TokenType::STRING_TYPE))
            return PhoenixType::makePrimitive(TypeKind::STRING);
        if (match(TokenType::NOTHING))
            return PhoenixType::makePrimitive(TypeKind::NOTHING);

        if (match(TokenType::LIST))
        {
            consume(TokenType::LBRACKET, "Expected '[' after 'List'.");
            PhoenixType inner = parseType();
            consume(TokenType::RBRACKET, "Expected ']' after list inner type.");
            return PhoenixType::makeList(inner);
        }

        errorAtCurrent("Expected valid type ('Integer', 'Float', 'Bool', 'String', 'Nothing', or 'List[...]').");
        return PhoenixType::makePrimitive(TypeKind::ERROR);
    }

    // Block = "(" { Statement } ")" .
    std::unique_ptr<BlockStmt> parseBlock()
    {
        Token openTok = peek();
        if (check(TokenType::LPAREN))
        {
            openTok = advance();
        }
        else
        {
            reportError("Expected '(' to begin execution block.");
            panicMode = false;
        }

        std::vector<std::unique_ptr<StmtNode>> stmts;
        while (!check(TokenType::RPAREN) && !isRoutineBoundary() && !isAtEnd())
        {
            if (check(TokenType::CHECKIF) || check(TokenType::OTHERWISE) ||
                check(TokenType::WHEN) || check(TokenType::DEFAULT))
            {
                break;
            }
            auto stmt = parseStatement();
            if (stmt)
            {
                stmts.push_back(std::move(stmt));
            }
        }

        if (check(TokenType::RPAREN))
        {
            advance();
        }
        else
        {
            reportError("Expected ')' to terminate execution block.");
            panicMode = false;
        }

        return std::make_unique<BlockStmt>(std::move(stmts), openTok.line, openTok.col);
    }

    // ========================================================
    // (2) Statement Parsing

    std::unique_ptr<StmtNode> parseStatement()
    {
        try
        {
            switch (peek().type)
            {
            case TokenType::CONST:
                return parseConstDecl();
            case TokenType::LET:
                return parseLetDecl();
            case TokenType::ID:
                return parseVarOrAssignOrCall();
            case TokenType::CHECK:
                return parseCheckStmt();
            case TokenType::WHILELOOP:
                return parseWhileLoop();
            case TokenType::FORLOOP:
                return parseForLoop();
            case TokenType::MULTICASE:
                return parseMulticaseStmt();
            case TokenType::SHOW:
            case TokenType::INPUT:
                return parseBuiltinStmt();
            case TokenType::RETURN:
            case TokenType::HALT:
            case TokenType::SKIP:
                return parseJumpStmt();
            default:
                errorAtCurrent("Expected statement start token.");
                return nullptr;
            }
        }
        catch (const ParseError &)
        {
            synchronize();
            return nullptr;
        }
    }

    // ConstDeclStmt = "Const" ID ":" Type "=" Expression "~".
    std::unique_ptr<VarDeclStmt> parseConstDecl()
    {
        Token kwTok = consume(TokenType::CONST, "Expected 'Const'.");
        Token idTok = consume(TokenType::ID, "Expected identifier in Const declaration.");
        consume(TokenType::COLON, "Expected ':' after Const identifier.");
        PhoenixType type = parseType();
        consume(TokenType::ASSIGN, "Expected '=' in Const declaration.");
        auto init = parseExpression();
        consume(TokenType::TILDE, "Expected '~' to terminate Const declaration.");

        return std::make_unique<VarDeclStmt>(
            idTok.lexeme, std::move(type), std::move(init), true, kwTok.line, kwTok.col);
    }

    // LetDeclStmt = "Let" ID ":" Type [ "=" Expression ] "~" .
    std::unique_ptr<VarDeclStmt> parseLetDecl()
    {
        Token kwTok = consume(TokenType::LET, "Expected 'Let'.");
        Token idTok = consume(TokenType::ID, "Expected identifier in Let declaration.");
        consume(TokenType::COLON, "Expected ':' after Let identifier.");
        PhoenixType type = parseType();

        std::unique_ptr<ExprNode> init = nullptr;
        if (match(TokenType::ASSIGN))
        {
            init = parseExpression();
        }
        consume(TokenType::TILDE, "Expected '~' to terminate Let declaration.");

        return std::make_unique<VarDeclStmt>(
            idTok.lexeme, std::move(type), std::move(init), false, kwTok.line, kwTok.col);
    }

    // VarOrAssignOrCallStmt = ID ( VarDeclTail | AssignOrCallTail ) "~" .
    std::unique_ptr<StmtNode> parseVarOrAssignOrCall()
    {
        Token idTok = consume(TokenType::ID, "Expected identifier.");

        if (match(TokenType::COLON))
        {
            PhoenixType type = parseType();
            std::unique_ptr<ExprNode> init = nullptr;
            if (match(TokenType::ASSIGN))
            {
                init = parseExpression();
            }
            consume(TokenType::TILDE, "Expected '~' to terminate statement.");
            return std::make_unique<VarDeclStmt>(
                idTok.lexeme, std::move(type), std::move(init), false, idTok.line, idTok.col);
        }

        if (check(TokenType::LBRACKET) || check(TokenType::ASSIGN))
        {
            auto tail = parseAssignTailNoTilde();
            consume(TokenType::TILDE, "Expected '~' to terminate statement.");
            return std::make_unique<AssignStmt>(
                idTok.lexeme, std::move(tail.first), std::move(tail.second), idTok.line, idTok.col);
        }

        if (match(TokenType::LBRACE))
        {
            std::vector<std::unique_ptr<ExprNode>> args;
            if (!check(TokenType::RBRACE))
            {
                args = parseArgList();
            }
            consume(TokenType::RBRACE, "Expected '}' after routine arguments.");
            consume(TokenType::TILDE, "Expected '~' to terminate statement.");
            return std::make_unique<CallStmt>(
                idTok.lexeme, std::move(args), idTok.line, idTok.col);
        }

        errorAtCurrent("Expected ':', '=', '[', or '{' after identifier.");
        return nullptr;
    }

    // ArgList = Expression { "," Expression } .
    std::vector<std::unique_ptr<ExprNode>> parseArgList()
    {
        std::vector<std::unique_ptr<ExprNode>> args;
        args.push_back(parseExpression());
        while (match(TokenType::COMMA))
        {
            args.push_back(parseExpression());
        }
        return args;
    }

    // CheckStmt = "Check" "{" Expression "}" Block { CheckIfClause } [ OtherwiseClause ] ;
    std::unique_ptr<CheckStmt> parseCheckStmt()
    {
        Token checkTok = consume(TokenType::CHECK, "Expected 'Check'.");
        consume(TokenType::LBRACE, "Expected '{' before Check condition.");

        std::unique_ptr<ExprNode> firstCond = nullptr;
        try
        {
            firstCond = parseExpression();
            consume(TokenType::RBRACE, "Expected '}' after Check condition.");
        }
        catch (const ParseError &)
        {
            recoverToClosingBrace();
        }
        auto firstBlock = parseBlock();

        std::vector<CheckBranch> branches;
        branches.push_back(CheckBranch{
            std::move(firstCond), std::move(firstBlock), checkTok.line, checkTok.col});

        while (match(TokenType::CHECKIF))
        {
            Token elifTok = previous();
            consume(TokenType::LBRACE, "Expected '{' before CheckIf condition.");
            std::unique_ptr<ExprNode> elifCond = nullptr;
            try
            {
                elifCond = parseExpression();
                consume(TokenType::RBRACE, "Expected '}' after CheckIf condition.");
            }
            catch (const ParseError &)
            {
                recoverToClosingBrace();
            }
            auto elifBlock = parseBlock();
            branches.push_back(CheckBranch{
                std::move(elifCond), std::move(elifBlock), elifTok.line, elifTok.col});
        }

        std::unique_ptr<BlockStmt> otherwiseBlock = nullptr;
        if (match(TokenType::OTHERWISE))
        {
            otherwiseBlock = parseBlock();
        }

        return std::make_unique<CheckStmt>(
            std::move(branches), std::move(otherwiseBlock), checkTok.line, checkTok.col);
    }

    // WhileLoopStmt = "WhileLoop" "{" Expression "}" Block.
    std::unique_ptr<WhileStmt> parseWhileLoop()
    {
        Token whileTok = consume(TokenType::WHILELOOP, "Expected 'WhileLoop'.");
        consume(TokenType::LBRACE, "Expected '{' before WhileLoop condition.");

        std::unique_ptr<ExprNode> cond = nullptr;
        try
        {
            cond = parseExpression();
            consume(TokenType::RBRACE, "Expected '}' after WhileLoop condition.");
        }
        catch (const ParseError &)
        {
            recoverToClosingBrace();
        }

        auto body = parseBlock();
        return std::make_unique<WhileStmt>(
            std::move(cond), std::move(body), whileTok.line, whileTok.col);
    }

    // ForLoopStmt = "ForLoop" "{" ForInit "~" Expression "~" ForUpdate "}" Block.
    std::unique_ptr<ForStmt> parseForLoop()
    {
        Token forTok = consume(TokenType::FORLOOP, "Expected 'ForLoop'.");
        consume(TokenType::LBRACE, "Expected '{' before ForLoop guard.");

        std::unique_ptr<StmtNode> init = nullptr;
        std::unique_ptr<ExprNode> cond = nullptr;
        std::unique_ptr<AssignStmt> update = nullptr;

        try
        {
            init = parseForInit();
            consume(TokenType::TILDE, "Expected '~' after ForLoop initialization.");

            cond = parseExpression();
            consume(TokenType::TILDE, "Expected '~' after ForLoop condition.");

            update = parseForUpdate();
            consume(TokenType::RBRACE, "Expected '}' after ForLoop guard.");
        }
        catch (const ParseError &)
        {
            recoverToClosingBrace();
        }

        auto body = parseBlock();
        return std::make_unique<ForStmt>(
            std::move(init), std::move(cond), std::move(update), std::move(body), forTok.line, forTok.col);
    }

    // ForInit = "Let" ID ":" Type [ "=" Expression ] | ID ( VarDeclTail | AssignTailNoTilde ).
    std::unique_ptr<StmtNode> parseForInit()
    {
        if (check(TokenType::LET))
        {
            Token letTok = consume(TokenType::LET, "Expected 'Let'.");
            Token idTok = consume(TokenType::ID, "Expected identifier.");
            consume(TokenType::COLON, "Expected ':'.");
            PhoenixType type = parseType();

            std::unique_ptr<ExprNode> init = nullptr;
            if (match(TokenType::ASSIGN))
            {
                init = parseExpression();
            }
            return std::make_unique<VarDeclStmt>(
                idTok.lexeme, std::move(type), std::move(init), false, letTok.line, letTok.col);
        }

        if (check(TokenType::ID))
        {
            Token idTok = consume(TokenType::ID, "Expected identifier.");
            if (match(TokenType::COLON))
            {
                PhoenixType type = parseType();
                std::unique_ptr<ExprNode> init = nullptr;
                if (match(TokenType::ASSIGN))
                {
                    init = parseExpression();
                }
                return std::make_unique<VarDeclStmt>(
                    idTok.lexeme, std::move(type), std::move(init), false, idTok.line, idTok.col);
            }

            auto tail = parseAssignTailNoTilde();
            return std::make_unique<AssignStmt>(
                idTok.lexeme, std::move(tail.first), std::move(tail.second), idTok.line, idTok.col);
        }

        errorAtCurrent("Expected initialization in ForLoop.");
        return nullptr;
    }

    // ForUpdate = ID AssignTailNoTilde.
    std::unique_ptr<AssignStmt> parseForUpdate()
    {
        Token idTok = consume(TokenType::ID, "Expected identifier in ForLoop update.");
        auto tail = parseAssignTailNoTilde();
        return std::make_unique<AssignStmt>(
            idTok.lexeme, std::move(tail.first), std::move(tail.second), idTok.line, idTok.col);
    }

    // AssignTailNoTilde = { "[" Expression "]" } "=" Expression.
    std::pair<std::vector<std::unique_ptr<ExprNode>>, std::unique_ptr<ExprNode>> parseAssignTailNoTilde()
    {
        std::vector<std::unique_ptr<ExprNode>> indices;
        while (match(TokenType::LBRACKET))
        {
            indices.push_back(parseExpression());
            consume(TokenType::RBRACKET, "Expected ']' after array index.");
        }
        consume(TokenType::ASSIGN, "Expected '=' in assignment.");
        auto value = parseExpression();
        return {std::move(indices), std::move(value)};
    }

    // MulticaseStmt = "Multicase" "{" Expression "}" "(" { WhenClause } [ DefaultClause ] ")".
    std::unique_ptr<MulticaseStmt> parseMulticaseStmt()
    {
        Token mcTok = consume(TokenType::MULTICASE, "Expected 'Multicase'.");
        consume(TokenType::LBRACE, "Expected '{' before Multicase selector.");

        std::unique_ptr<ExprNode> selector = nullptr;
        try
        {
            selector = parseExpression();
            consume(TokenType::RBRACE, "Expected '}' after Multicase selector.");
        }
        catch (const ParseError &)
        {
            recoverToClosingBrace();
        }

        consume(TokenType::LPAREN, "Expected '(' to open Multicase body.");

        std::vector<WhenClause> cases;
        while (match(TokenType::WHEN))
        {
            Token whenTok = previous();
            try
            {
                auto lit = parseCaseLiteral();
                auto blk = parseBlock();
                cases.push_back(WhenClause{
                    std::move(lit), std::move(blk), whenTok.line, whenTok.col});
            }
            catch (const ParseError &)
            {
                panicMode = false;
                while (!isAtEnd() && !check(TokenType::WHEN) &&
                       !check(TokenType::DEFAULT) && !check(TokenType::RPAREN) &&
                       !isRoutineBoundary())
                {
                    advance();
                }
            }
        }

        std::unique_ptr<BlockStmt> defaultBlock = nullptr;
        if (match(TokenType::DEFAULT))
        {
            try
            {
                defaultBlock = parseBlock();
            }
            catch (const ParseError &)
            {
                panicMode = false;
                while (!isAtEnd() && !check(TokenType::RPAREN) && !isRoutineBoundary())
                {
                    advance();
                }
            }
        }

        consume(TokenType::RPAREN, "Expected ')' to close Multicase body.");
        return std::make_unique<MulticaseStmt>(
            std::move(selector), std::move(cases), std::move(defaultBlock), mcTok.line, mcTok.col);
    }

    // BuiltinStmt = ShowStmt | InputStmt.
    std::unique_ptr<StmtNode> parseBuiltinStmt()
    {
        if (match(TokenType::SHOW))
        {
            Token showTok = previous();
            consume(TokenType::LBRACE, "Expected '{' before Show expression.");
            try
            {
                auto expr = parseExpression();
                consume(TokenType::RBRACE, "Expected '}' after Show expression.");
                consume(TokenType::TILDE, "Expected '~' after Show statement.");
                return std::make_unique<ShowStmt>(std::move(expr), showTok.line, showTok.col);
            }
            catch (const ParseError &)
            {
                recoverBuiltinStmt();
                if (previous().type != TokenType::TILDE && check(TokenType::TILDE))
                {
                    advance();
                }
                return nullptr;
            }
        }

        if (match(TokenType::INPUT))
        {
            Token inputTok = previous();
            consume(TokenType::LBRACE, "Expected '{' before Input variable.");
            try
            {
                Token idTok = consume(TokenType::ID, "Expected identifier in Input.");
                std::vector<std::unique_ptr<ExprNode>> indices;
                while (match(TokenType::LBRACKET))
                {
                    indices.push_back(parseExpression());
                    consume(TokenType::RBRACKET, "Expected ']' after index expression in Input.");
                }
                consume(TokenType::RBRACE, "Expected '}' after Input variable.");
                consume(TokenType::TILDE, "Expected '~' after Input statement.");
                return std::make_unique<InputStmt>(
                    idTok.lexeme, std::move(indices), inputTok.line, inputTok.col);
            }
            catch (const ParseError &)
            {
                recoverBuiltinStmt();
                if (previous().type != TokenType::TILDE && check(TokenType::TILDE))
                {
                    advance();
                }
                return nullptr;
            }
        }

        return nullptr;
    }

    // JumpStmt = ReturnStmt | HaltStmt | SkipStmt ;
    std::unique_ptr<StmtNode> parseJumpStmt()
    {
        if (match(TokenType::RETURN))
        {
            Token retTok = previous();
            std::unique_ptr<ExprNode> val = nullptr;
            if (!check(TokenType::TILDE))
            {
                val = parseExpression();
            }
            consume(TokenType::TILDE, "Expected '~' after Return statement.");
            return std::make_unique<ReturnStmt>(std::move(val), retTok.line, retTok.col);
        }

        if (match(TokenType::HALT))
        {
            Token haltTok = previous();
            consume(TokenType::TILDE, "Expected '~' after Halt statement.");
            return std::make_unique<HaltStmt>(haltTok.line, haltTok.col);
        }

        if (match(TokenType::SKIP))
        {
            Token skipTok = previous();
            consume(TokenType::TILDE, "Expected '~' after Skip statement.");
            return std::make_unique<SkipStmt>(skipTok.line, skipTok.col);
        }

        return nullptr;
    }

    // ===========================================
    // (3) Expression Rules

    // Expression = LogicalOrExpr.
    std::unique_ptr<ExprNode> parseExpression()
    {
        return parseLogicalOr();
    }

    // LogicalOrExpr = LogicalAndExpr { "OR" LogicalAndExpr }.
    std::unique_ptr<ExprNode> parseLogicalOr()
    {
        auto expr = parseLogicalAnd();
        while (match(TokenType::OR))
        {
            Token opTok = previous();
            auto right = parseLogicalAnd();
            expr = std::make_unique<BinaryExpr>(
                std::move(expr), BinaryOp::OR, std::move(right), opTok.line, opTok.col);
        }
        return expr;
    }

    // LogicalAndExpr = EqualityExpr { "AND" EqualityExpr }.
    std::unique_ptr<ExprNode> parseLogicalAnd()
    {
        auto expr = parseEquality();
        while (match(TokenType::AND))
        {
            Token opTok = previous();
            auto right = parseEquality();
            expr = std::make_unique<BinaryExpr>(
                std::move(expr), BinaryOp::AND, std::move(right), opTok.line, opTok.col);
        }
        return expr;
    }

    // EqualityExpr = RelationalExpr { ( "==" | "!=" ) RelationalExpr }.
    std::unique_ptr<ExprNode> parseEquality()
    {
        auto expr = parseRelational();
        while (matchAny({TokenType::EQ_EQ, TokenType::NEQ}))
        {
            Token opTok = previous();
            BinaryOp op = (opTok.type == TokenType::EQ_EQ) ? BinaryOp::EQ : BinaryOp::NEQ;
            auto right = parseRelational();
            expr = std::make_unique<BinaryExpr>(
                std::move(expr), op, std::move(right), opTok.line, opTok.col);
        }
        return expr;
    }

    // RelationalExpr = AdditiveExpr { ( "<" | "<=" | ">" | ">=" ) AdditiveExpr }.
    std::unique_ptr<ExprNode> parseRelational()
    {
        auto expr = parseAdditive();
        while (matchAny({TokenType::LT, TokenType::LTE, TokenType::GT, TokenType::GTE}))
        {
            Token opTok = previous();
            BinaryOp op = BinaryOp::LT;
            if (opTok.type == TokenType::LTE)
                op = BinaryOp::LTE;
            else if (opTok.type == TokenType::GT)
                op = BinaryOp::GT;
            else if (opTok.type == TokenType::GTE)
                op = BinaryOp::GTE;

            auto right = parseAdditive();
            expr = std::make_unique<BinaryExpr>(
                std::move(expr), op, std::move(right), opTok.line, opTok.col);
        }
        return expr;
    }

    // AdditiveExpr = MultiplicativeExpr { ( "+" | "-" ) MultiplicativeExpr }.
    std::unique_ptr<ExprNode> parseAdditive()
    {
        auto expr = parseMultiplicative();
        while (matchAny({TokenType::PLUS, TokenType::MINUS}))
        {
            Token opTok = previous();
            BinaryOp op = (opTok.type == TokenType::PLUS) ? BinaryOp::ADD : BinaryOp::SUB;
            auto right = parseMultiplicative();
            expr = std::make_unique<BinaryExpr>(
                std::move(expr), op, std::move(right), opTok.line, opTok.col);
        }
        return expr;
    }

    // MultiplicativeExpr = UnaryExpr { ( "*" | "/" ) UnaryExpr }.
    std::unique_ptr<ExprNode> parseMultiplicative()
    {
        auto expr = parseUnary();
        while (matchAny({TokenType::MUL, TokenType::DIV}))
        {
            Token opTok = previous();
            BinaryOp op = (opTok.type == TokenType::MUL) ? BinaryOp::MUL : BinaryOp::DIV;
            auto right = parseUnary();
            expr = std::make_unique<BinaryExpr>(
                std::move(expr), op, std::move(right), opTok.line, opTok.col);
        }
        return expr;
    }

    // UnaryExpr = ( "-" | "!" ) UnaryExpr | PrimaryExpr ;
    std::unique_ptr<ExprNode> parseUnary()
    {
        if (matchAny({TokenType::MINUS, TokenType::NOT}))
        {
            Token opTok = previous();
            UnaryOp op = (opTok.type == TokenType::MINUS) ? UnaryOp::NEGATE : UnaryOp::NOT;
            auto right = parseUnary();
            return std::make_unique<UnaryExpr>(op, std::move(right), opTok.line, opTok.col);
        }
        return parsePrimary();
    }

    // PrimaryExpr = PostfixExpr.
    std::unique_ptr<ExprNode> parsePrimary()
    {
        return parsePostfix();
    }

    // PostfixExpr = Atom { PostfixSuffix } ;
    // PostfixSuffix = "[" Expression "]" | "{" [ ArgList ] "}" ;
    std::unique_ptr<ExprNode> parsePostfix()
    {
        auto expr = parseAtom();

        while (true)
        {
            if (match(TokenType::LBRACKET))
            {
                Token lbrack = previous();
                auto index = parseExpression();
                consume(TokenType::RBRACKET, "Expected ']' after array index.");
                expr = std::make_unique<IndexExpr>(
                    std::move(expr), std::move(index), lbrack.line, lbrack.col);
            }
            else if (match(TokenType::LBRACE))
            {
                Token lbrace = previous();
                std::vector<std::unique_ptr<ExprNode>> args;
                if (!check(TokenType::RBRACE))
                {
                    args = parseArgList();
                }
                consume(TokenType::RBRACE, "Expected '}' after routine call arguments.");
                expr = std::make_unique<CallExpr>(
                    std::move(expr), std::move(args), lbrace.line, lbrace.col);
            }
            else
            {
                break;
            }
        }

        return expr;
    }

    // Atom = Literal | ID | InputExpr | ListLiteral | "(" Expression ")" ;
    std::unique_ptr<ExprNode> parseAtom()
    {
        if (check(TokenType::LEX_ERROR))
        {
            errorAtCurrent("Invalid or unrecognized token '" + peek().lexeme + "' in expression.");
        }

        if (match(TokenType::INT_LITERAL))
        {
            Token tok = previous();
            long long val = 0;
            try
            {
                val = std::stoll(tok.lexeme);
            }
            catch (const std::out_of_range &)
            {
                reportErrorAt(tok, "Integer literal out of 64-bit range.");
                panicMode = false;
            }
            return LiteralExpr::makeInt(val, tok.line, tok.col);
        }

        if (match(TokenType::FLOAT_LITERAL))
        {
            Token tok = previous();
            double val = 0.0;
            try
            {
                val = std::stod(tok.lexeme);
            }
            catch (const std::out_of_range &)
            {
                reportErrorAt(tok, "Float literal out of range.");
                panicMode = false;
            }
            return LiteralExpr::makeFloat(val, tok.line, tok.col);
        }

        if (match(TokenType::STRING_LITERAL))
        {
            Token tok = previous();
            return LiteralExpr::makeString(unquoteString(tok.lexeme), tok.line, tok.col);
        }

        if (match(TokenType::TRUE_KW))
        {
            Token tok = previous();
            return LiteralExpr::makeBool(true, tok.line, tok.col);
        }

        if (match(TokenType::FALSE_KW))
        {
            Token tok = previous();
            return LiteralExpr::makeBool(false, tok.line, tok.col);
        }

        if (match(TokenType::ID))
        {
            Token tok = previous();
            return std::make_unique<VarExpr>(tok.lexeme, tok.line, tok.col);
        }

        if (match(TokenType::INPUT))
        {
            Token tok = previous();
            consume(TokenType::LBRACE, "Expected '{' after 'Input' in expression.");
            consume(TokenType::RBRACE, "Expected '}' after 'Input{' (expression Input takes no arguments).");
            return std::make_unique<InputExpr>(tok.line, tok.col);
        }

        if (match(TokenType::LBRACKET))
        {
            Token lbrack = previous();
            std::vector<std::unique_ptr<ExprNode>> elements;
            if (!check(TokenType::RBRACKET))
            {
                elements.push_back(parseExpression());
                while (match(TokenType::COMMA))
                {
                    elements.push_back(parseExpression());
                }
            }
            consume(TokenType::RBRACKET, "Expected ']' at end of list literal.");
            return std::make_unique<ListLiteralExpr>(std::move(elements), lbrack.line, lbrack.col);
        }

        if (match(TokenType::LPAREN))
        {
            auto inner = parseExpression();
            consume(TokenType::RPAREN, "Expected ')' after parenthesized expression.");
            return inner;
        }

        errorAtCurrent("Expected expression (literal, identifier, list '[...]', or parenthesized '('...').");
        return nullptr;
    }

    // CaseLiteral = [ "-" ] ( INT_LITERAL | FLOAT_LITERAL )
    //             | STRING_LITERAL
    //             | "True"
    //             | "False" ;
    std::unique_ptr<ExprNode> parseCaseLiteral()
    {
        if (match(TokenType::MINUS))
        {
            Token minusTok = previous();
            if (match(TokenType::INT_LITERAL))
            {
                Token numTok = previous();
                long long value = 0;
                try
                {
                    value = std::stoll(numTok.lexeme);
                }
                catch (const std::out_of_range &)
                {
                    reportErrorAt(numTok, "Integer literal out of 64-bit range.");
                    panicMode = false;
                }
                auto lit = LiteralExpr::makeInt(value, numTok.line, numTok.col);
                return std::make_unique<UnaryExpr>(UnaryOp::NEGATE, std::move(lit), minusTok.line, minusTok.col);
            }
            if (match(TokenType::FLOAT_LITERAL))
            {
                Token numTok = previous();
                double value = 0.0;
                try
                {
                    value = std::stod(numTok.lexeme);
                }
                catch (const std::out_of_range &)
                {
                    reportErrorAt(numTok, "Float literal out of range.");
                    panicMode = false;
                }
                auto lit = LiteralExpr::makeFloat(value, numTok.line, numTok.col);
                return std::make_unique<UnaryExpr>(UnaryOp::NEGATE, std::move(lit), minusTok.line, minusTok.col);
            }
            errorAtCurrent("Expected integer or float literal after '-' in 'When' clause.");
            return nullptr;
        }

        if (match(TokenType::INT_LITERAL))
        {
            Token tok = previous();
            long long value = 0;
            try
            {
                value = std::stoll(tok.lexeme);
            }
            catch (const std::out_of_range &)
            {
                reportErrorAt(tok, "Integer literal out of 64-bit range.");
                panicMode = false;
            }
            return LiteralExpr::makeInt(value, tok.line, tok.col);
        }
        if (match(TokenType::FLOAT_LITERAL))
        {
            Token tok = previous();
            double value = 0.0;
            try
            {
                value = std::stod(tok.lexeme);
            }
            catch (const std::out_of_range &)
            {
                reportErrorAt(tok, "Float literal out of range.");
                panicMode = false;
            }
            return LiteralExpr::makeFloat(value, tok.line, tok.col);
        }
        if (match(TokenType::STRING_LITERAL))
        {
            Token tok = previous();
            return LiteralExpr::makeString(unquoteString(tok.lexeme), tok.line, tok.col);
        }
        if (match(TokenType::TRUE_KW))
        {
            Token tok = previous();
            return LiteralExpr::makeBool(true, tok.line, tok.col);
        }
        if (match(TokenType::FALSE_KW))
        {
            Token tok = previous();
            return LiteralExpr::makeBool(false, tok.line, tok.col);
        }

        errorAtCurrent("Expected constant literal (number, string, 'True', or 'False') in 'When' clause.");
        return nullptr;
    }
};
