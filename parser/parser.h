
#include <iostream>
#include <vector>
#include <string>
#include <initializer_list>
#include "../scanner/scanner.cpp"

class PhoenixParser
{
private:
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

    Token consume(TokenType type, const std::string &message)
    {
        if (check(type))
            return advance();
        errorAtCurrent(message);
        return peek();
    }

    // Error Reporting & Panic Mode recovery
    void errorAtCurrent(const std::string &message)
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

    void synchronize() {
        panicMode = false;
        advance();

        while (!isAtEnd()) {
            if (previous().type == TokenType::TILDE) return;

            switch (peek().type) {
                case TokenType::ROUTINE:
                case TokenType::CONST:
                case TokenType::LET:
                case TokenType::CHECK:
                case TokenType::WHILELOOP:
                case TokenType::FORLOOP:
                case TokenType::MULTICASE:
                case TokenType::SHOW:
                case TokenType::INPUT:
                case TokenType::RETURN:
                case TokenType::HALT:
                case TokenType::SKIP:
                    return; // Only sync on statement/routine start keywords
                default:
                    break;
            }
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
            try
            {
                if (check(TokenType::ROUTINE))
                {
                    parseRoutineDef();
                }
                else
                {
                    errorAtCurrent("Expected 'Routine' definition at top level.");
                    synchronize();
                }
            }
            catch (...)
            {
                synchronize();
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
    void parseRoutineDef()
    {
        consume(TokenType::ROUTINE, "Expected keyword 'Routine'.");
        consume(TokenType::ID, "Expected routine name (Identifier starting with '_').");

        consume(TokenType::LBRACE, "Expected '{' before routine parameter list.");
        if (!check(TokenType::RBRACE))
        {
            parseParamList();
        }
        consume(TokenType::RBRACE, "Expected '}' after routine parameter list.");

        consume(TokenType::ARROW, "Expected '->' after routine parameters.");
        parseType();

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
        if (check(TokenType::INTEGER) || check(TokenType::FLOAT) || check(TokenType::BOOL) || check(TokenType::STRING_TYPE) || check(TokenType::NOTHING))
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
        consume(TokenType::LPAREN, "Expected '(' to begin execution block.");

        while (!check(TokenType::RPAREN) && !isAtEnd())
        {
            parseStatement();
        }

        consume(TokenType::RPAREN, "Expected ')' to terminate execution block.");
    }

    // ========================================================
    // (2)- Statement Parsing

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
                synchronize();
                break;
            }
        }
        catch (...)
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
            // Implicit Variable Declaration (without 'Let')
            parseType();
            if (match(TokenType::ASSIGN))
            {
                parseExpression();
            }
        }
        else if (check(TokenType::LBRACKET) || check(TokenType::ASSIGN))
        {
            // Assignment (with optional array indices)
            parseAssignTailNoTilde();
        }
        else if (match(TokenType::LBRACE))
        {
            // Routine Call: ID { [ ArgList ] }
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
    void parseArgList(){
        parseExpression();
        while (match(TokenType::COMMA)) {
            parseExpression();
        }
    }

    // CheckStmt = "Check" "{" Expression "}" Block { CheckIfClause } [ OtherwiseClause ] ;
    void parseCheckStmt() {
        consume(TokenType::CHECK, "Expected 'Check'.");
        consume(TokenType::LBRACE, "Expected '{' before Check condition.");
        parseExpression();
        consume(TokenType::RBRACE, "Expected '}' after Check condition.");
        parseBlock();

        while (match(TokenType::CHECKIF)) {
            consume(TokenType::LBRACE, "Expected '{' before CheckIf condition.");
            parseExpression();
            consume(TokenType::RBRACE, "Expected '}' after CheckIf condition.");
            parseBlock();
        }

        if (match(TokenType::OTHERWISE)) {
            parseBlock();
        }
    }

    // WhileLoopStmt = "WhileLoop" "{" Expression "}" Block.
    void parseWhileLoop() {
        consume(TokenType::WHILELOOP, "Expected 'WhileLoop'.");
        consume(TokenType::LBRACE, "Expected '{' before WhileLoop condition.");
        parseExpression();
        consume(TokenType::RBRACE, "Expected '}' after WhileLoop condition.");
        parseBlock();
    }

    // ForLoopStmt = "ForLoop" "{" ForInit "~" Expression "~" ForUpdate "}" Block.
    void parseForLoop() {
        consume(TokenType::FORLOOP, "Expected 'ForLoop'.");
        consume(TokenType::LBRACE, "Expected '{' before ForLoop guard.");

        parseForInit();
        consume(TokenType::TILDE, "Expected '~' after ForLoop initialization.");

        parseExpression();
        consume(TokenType::TILDE, "Expected '~' after ForLoop condition.");

        parseForUpdate();
        consume(TokenType::RBRACE, "Expected '}' after ForLoop guard.");

        parseBlock();
    }

    // ForInit  = "Let" ID ":" Type [ "=" Expression ] | ID ( VarDeclTail | AssignTailNoTilde ).
    void parseForInit() {
        if (check(TokenType::LET)) {
            consume(TokenType::LET, "Expected 'Let'.");
            consume(TokenType::ID, "Expected identifier.");
            consume(TokenType::COLON, "Expected ':'.");
            parseType();
            if (match(TokenType::ASSIGN)) {
                parseExpression();
            }
        } else if (check(TokenType::ID)) {
            consume(TokenType::ID, "Expected identifier.");
            if (match(TokenType::COLON)) {
                parseType();
                if (match(TokenType::ASSIGN)) {
                    parseExpression();
                }
            } else {
                parseAssignTailNoTilde();
            }
        } else {
            errorAtCurrent("Expected initialization in ForLoop.");
        }
    }

    // ForUpdate  = ID AssignTailNoTilde.
    void parseForUpdate() {
        consume(TokenType::ID, "Expected identifier in ForLoop update.");
        parseAssignTailNoTilde();
    }


    // AssignTailNoTilde   = { "[" Expression "]" } "=" Expression.
    void parseAssignTailNoTilde() {
        while (match(TokenType::LBRACKET)) {
            parseExpression();
            consume(TokenType::RBRACKET, "Expected ']' after array index.");
        }
        consume(TokenType::ASSIGN, "Expected '=' in assignment.");
        parseExpression();
    }

    // MulticaseStmt = "Multicase" "{" Expression "}" "(" { WhenClause } [ DefaultClause ] ")".
    void parseMulticaseStmt() {
        consume(TokenType::MULTICASE, "Expected 'Multicase'.");
        consume(TokenType::LBRACE, "Expected '{' before Multicase selector.");
        parseExpression();
        consume(TokenType::RBRACE, "Expected '}' after Multicase selector.");

        consume(TokenType::LPAREN, "Expected '(' to open Multicase body.");

        while (match(TokenType::WHEN)) {
            parseLiteral();
            parseBlock();
        }

        if (match(TokenType::DEFAULT)) {
            parseBlock();
        }

        consume(TokenType::RPAREN, "Expected ')' to close Multicase body.");
    }

    // BuiltinStmt = ShowStmt | InputStmt.
    void parseBuiltinStmt() {
        if (match(TokenType::SHOW)) {
            consume(TokenType::LBRACE, "Expected '{' before Show expression.");
            parseExpression();
            consume(TokenType::RBRACE, "Expected '}' after Show expression.");
            consume(TokenType::TILDE, "Expected '~' after Show statement.");
        } else if (match(TokenType::INPUT)) {
            consume(TokenType::LBRACE, "Expected '{' before Input variable.");
            consume(TokenType::ID, "Expected identifier in Input.");
            consume(TokenType::RBRACE, "Expected '}' after Input variable.");
            consume(TokenType::TILDE, "Expected '~' after Input statement.");
        }
    }

    // JumpStmt = ReturnStmt | HaltStmt | SkipStmt ;
    void parseJumpStmt() {
        if (match(TokenType::RETURN)) {
            if (!check(TokenType::TILDE)) {
                parseExpression();
            }
            consume(TokenType::TILDE, "Expected '~' after Return statement.");
        } else if (match(TokenType::HALT)) {
            consume(TokenType::TILDE, "Expected '~' after Halt statement.");
        } else if (match(TokenType::SKIP)) {
            consume(TokenType::TILDE, "Expected '~' after Skip statement.");
        }
    }

    // ===========================================
    // 3. Expression Rules

    // Expression = LogicalOrExpr.
    void parseExpression(){
        parseLogicalOr();
    }

    // LogicalOrExpr = LogicalAndExpr { "OR" LogicalAndExpr }.
    void parseLogicalOr() {
        parseLogicalAnd();
        while (match(TokenType::OR)) {
            parseLogicalAnd();
        }
    }

    // LogicalAndExpr = EqualityExpr { "AND" EqualityExpr }.
    void parseLogicalAnd() {
        parseEquality();
        while (match(TokenType::AND)) {
            parseEquality();
        }
    }

    // EqualityExpr = RelationalExpr { ( "==" | "!=" ) RelationalExpr }.
    void parseEquality() {
        parseRelational();
        while (match(TokenType::EQ_EQ) || match(TokenType::NEQ)) {
            parseRelational();
        }
    }

    // RelationalExpr = AdditiveExpr { ( "<" | "<=" | ">" | ">=" ) AdditiveExpr }.
    void parseRelational() {
        parseAdditive();
        while (match(TokenType::LT) || match(TokenType::LTE) ||
               match(TokenType::GT) || match(TokenType::GTE)) {
            parseAdditive();
        }
    }

    // AdditiveExpr = MultiplicativeExpr { ( "+" | "-" ) MultiplicativeExpr }.
    void parseAdditive() {
        parseMultiplicative();
        while (match(TokenType::PLUS) || match(TokenType::MINUS)) {
            parseMultiplicative();
        }
    }

    // MultiplicativeExpr = UnaryExpr { ( "*" | "/" ) UnaryExpr }.
    void parseMultiplicative() {
        parseUnary();
        while (match(TokenType::MUL) || match(TokenType::DIV)) {
            parseUnary();
        }
    }

    // UnaryExpr = [ "-" | "!" ] PrimaryExpr. 
    void parseUnary() {
        if (check(TokenType::MINUS) || check(TokenType::LEX_ERROR)) { // Note: '!' is handled in scanner
            advance();
            parseUnary();
        } else {
            parsePrimary();
        }
    }

    // PrimaryExpr = PostfixExpr.
    void parsePrimary() {
        parsePostfix();
    }

    // PostfixExpr = Atom { PostfixSuffix } ;
    // PostfixSuffix = "[" Expression "]" | "{" [ ArgList ] "}" ;
    void parsePostfix() {
        parseAtom();

        while (true) {
            if (match(TokenType::LBRACKET)) {
                // Array Indexing: _matrix[_i][_j]
                parseExpression();
                consume(TokenType::RBRACKET, "Expected ']' after array index.");
            } else if (match(TokenType::LBRACE)) {
                // Routine Call Expression: _func{arg1, arg2}
                if (!check(TokenType::RBRACE)) {
                    parseArgList();
                }
                consume(TokenType::RBRACE, "Expected '}' after routine call arguments.");
            } else {
                break;
            }
        }
    }

    // Atom = Literal | ID | ListLiteral | "(" Expression ")" ;
    void parseAtom() {
        if (match(TokenType::INT_LITERAL) || match(TokenType::FLOAT_LITERAL) ||
            match(TokenType::STRING_LITERAL) || match(TokenType::TRUE_KW) ||
            match(TokenType::FALSE_KW)) {
            return;
        }

        if (match(TokenType::ID)) {
            return;
        }

        if (match(TokenType::LBRACKET)) {
            // ListLiteral = "[" [ Expression { "," Expression } ] "]" ;
            if (!check(TokenType::RBRACKET)) {
                parseExpression();
                while (match(TokenType::COMMA)) {
                    parseExpression();
                }
            }
            consume(TokenType::RBRACKET, "Expected ']' at end of list literal.");
            return;
        }

        if (match(TokenType::LPAREN)) {
            parseExpression();
            consume(TokenType::RPAREN, "Expected ')' after parenthesized expression.");
            return;
        }

        errorAtCurrent("Expected expression (literal, identifier, list '[...]', or parenthesized '('...').");
    }

    void parseLiteral() {
        parseAtom();
    }

};