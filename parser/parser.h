#include <iostream>
#include <vector>
#include <string>
#include <initializer_list>
#include "../scanner/scanner.cpp"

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
    // Distinguishes routine headers from routine call statements (which end with '~', not '->').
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
    void reportError(const std::string &message)
    {
        if (panicMode)
            return;
        panicMode = true;
        errorCount++;

        Token token = peek();
        std::cerr << "[Syntax Error] Line " << token.line << ", Col " << token.col;
        if (token.type == TokenType::END_OF_FILE)
        {
            std::cerr << " at end of file";
        }
        else
        {
            std::cerr << " at '" << token.lexeme << "'";
        }
        std::cerr << ": " << message << "\n";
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

        // Soft recovery: if '~' is omitted right before the next statement, clause, or block end,
        // report the missing '~' without discarding the upcoming valid token.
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
                    advance(); // Consume '~' so the parser lands on the next statement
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
                    advance(); // Consume closing '}' so caller can proceed to '('
                    return;
                }
                if (t == TokenType::LPAREN || isRoutineBoundary())
                {
                    return; // '}' was omitted; stop before the body or next routine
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
                    advance(); // Consume '}' so caller can check for '~'
                    return;
                }
                if (t == TokenType::TILDE)
                {
                    advance(); // Consume '~' and finish statement recovery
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

public:
    PhoenixParser(const std::vector<Token> &tokenList) : tokens(tokenList) {}

    int getErrorCount() const { return errorCount; }

    // ==================================================================
    // (1) Program and Routine Parsing

    // Program = { RoutineDef };
    void parseProgram()
    {
        while (!isAtEnd())
        {
            size_t startPos = current;
            try
            {
                if (check(TokenType::ROUTINE))
                {
                    parseRoutineDef(true);
                }
                else if (hasRoutineSignatureAt(current))
                {
                    // Omitted 'Routine' keyword (e.g., "_helper{} -> Nothing (...)")
                    reportError("Expected 'Routine' keyword before routine identifier.");
                    panicMode = false;
                    parseRoutineDef(false);
                }
                else if (current + 1 < tokens.size() && hasRoutineSignatureAt(current + 1))
                {
                    // Misspelled 'Routine' keyword (e.g., "Routines _helper{} -> Nothing (...)")
                    reportError("Expected 'Routine' definition at top level.");
                    panicMode = false;
                    advance(); // Discard the misspelled keyword
                    parseRoutineDef(false);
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

    // RoutineDef = "Routine" ID "{" [ ParamList ] "}" "->" ReturnType Block.
    void parseRoutineDef(bool hasRoutineKeyword = true)
    {
        try
        {
            if (hasRoutineKeyword)
            {
                consume(TokenType::ROUTINE, "Expected keyword 'Routine'.");
            }

            // soft recovery for invalid/ missing routine names
            if (check(TokenType::ID))
            {
                advance();
            }
            else
            {
                reportError("Expected routine name (Identifier starting with '_').");
                panicMode = false;
                if (!isAtEnd() && !check(TokenType::LBRACE) && !check(TokenType::ARROW) &&
                    !check(TokenType::LPAREN) && !isRoutineBoundary())
                {
                    advance(); // Discard invalid routine name token (e.g., 'main')
                }
            }

            consume(TokenType::LBRACE, "Expected '{' before routine parameter list.");
            if (!check(TokenType::RBRACE))
            {
                parseParamList();
            }
            consume(TokenType::RBRACE, "Expected '}' after routine parameter list.");

            consume(TokenType::ARROW, "Expected '->' after routine parameters.");
            parseType();
        }
        catch (const ParseError &)
        {
            panicMode = false;
            while (!isAtEnd() && !check(TokenType::LPAREN) && !check(TokenType::RPAREN) && !isRoutineBoundary())
            {
                advance();
            }
        }

        parseBlock();
    }

    // ParamList = Param { "," Param } .
    void parseParamList()
    {
        parseParam();
        while (match(TokenType::COMMA))
        {
            parseParam();
        }
    }

    // Param  = ID ":" Type ;
    void parseParam()
    {
        consume(TokenType::ID, "Expected parameter identifier starting with '_'.");
        consume(TokenType::COLON, "Expected ':' after parameter name.");
        parseType();
    }

    // Type  = PrimitiveType | ListType .
    void parseType()
    {
        if (check(TokenType::INTEGER) || check(TokenType::FLOAT) || check(TokenType::BOOL) ||
            check(TokenType::STRING_TYPE) || check(TokenType::NOTHING))
        {
            advance();
        }
        else if (match(TokenType::LIST))
        {
            consume(TokenType::LBRACKET, "Expected '[' after 'List'.");
            parseType();
            consume(TokenType::RBRACKET, "Expected ']' after list inner type.");
        }
        else
        {
            errorAtCurrent("Expected valid type ('Integer', 'Float', 'Bool', 'String', 'Nothing', or 'List[...]').");
        }
    }

    // Block = "(" { Statement } ")" .
    void parseBlock()
    {
        if (check(TokenType::LPAREN))
        {
            advance();
        }
        else
        {
            reportError("Expected '(' to begin execution block.");
            panicMode = false;
        }

        while (!check(TokenType::RPAREN) && !isRoutineBoundary() && !isAtEnd())
        {
            if (check(TokenType::CHECKIF) || check(TokenType::OTHERWISE) ||
                check(TokenType::WHEN) || check(TokenType::DEFAULT))
            {
                break;
            }
            parseStatement();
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
    }

    // ========================================================
    // (2) Statement Parsing

    void parseStatement()
    {
        try
        {
            switch (peek().type)
            {
            case TokenType::CONST:
                parseConstDecl();
                break;
            case TokenType::LET:
                parseLetDecl();
                break;
            case TokenType::ID:
                parseVarOrAssignOrCall();
                break;
            case TokenType::CHECK:
                parseCheckStmt();
                break;
            case TokenType::WHILELOOP:
                parseWhileLoop();
                break;
            case TokenType::FORLOOP:
                parseForLoop();
                break;
            case TokenType::MULTICASE:
                parseMulticaseStmt();
                break;
            case TokenType::SHOW:
            case TokenType::INPUT:
                parseBuiltinStmt();
                break;
            case TokenType::RETURN:
            case TokenType::HALT:
            case TokenType::SKIP:
                parseJumpStmt();
                break;
            default:
                errorAtCurrent("Expected statement start token.");
                break;
            }
        }
        catch (const ParseError &)
        {
            synchronize();
        }
    }

    // ConstDeclStmt = "Const" ID ":" Type "=" Expression "~".
    void parseConstDecl()
    {
        consume(TokenType::CONST, "Expected 'Const'.");
        consume(TokenType::ID, "Expected identifier in Const declaration.");
        consume(TokenType::COLON, "Expected ':' after Const identifier.");
        parseType();
        consume(TokenType::ASSIGN, "Expected '=' in Const declaration.");
        parseExpression();
        consume(TokenType::TILDE, "Expected '~' to terminate Const declaration.");
    }

    // LetDeclStmt = "Let" ID ":" Type [ "=" Expression ] "~" .
    void parseLetDecl()
    {
        consume(TokenType::LET, "Expected 'Let'.");
        consume(TokenType::ID, "Expected identifier in Let declaration.");
        consume(TokenType::COLON, "Expected ':' after Let identifier.");
        parseType();
        if (match(TokenType::ASSIGN))
        {
            parseExpression();
        }
        consume(TokenType::TILDE, "Expected '~' to terminate Let declaration.");
    }

    // VarOrAssignOrCallStmt = ID ( VarDeclTail | AssignOrCallTail ) "~" .
    void parseVarOrAssignOrCall()
    {
        consume(TokenType::ID, "Expected identifier.");

        if (match(TokenType::COLON))
        {
            parseType();
            if (match(TokenType::ASSIGN))
            {
                parseExpression();
            }
        }
        else if (check(TokenType::LBRACKET) || check(TokenType::ASSIGN))
        {
            parseAssignTailNoTilde();
        }
        else if (match(TokenType::LBRACE))
        {
            if (!check(TokenType::RBRACE))
            {
                parseArgList();
            }
            consume(TokenType::RBRACE, "Expected '}' after routine arguments.");
        }
        else
        {
            errorAtCurrent("Expected ':', '=', '[', or '{' after identifier.");
        }
        consume(TokenType::TILDE, "Expected '~' to terminate statement.");
    }

    // ArgList = Expression { "," Expression } .
    void parseArgList()
    {
        parseExpression();
        while (match(TokenType::COMMA))
        {
            parseExpression();
        }
    }

    // CheckStmt = "Check" "{" Expression "}" Block { CheckIfClause } [ OtherwiseClause ] ;
    void parseCheckStmt()
    {
        consume(TokenType::CHECK, "Expected 'Check'.");
        consume(TokenType::LBRACE, "Expected '{' before Check condition.");
        try
        {
            parseExpression();
            consume(TokenType::RBRACE, "Expected '}' after Check condition.");
        }
        catch (const ParseError &)
        {
            recoverToClosingBrace();
        }
        parseBlock();

        while (match(TokenType::CHECKIF))
        {
            consume(TokenType::LBRACE, "Expected '{' before CheckIf condition.");
            try
            {
                parseExpression();
                consume(TokenType::RBRACE, "Expected '}' after CheckIf condition.");
            }
            catch (const ParseError &)
            {
                recoverToClosingBrace();
            }
            parseBlock();
        }

        if (match(TokenType::OTHERWISE))
        {
            parseBlock();
        }
    }

    // WhileLoopStmt = "WhileLoop" "{" Expression "}" Block.
    void parseWhileLoop()
    {
        consume(TokenType::WHILELOOP, "Expected 'WhileLoop'.");
        consume(TokenType::LBRACE, "Expected '{' before WhileLoop condition.");
        try
        {
            parseExpression();
            consume(TokenType::RBRACE, "Expected '}' after WhileLoop condition.");
        }
        catch (const ParseError &)
        {
            recoverToClosingBrace();
        }
        parseBlock();
    }

    // ForLoopStmt = "ForLoop" "{" ForInit "~" Expression "~" ForUpdate "}" Block.
    void parseForLoop()
    {
        consume(TokenType::FORLOOP, "Expected 'ForLoop'.");
        consume(TokenType::LBRACE, "Expected '{' before ForLoop guard.");

        try
        {
            parseForInit();
            consume(TokenType::TILDE, "Expected '~' after ForLoop initialization.");

            parseExpression();
            consume(TokenType::TILDE, "Expected '~' after ForLoop condition.");

            parseForUpdate();
            consume(TokenType::RBRACE, "Expected '}' after ForLoop guard.");
        }
        catch (const ParseError &)
        {
            recoverToClosingBrace();
        }

        parseBlock();
    }

    // ForInit  = "Let" ID ":" Type [ "=" Expression ] | ID ( VarDeclTail | AssignTailNoTilde ).
    void parseForInit()
    {
        if (check(TokenType::LET))
        {
            consume(TokenType::LET, "Expected 'Let'.");
            consume(TokenType::ID, "Expected identifier.");
            consume(TokenType::COLON, "Expected ':'.");
            parseType();
            if (match(TokenType::ASSIGN))
            {
                parseExpression();
            }
        }
        else if (check(TokenType::ID))
        {
            consume(TokenType::ID, "Expected identifier.");
            if (match(TokenType::COLON))
            {
                parseType();
                if (match(TokenType::ASSIGN))
                {
                    parseExpression();
                }
            }
            else
            {
                parseAssignTailNoTilde();
            }
        }
        else
        {
            errorAtCurrent("Expected initialization in ForLoop.");
        }
    }

    // ForUpdate  = ID AssignTailNoTilde.
    void parseForUpdate()
    {
        consume(TokenType::ID, "Expected identifier in ForLoop update.");
        parseAssignTailNoTilde();
    }

    // AssignTailNoTilde   = { "[" Expression "]" } "=" Expression.
    void parseAssignTailNoTilde()
    {
        while (match(TokenType::LBRACKET))
        {
            parseExpression();
            consume(TokenType::RBRACKET, "Expected ']' after array index.");
        }
        consume(TokenType::ASSIGN, "Expected '=' in assignment.");
        parseExpression();
    }

    // MulticaseStmt = "Multicase" "{" Expression "}" "(" { WhenClause } [ DefaultClause ] ")".
    void parseMulticaseStmt()
    {
        consume(TokenType::MULTICASE, "Expected 'Multicase'.");
        consume(TokenType::LBRACE, "Expected '{' before Multicase selector.");
        try
        {
            parseExpression();
            consume(TokenType::RBRACE, "Expected '}' after Multicase selector.");
        }
        catch (const ParseError &)
        {
            recoverToClosingBrace();
        }

        consume(TokenType::LPAREN, "Expected '(' to open Multicase body.");

        while (match(TokenType::WHEN))
        {
            try
            {
                parseCaseLiteral();
                parseBlock();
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

        if (match(TokenType::DEFAULT))
        {
            try
            {
                parseBlock();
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
    }

    // BuiltinStmt = ShowStmt | InputStmt.
    void parseBuiltinStmt()
    {
        if (match(TokenType::SHOW))
        {
            consume(TokenType::LBRACE, "Expected '{' before Show expression.");
            try
            {
                parseExpression();
                consume(TokenType::RBRACE, "Expected '}' after Show expression.");
                consume(TokenType::TILDE, "Expected '~' after Show statement.");
            }
            catch (const ParseError &)
            {
                recoverBuiltinStmt();
                if (previous().type != TokenType::TILDE && check(TokenType::TILDE))
                {
                    advance();
                }
            }
        }
        else if (match(TokenType::INPUT))
        {
            consume(TokenType::LBRACE, "Expected '{' before Input variable.");
            try
            {
                consume(TokenType::ID, "Expected identifier in Input.");
                while(match(TokenType::LBRACKET))
                {
                    parseExpression();
                    consume(TokenType::RBRACKET, "Expected ']' after index expression in Input");
                }
                consume(TokenType::RBRACE, "Expected '}' after Input variable.");
                consume(TokenType::TILDE, "Expected '~' after Input statement.");
            }
            catch (const ParseError &)
            {
                recoverBuiltinStmt();
                if (previous().type != TokenType::TILDE && check(TokenType::TILDE))
                {
                    advance();
                }
            }
        }
    }

    // JumpStmt = ReturnStmt | HaltStmt | SkipStmt ;
    void parseJumpStmt()
    {
        if (match(TokenType::RETURN))
        {
            if (!check(TokenType::TILDE))
            {
                parseExpression();
            }
            consume(TokenType::TILDE, "Expected '~' after Return statement.");
        }
        else if (match(TokenType::HALT))
        {
            consume(TokenType::TILDE, "Expected '~' after Halt statement.");
        }
        else if (match(TokenType::SKIP))
        {
            consume(TokenType::TILDE, "Expected '~' after Skip statement.");
        }
    }

    // ===========================================
    // 3. Expression Rules

    // Expression = LogicalOrExpr.
    void parseExpression()
    {
        parseLogicalOr();
    }

    // LogicalOrExpr = LogicalAndExpr { "OR" LogicalAndExpr }.
    void parseLogicalOr()
    {
        parseLogicalAnd();
        while (match(TokenType::OR))
        {
            parseLogicalAnd();
        }
    }

    // LogicalAndExpr = EqualityExpr { "AND" EqualityExpr }.
    void parseLogicalAnd()
    {
        parseEquality();
        while (match(TokenType::AND))
        {
            parseEquality();
        }
    }

    // EqualityExpr = RelationalExpr { ( "==" | "!=" ) RelationalExpr }.
    void parseEquality()
    {
        parseRelational();
        while (match(TokenType::EQ_EQ) || match(TokenType::NEQ))
        {
            parseRelational();
        }
    }

    // RelationalExpr = AdditiveExpr { ( "<" | "<=" | ">" | ">=" ) AdditiveExpr }.
    void parseRelational()
    {
        parseAdditive();
        while (match(TokenType::LT) || match(TokenType::LTE) ||
               match(TokenType::GT) || match(TokenType::GTE))
        {
            parseAdditive();
        }
    }

    // AdditiveExpr = MultiplicativeExpr { ( "+" | "-" ) MultiplicativeExpr }.
    void parseAdditive()
    {
        parseMultiplicative();
        while (match(TokenType::PLUS) || match(TokenType::MINUS))
        {
            parseMultiplicative();
        }
    }

    // MultiplicativeExpr = UnaryExpr { ( "*" | "/" ) UnaryExpr }.
    void parseMultiplicative()
    {
        parseUnary();
        while (match(TokenType::MUL) || match(TokenType::DIV))
        {
            parseUnary();
        }
    }

    // UnaryExpr = [ "-" | "!" ] PrimaryExpr.
    void parseUnary()
    {
        if (check(TokenType::MINUS) || check(TokenType::NOT))
        { // Note: '!' is handled in scanner
            advance();
            parseUnary();
        }
        else
        {
            parsePrimary();
        }
    }

    // PrimaryExpr = PostfixExpr.
    void parsePrimary()
    {
        parsePostfix();
    }

    // PostfixExpr = Atom { PostfixSuffix } ;
    // PostfixSuffix = "[" Expression "]" | "{" [ ArgList ] "}" ;
    void parsePostfix()
    {
        parseAtom();

        while (true)
        {
            if (match(TokenType::LBRACKET))
            {
                parseExpression();
                consume(TokenType::RBRACKET, "Expected ']' after array index.");
            }
            else if (match(TokenType::LBRACE))
            {
                if (!check(TokenType::RBRACE))
                {
                    parseArgList();
                }
                consume(TokenType::RBRACE, "Expected '}' after routine call arguments.");
            }
            else
            {
                break;
            }
        }
    }

    // Atom = Literal | ID | ListLiteral | "(" Expression ")" ;
    void parseAtom()
    {

        if (check(TokenType::LEX_ERROR))
        {
            errorAtCurrent("Invalid or unrecognized token '" + peek().lexeme + "' in expression.");
        }
        
        if (match(TokenType::INT_LITERAL) || match(TokenType::FLOAT_LITERAL) ||
            match(TokenType::STRING_LITERAL) || match(TokenType::TRUE_KW) ||
            match(TokenType::FALSE_KW))
        {
            return;
        }

        if (match(TokenType::ID))
        {
            return;
        }

        if(match(TokenType::INPUT))
        {
            consume(TokenType::LBRACE, "Expected '{' after an 'Input' in expresssion!");
            consume(TokenType::RBRACE, "Expected '}' after 'Input{' in expression!");
            return;
        }

        if (match(TokenType::LBRACKET))
        {
            if (!check(TokenType::RBRACKET))
            {
                parseExpression();
                while (match(TokenType::COMMA))
                {
                    parseExpression();
                }
            }
            consume(TokenType::RBRACKET, "Expected ']' at end of list literal.");
            return;
        }

        if (match(TokenType::LPAREN))
        {
            parseExpression();
            consume(TokenType::RPAREN, "Expected ')' after parenthesized expression.");
            return;
        }

        errorAtCurrent("Expected expression (literal, identifier, list '[...]', or parenthesized '('...').");
    }

    // CaseLiteral = [ "-" ] ( INT_LITERAL | FLOAT_LITERAL )
    //             | STRING_LITERAL
    //             | "True"
    //             | "False" ;
    void parseCaseLiteral()
    {
        if(match(TokenType::MINUS))
        {
            if(!matchAny({TokenType::INT_LITERAL, TokenType::FLOAT_LITERAL}))
            {
                errorAtCurrent("Expected integer or float literal after '-' in 'When' clause.");
            }
            return;
        }
        if(!matchAny({TokenType::INT_LITERAL, TokenType::FLOAT_LITERAL, TokenType::STRING_LITERAL,
                        TokenType::TRUE_KW, TokenType::FALSE_KW}))
        {
            errorAtCurrent("Expected constant literal (number, string, 'True', or 'False') in 'When' clause.");
        }
    }
};