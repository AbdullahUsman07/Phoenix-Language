
#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include "parser.h"

// Include your scanner implementation or header
// #include "scanner.cpp" 

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: phoenix_parser <file.px>\n";
        return 1;
    }

    std::ifstream file(argv[1]);
    if (!file.is_open()) {
        std::cerr << "Failed to open input file: " << argv[1] << "\n";
        return 1;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string sourceCode = buffer.str();

    std::cout << "========================================\n";
    std::cout << " Phase 1: Lexical Analysis (Scanner)\n";
    std::cout << "========================================\n";
    
    PhoenixScanner scanner(sourceCode);
    std::vector<Token> tokens = scanner.scanTokens();

    // Check for scanner errors before parsing
    bool hasLexicalErrors = false;
    for (const auto& token : tokens) {
        if (token.type == TokenType::LEX_ERROR) {
            hasLexicalErrors = true;
        }
    }

    if (hasLexicalErrors) {
        std::cerr << "\nAborting Parsing due to Lexical Errors.\n";
        return 1;
    }

    std::cout << "Lexical Analysis Successful. Generated " << tokens.size() << " tokens.\n\n";

    std::cout << "========================================\n";
    std::cout << " Phase 2: Syntax Analysis (Parser)\n";
    std::cout << "========================================\n";

    PhoenixParser parser(tokens);
    parser.parseProgram();

    return (parser.getErrorCount() == 0) ? 0 : 1;
}