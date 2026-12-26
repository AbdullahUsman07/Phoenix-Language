#pragma once

#include <string>

enum class DiagnosticStage
{
    LEXICAL,
    SYNTAX,
    SEMANTIC
};

struct PhoenixDiagnostic
{
    DiagnosticStage stage;
    int line;
    int col;
    std::string message;
};

inline std::string singleLineDiagnosticMessage(const std::string &message)
{
    std::string result;
    result.reserve(message.size());
    for (char ch : message)
    {
        if (ch == '\r' || ch == '\n')
            result += ' ';
        else
            result += ch;
    }
    return result;
}

inline std::string formatCheckDiagnostic(const std::string &file,
                                         const PhoenixDiagnostic &diagnostic)
{
    return file + ":" + std::to_string(diagnostic.line) + ":" +
           std::to_string(diagnostic.col) + ": error: " +
           singleLineDiagnosticMessage(diagnostic.message);
}

inline std::string formatHumanDiagnostic(const PhoenixDiagnostic &diagnostic)
{
    switch (diagnostic.stage)
    {
    case DiagnosticStage::LEXICAL:
        return "Lexical Error at Line " + std::to_string(diagnostic.line) +
               ", Col " + std::to_string(diagnostic.col) + ": " + diagnostic.message;
    case DiagnosticStage::SYNTAX:
        return "[Syntax Error] Line " + std::to_string(diagnostic.line) +
               ", Col " + std::to_string(diagnostic.col) + " " + diagnostic.message;
    case DiagnosticStage::SEMANTIC:
        return "[Semantic Error] Line " + std::to_string(diagnostic.line) +
               ", Col " + std::to_string(diagnostic.col) + ": " + diagnostic.message;
    }
    return diagnostic.message;
}
