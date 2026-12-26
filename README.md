# Phoenix Compiler

Phoenix is an imperative, statically typed programming language implemented in
C++. Its front end scans `.px` source, parses it into an AST, and performs
semantic analysis. Valid programs can be translated to readable C++17,
compiled with MinGW `g++`, and run from the terminal.

The current grammar and language rules are in [phoenix_language_specs](docs/language-specs/readme.md)
and [grammar_rules](docs/grammar-rules/readme.md). The end-to-end architecture and
remaining implementation details are in [roadmap.md](docs/roadmap/readme.md).

## Build the compiler

Run from the repository root in PowerShell:

```powershell
g++ -std=c++17 -Wall -Wextra -pedantic .\parser\main.cpp -o .\phoenix.exe
```

`parser\parser.h` includes the scanner implementation, so the build compiles
the single explicit translation unit `parser\main.cpp`. In VS Code,
`Ctrl+Shift+B` runs the equivalent task.

## Run and check Phoenix programs

```powershell
.\phoenix.exe .\test.px
.\phoenix.exe --check .\parser\sem_test.px
```

Run mode performs scanning, parsing, and semantic analysis; only a
zero-error program is emitted to `output.cpp`, compiled to `output.exe`, and
executed. Both generated files are placed beside the input source and are
overwritten on a later successful compilation.

Check mode performs only the front end. Diagnostics are emitted to stderr,
one per line:

```text
<file>:<line>:<col>: error: <message>
```

Line and column numbers are one-based. Check mode exits zero when there are no
front-end errors and non-zero otherwise. It does not generate C++, invoke
`g++`, or execute the program.

Executable programs must define a zero-argument `Routine _main{} -> Nothing`.
Phoenix `Show` writes one value followed by a newline; lists are displayed as
`[item, item]` and booleans as `True` or `False`. `Input` reads a
whitespace-delimited value from standard input.

## VS Code language support

The local extension in `vscode-phoenix` provides `.px` syntax highlighting and
check-mode diagnostics on open, editor switch, and save. It never compiles or
runs a Phoenix program automatically.

```powershell
Set-Location .\vscode-phoenix
npm install
npm run compile
npx @vscode/vsce package --out phoenix-0.1.0.vsix
python -c "import zipfile; z=zipfile.ZipFile(r'.\phoenix-0.1.0.vsix'); assert z.testzip() is None; print('VSIX ZIP integrity OK')"
code --install-extension .\phoenix-0.1.0.vsix
```

Alternatively, use **Extensions: Install from VSIX...** in VS Code. By
default, the extension looks for `phoenix.exe` in the workspace folder
containing the `.px` file. Set `phoenix.compilerPath` to an absolute path when
the compiler is elsewhere. The installed `@vscode/vsce` CLI does not provide
the requested `verify` subcommand; the command above checks the packaged
archive's ZIP integrity offline.
