#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include "parser.h"
#include "semantic.h"
#include "codegen.h"

namespace
{
std::string quoteWindowsArgument(const std::string &argument)
{
    std::string result = "\"";
    size_t backslashes = 0;
    for (char ch : argument)
    {
        if (ch == '\\')
        {
            ++backslashes;
        }
        else if (ch == '"')
        {
            result.append(backslashes * 2 + 1, '\\');
            result += '"';
            backslashes = 0;
        }
        else
        {
            result.append(backslashes, '\\');
            result += ch;
            backslashes = 0;
        }
    }
    result.append(backslashes * 2, '\\');
    result += '"';
    return result;
}

void printHumanDiagnostics(const std::vector<PhoenixDiagnostic> &diagnostics)
{
    for (const auto &diagnostic : diagnostics)
        std::cerr << formatHumanDiagnostic(diagnostic) << '\n';
}

void printCheckDiagnostics(const std::string &file,
                           const std::vector<PhoenixDiagnostic> &diagnostics)
{
    for (const auto &diagnostic : diagnostics)
        std::cerr << formatCheckDiagnostic(file, diagnostic) << '\n';
}

std::string siblingPath(const std::string &sourcePath, const std::string &fileName)
{
    const size_t separator = sourcePath.find_last_of("\\/");
    if (separator == std::string::npos)
        return ".\\" + fileName;

    std::string parent = sourcePath.substr(0, separator + 1);
    if (parent.empty())
        parent = sourcePath.substr(0, 1);
    else if (parent.back() == '/')
        parent.back() = '\\';
    return parent + fileName;
}
}

int main(int argc, char *argv[])
{
    bool checkMode = false;
    int inputArgument = 1;
    if (argc >= 2 && std::string(argv[1]) == "--check")
    {
        checkMode = true;
        inputArgument = 2;
    }

    if ((checkMode && argc != 3) || (!checkMode && argc != 2))
    {
        std::cerr << "Usage: phoenix.exe [--check] <file.px>\n";
        return 1;
    }

    const std::string inputFile = argv[inputArgument];
    std::ifstream file(inputFile, std::ios::in | std::ios::binary);
    if (!file.is_open())
    {
        std::cerr << "Unable to open Phoenix source file: " << inputFile << '\n';
        return 1;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    if (file.bad())
    {
        std::cerr << "Failed while reading Phoenix source file: " << inputFile << '\n';
        return 1;
    }

    PhoenixScanner scanner(buffer.str());
    const std::vector<Token> tokens = scanner.scanTokens();
    if (!checkMode)
        printHumanDiagnostics(scanner.getDiagnostics());

    PhoenixParser parser(tokens);
    std::unique_ptr<ProgramNode> ast = parser.parseProgram(false);
    if (!ast)
        return 1;
    if (!checkMode)
        printHumanDiagnostics(parser.getDiagnostics());

    PhoenixSemanticAnalyzer analyzer;
    analyzer.analyze(*ast, false);
    if (!checkMode)
        printHumanDiagnostics(analyzer.getDiagnostics());

    if (checkMode)
    {
        printCheckDiagnostics(inputFile, scanner.getDiagnostics());
        printCheckDiagnostics(inputFile, parser.getDiagnostics());
        printCheckDiagnostics(inputFile, analyzer.getDiagnostics());
        return scanner.getDiagnostics().empty() &&
                       parser.getErrorCount() == 0 &&
                       analyzer.getErrorCount() == 0
                   ? 0
                   : 1;
    }

    const int totalErrors = static_cast<int>(scanner.getDiagnostics().size()) +
                            parser.getErrorCount() + analyzer.getErrorCount();
    if (totalErrors != 0)
        return 1;

    const std::string generatedCpp = siblingPath(inputFile, "output.cpp");
    const std::string generatedExe = siblingPath(inputFile, "output.exe");

    PhoenixCodeGenerator codeGenerator(analyzer.getSymbolTable());
    std::string codegenError;
    if (!codeGenerator.generate(*ast, generatedCpp, codegenError))
    {
        std::cerr << "Code generation failed: " << codegenError << '\n';
        return 1;
    }

    const std::string compileCommand =
        "g++ -std=c++17 " + quoteWindowsArgument(generatedCpp) +
        " -o " + quoteWindowsArgument(generatedExe);
    const int compilerStatus = std::system(compileCommand.c_str());
    if (compilerStatus == -1)
    {
        std::cerr << "Failed to start g++.\n";
        return 1;
    }
    if (compilerStatus != 0)
    {
        std::cerr << "g++ failed with exit code " << compilerStatus
                  << "; generated program was not run.\n";
        return 1;
    }

    const int programStatus =
        std::system(quoteWindowsArgument(generatedExe).c_str());
    if (programStatus == -1)
    {
        std::cerr << "Failed to start generated executable: "
                  << generatedExe << '\n';
        return 1;
    }
    return programStatus == 0 ? 0 : programStatus;
}
