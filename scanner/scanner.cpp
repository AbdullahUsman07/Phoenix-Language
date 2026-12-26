#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <unordered_map>
#include <cctype>
#include "../parser/diagnostic.h"

// 1. Define Token Types
enum class TokenType
{
    // Keywords
    INTEGER,
    FLOAT,
    BOOL,
    STRING_TYPE,
    NOTHING,
    LIST,
    LET,
    CONST,
    CHECK,
    CHECKIF,
    OTHERWISE,
    MULTICASE,
    WHEN,
    DEFAULT,
    WHILELOOP,
    FORLOOP,
    HALT,
    SKIP,
    ROUTINE,
    RETURN,
    SHOW,
    INPUT,
    TRUE_KW,
    FALSE_KW,
    AND,
    OR,
    NOT,

    // Identifiers & Literals
    ID,
    INT_LITERAL,
    FLOAT_LITERAL,
    STRING_LITERAL,

    // Arithmetic & Relational Operators
    PLUS,
    MINUS,
    MUL,
    DIV,
    EQ_EQ,
    NEQ,
    LT,
    LTE,
    GT,
    GTE,
    ASSIGN,
    ARROW,

    // Delimiters
    TILDE,
    LPAREN,
    RPAREN,
    LBRACE,
    RBRACE,
    LBRACKET,
    RBRACKET,
    COLON,
    COMMA,

    // System
    END_OF_FILE,
    LEX_ERROR
};

// Helper: Convert enum to readable string for terminal output
std::string tokenTypeToString(TokenType type)
{
    switch (type)
    {
    case TokenType::INTEGER:
        return "INTEGER";
    case TokenType::FLOAT:
        return "FLOAT";
    case TokenType::BOOL:
        return "BOOL";
    case TokenType::STRING_TYPE:
        return "STRING_TYPE";
    case TokenType::NOTHING:
        return "NOTHING";
    case TokenType::LIST:
        return "LIST";
    case TokenType::LET:
        return "LET";
    case TokenType::CONST:
        return "CONST";
    case TokenType::CHECK:
        return "CHECK";
    case TokenType::CHECKIF:
        return "CHECKIF";
    case TokenType::OTHERWISE:
        return "OTHERWISE";
    case TokenType::MULTICASE:
        return "MULTICASE";
    case TokenType::WHEN:
        return "WHEN";
    case TokenType::DEFAULT:
        return "DEFAULT";
    case TokenType::WHILELOOP:
        return "WHILELOOP";
    case TokenType::FORLOOP:
        return "FORLOOP";
    case TokenType::HALT:
        return "HALT";
    case TokenType::SKIP:
        return "SKIP";
    case TokenType::ROUTINE:
        return "ROUTINE";
    case TokenType::RETURN:
        return "RETURN";
    case TokenType::SHOW:
        return "SHOW";
    case TokenType::INPUT:
        return "INPUT";
    case TokenType::TRUE_KW:
        return "TRUE_KW";
    case TokenType::FALSE_KW:
        return "FALSE_KW";
    case TokenType::AND:
        return "AND";
    case TokenType::OR:
        return "OR";
    case TokenType::ID:
        return "ID";
    case TokenType::INT_LITERAL:
        return "INT_LITERAL";
    case TokenType::FLOAT_LITERAL:
        return "FLOAT_LITERAL";
    case TokenType::STRING_LITERAL:
        return "STRING_LITERAL";
    case TokenType::PLUS:
        return "PLUS";
    case TokenType::MINUS:
        return "MINUS";
    case TokenType::MUL:
        return "MUL";
    case TokenType::DIV:
        return "DIV";
    case TokenType::EQ_EQ:
        return "EQ_EQ";
    case TokenType::NEQ:
        return "NEQ";
    case TokenType::NOT:
        return "NOT";
    case TokenType::LT:
        return "LT";
    case TokenType::LTE:
        return "LTE";
    case TokenType::GT:
        return "GT";
    case TokenType::GTE:
        return "GTE";
    case TokenType::ASSIGN:
        return "ASSIGN";
    case TokenType::ARROW:
        return "ARROW";
    case TokenType::TILDE:
        return "TILDE";
    case TokenType::LPAREN:
        return "LPAREN";
    case TokenType::RPAREN:
        return "RPAREN";
    case TokenType::LBRACE:
        return "LBRACE";
    case TokenType::RBRACE:
        return "RBRACE";
    case TokenType::LBRACKET:
        return "LBRACKET";
    case TokenType::RBRACKET:
        return "RBRACKET";
    case TokenType::COLON:
        return "COLON";
    case TokenType::COMMA:
        return "COMMA";
    case TokenType::END_OF_FILE:
        return "END_OF_FILE";
    case TokenType::LEX_ERROR:
        return "LEX_ERROR";
    default:
        return "UNKNOWN";
    }
}

// 2. Token Structure
struct Token
{
    TokenType type;
    std::string lexeme;
    int line;
    int col;

    std::string toString() const
    {
        return "Line " + std::to_string(line) + ":" + std::to_string(col) +
               " | Type: " + tokenTypeToString(type) +
               " | Lexeme: '" + lexeme + "'";
    }
};

// 3. Main Scanner Class
class PhoenixScanner
{
private:
    std::string source;
    std::vector<Token> tokens;
    std::vector<PhoenixDiagnostic> diagnostics;
    std::unordered_map<std::string, TokenType> keywords;

    int start = 0;
    int current = 0;
    int line = 1;
    int col = 1;
    int tokenLine = 1;
    int tokenCol = 1;

    void initKeywords()
    {
        keywords["Integer"] = TokenType::INTEGER;
        keywords["Float"] = TokenType::FLOAT;
        keywords["Bool"] = TokenType::BOOL;
        keywords["String"] = TokenType::STRING_TYPE;
        keywords["Nothing"] = TokenType::NOTHING;
        keywords["List"] = TokenType::LIST;
        keywords["Let"] = TokenType::LET;
        keywords["Const"] = TokenType::CONST;
        keywords["Check"] = TokenType::CHECK;
        keywords["CheckIf"] = TokenType::CHECKIF;
        keywords["Otherwise"] = TokenType::OTHERWISE;
        keywords["Multicase"] = TokenType::MULTICASE;
        keywords["When"] = TokenType::WHEN;
        keywords["Default"] = TokenType::DEFAULT;
        keywords["WhileLoop"] = TokenType::WHILELOOP;
        keywords["ForLoop"] = TokenType::FORLOOP;
        keywords["Halt"] = TokenType::HALT;
        keywords["Skip"] = TokenType::SKIP;
        keywords["Routine"] = TokenType::ROUTINE;
        keywords["Return"] = TokenType::RETURN;
        keywords["Show"] = TokenType::SHOW;
        keywords["Input"] = TokenType::INPUT;
        keywords["True"] = TokenType::TRUE_KW;
        keywords["False"] = TokenType::FALSE_KW;
        keywords["AND"] = TokenType::AND;
        keywords["OR"] = TokenType::OR;
    }

    bool isAtEnd() const { return static_cast<size_t>(current) >= source.length(); }

    char advance()
    {
        char c = source[current++];
        if (c == '\n')
        {
            line++;
            col = 1;
        }
        else
        {
            col++;
        }
        return c;
    }

    char peek(int position = 0) const
    {
        if (static_cast<size_t>(current + position) >= source.length())
            return '\0';
        return source[current + position];
    }

    bool match(char expected)
    {
        if (isAtEnd() || source[current] != expected)
            return false;
        advance();
        return true;
    }

    void addToken(TokenType type)
    {
        std::string text = source.substr(start, current - start);
        tokens.push_back({type, text, tokenLine, tokenCol});
    }

    void lexicalError(const std::string &message)
    {
        std::string badLexeme = source.substr(start, current - start);
        diagnostics.push_back({DiagnosticStage::LEXICAL, tokenLine, tokenCol,
                               message + " (Lexeme: '" + badLexeme + "')"});
        tokens.push_back({TokenType::LEX_ERROR, badLexeme, tokenLine, tokenCol});
    }

    // --- NEW VALIDATION HELPERS ---
    bool isDelimiter(char c) const
    {
        if (std::isspace(c))
            return true;
        std::string delimChars = "~(){}[]:,+-*/=<>!\"";
        return delimChars.find(c) != std::string::npos;
    }

    bool isValidInteger(const std::string &str) const
    {
        if (str.empty())
            return false;
        for (char c : str)
        {
            if (!isdigit(c))
                return false;
        }
        return true;
    }

    bool isValidFloat(const std::string &str) const
    {
        if (str.empty())
            return false;
        bool hasDecimal = false;
        int digitsBefore = 0, digitsAfter = 0;

        for (char c : str)
        {
            if (c == '.')
            {
                if (hasDecimal)
                    return false; // Rejects 7.34.3
                hasDecimal = true;
            }
            else if (isdigit(c))
            {
                if (hasDecimal)
                    digitsAfter++;
                else
                    digitsBefore++;
            }
            else
            {
                return false; // Rejects letters in numbers
            }
        }
        // Requires digits on both sides of the decimal point
        return hasDecimal && digitsBefore > 0 && digitsAfter > 0;
    }

    bool isValidIdentifier(const std::string &str) const
    {
        if (str.length() < 2 || str[0] != '_')
            return false; // Must be at least length 2 and start with '_'
        for (size_t i = 1; i < str.length(); i++)
        {
            if (!isalnum(str[i]) && str[i] != '_')
                return false; // Rejects $ or @ inside variables
        }
        return true;
    }

    void scanToken()
    {
        char c = advance();

        switch (c)
        {
        // Whitespace (Discard)
        case ' ':
        case '\r':
        case '\t':
        case '\n':
            break;

        // Single-character tokens
        case '~':
            addToken(TokenType::TILDE);
            break;
        case '(':
            addToken(TokenType::LPAREN);
            break;
        case ')':
            addToken(TokenType::RPAREN);
            break;
        case '{':
            addToken(TokenType::LBRACE);
            break;
        case '}':
            addToken(TokenType::RBRACE);
            break;
        case '[':
            addToken(TokenType::LBRACKET);
            break;
        case ']':
            addToken(TokenType::RBRACKET);
            break;
        case ':':
            addToken(TokenType::COLON);
            break;
        case ',':
            addToken(TokenType::COMMA);
            break;
        case '+':
            addToken(TokenType::PLUS);
            break;
        case '/':
            addToken(TokenType::DIV);
            break;

        // Multi-character Operators (Maximal Munch)
        case '-':
            addToken(match('>') ? TokenType::ARROW : TokenType::MINUS);
            break;
        case '=':
            addToken(match('=') ? TokenType::EQ_EQ : TokenType::ASSIGN);
            break;
        case '<':
            addToken(match('=') ? TokenType::LTE : TokenType::LT);
            break;
        case '>':
            addToken(match('=') ? TokenType::GTE : TokenType::GT);
            break;
        case '!':
            addToken(match('=') ? TokenType::NEQ : TokenType::NOT);
            break;

        // Comments and Multiplication
        case '*':
            if (peek(0) == '=' && peek(1) == '*')
            {
                advance();
                advance();
                while (peek() != '\n' && !isAtEnd())
                    advance();
            }
            else if (peek(0) == '_' && peek(1) == '*')
            {
                advance();
                advance();
                bool closed = false;
                while (!isAtEnd())
                {
                    if (peek(0) == '*' && peek(1) == '_' && peek(2) == '*')
                    {
                        advance();
                        advance();
                        advance();
                        closed = true;
                        break;
                    }
                    advance();
                }
                if (!closed)
                    lexicalError("Unterminated multi-line comment");
            }
            else
            {
                addToken(TokenType::MUL);
            }
            break;

        // String Literals
        case '"':
            while (peek() != '"' && peek() != '\n' && !isAtEnd())
            {
                if (peek() == '\\')
                {
                    advance();
                    if (peek() != '\n' && !isAtEnd())
                        advance();
                    continue;
                }
                advance();
            }
            if (isAtEnd() || peek() == '\n')
            {
                lexicalError("Unterminated string literal");
            }
            else
            {
                advance();
                addToken(TokenType::STRING_LITERAL);
            }
            break;

        // --- DELIMITER-BOUNDED AGGREGATION ---
        default:
            // Consume all contiguous characters until hitting a delimiter
            while (!isAtEnd() && !isDelimiter(peek()))
            {
                advance();
            }

            std::string text = source.substr(start, current - start);

            // Validation Phase
            if (isValidInteger(text))
            {
                addToken(TokenType::INT_LITERAL);
            }
            else if (isValidFloat(text))
            {
                addToken(TokenType::FLOAT_LITERAL);
            }
            else if (isValidIdentifier(text))
            {
                addToken(TokenType::ID);
            }
            else if (keywords.count(text))
            {
                addToken(keywords[text]);
            }
            else
            {
                lexicalError("Malformed token or invalid character sequence");
            }
            break;
        }
    }

public:
    PhoenixScanner(const std::string &sourceCode) : source(sourceCode)
    {
        initKeywords();
    }

    std::vector<Token> scanTokens()
    {
        while (!isAtEnd())
        {
            start = current;
            tokenLine = line;
            tokenCol = col;
            scanToken();
        }
        tokens.push_back({TokenType::END_OF_FILE, "", line, col});
        return tokens;
    }

    const std::vector<PhoenixDiagnostic> &getDiagnostics() const { return diagnostics; }
};

// 4. Driver Code
// int main(int argc, char *argv[])
// {
//     if (argc != 2)
//     {
//         std::cerr << "Usage: phoenix_scanner <file.px>\n";
//         return 1;
//     }

//     std::ifstream file(argv[1]);
//     if (!file.is_open())
//     {
//         std::cerr << "Failed to open file: " << argv[1] << "\n";
//         return 1;
//     }

//     std::stringstream buffer;
//     buffer << file.rdbuf();
//     std::string sourceCode = buffer.str();

//     PhoenixScanner scanner(sourceCode);
//     std::vector<Token> tokens = scanner.scanTokens();

//     std::cout << "--- Scanning Complete ---\n";
//     for (const auto &token : tokens)
//     {
//         if (token.type != TokenType::LEX_ERROR)
//         {
//             std::cout << token.toString() << "\n";
//         }
//     }

//     return 0;
// }