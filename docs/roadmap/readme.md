# Phoenix Compiler, CLI, and VS Code Extension Roadmap

## Status and scope

The scanner, recursive-descent parser, AST, and semantic analyzer form the
existing front end. This phase adds structured diagnostics, the C++17 backend
and CLI, a Windows build task, and a local VS Code extension. Implementation is
complete; final extension packaging and end-to-end checks are recorded below.
The parser/analyzer behavior is used where older prose conflicts with the
implemented grammar.

## High-level overview

The finished compiler will have two explicit modes:

- `.\phoenix.exe <file.px>` scans, parses, and semantically analyzes a Phoenix
  source file. It generates readable C++17 only when the combined front-end
  error count is zero, compiles that C++ with MinGW `g++`, and runs the resulting
  executable with stdin/stdout/stderr attached to the invoking terminal.
- `.\phoenix.exe --check <file.px>` runs only the front end, emits all
  diagnostics in a deterministic, parseable format, and exits non-zero if any
  front-end error exists. It must not write generated code, invoke `g++`, or
  execute a Phoenix program.

The local VS Code extension associates `.px` with Phoenix syntax highlighting
and configuration. On opening/switching to a `.px` document and on save, it
invokes `phoenix.exe --check` using `execFile`, converts diagnostics to VS Code
Problems, and never compiles or runs source automatically.

## Architecture and workflows

```mermaid
flowchart TD
    PX["Phoenix source (.px)"]
    Scan["PhoenixScanner"]
    Parse["PhoenixParser"]
    Sem["PhoenixSemanticAnalyzer"]
    Count["Aggregate front-end errors"]
    AST["Validated AST + inferred types + preserved scopes"]

    PX --> Scan --> Parse --> Sem --> Count
    Count -->|"totalErrors > 0"| Fail["Report errors; exit non-zero"]
    Count -->|"totalErrors = 0"| AST
    AST --> Gen["Code generator writes output.cpp"]
    Gen --> GPP["g++ -std=c++17"]
    GPP -->|"compile failed"| BuildFail["Report compiler failure; do not run"]
    GPP -->|"compile succeeded"| Run["Run output.exe; inherit terminal stdin/stdout"]

    PX -. "phoenix.exe --check <file.px>" .-> Check["Scanner -> parser -> semantic analysis"]
    Check --> Diag["<file>:<line>:<col>: error: <message>"]
    Diag --> Exit["Exit 0 if no errors; otherwise non-zero"]

    Save["VS Code open/switch/save .px"] --> Ext["Phoenix extension"]
    Ext --> Exec["execFile(phoenix.exe, ['--check', filePath])"]
    Exec --> ParseDiag["Parse diagnostic lines and exit status"]
    ParseDiag --> Problems["One diagnostic collection -> Problems / squiggles"]
    Problems -. "No code generation, compiler invocation, or execution" .-> Check
```

## Implementation approach and technical decisions

### Phase 1 — Resolve specification ambiguities

For unresolved details, use the current parser/analyzer as the baseline and the
explicit runtime choices in the final section below. The implementation does
not add syntax that the parser does not accept.

### Phase 2 — Diagnostics and CLI

- Keep the front-end's existing error discovery and recovery. A shared
  diagnostic representation carries scanner, parser, and semantic errors so
  they can be rendered in human-readable run mode or check mode.
- `--check` will print one diagnostic per line, to stderr, in this exact
  one-based format:
  `<file>:<line>:<col>: error: <message>`
- Escape or normalize embedded newlines in messages so one diagnostic always
  occupies one output line. Use a greedy file-path part when the extension
  parses lines, because Windows paths contain drive-letter colons.
- Suppress front-end summaries in both modes; run mode prints the original
  error details to stderr, while `--check` emits only parseable diagnostic
  lines.
- Aggregate scanner, parser, and semantic error counts. Continue the existing
  front-end reporting/recovery behavior, but never invoke code generation
  unless `totalErrors == 0`.
- Argument forms: `phoenix.exe <file.px>` and
  `phoenix.exe --check <file.px>`. Invalid/missing/extra arguments produce
  usage text and non-zero status.
- Preserve `g++` lookup through `PATH`. Construct the compiler command with
  double-quoted paths, correctly escape Windows command-line quotes/backslashes,
  and check the `std::system` result before running anything. Run the generated
  executable by its Windows path (for example, `".\output.exe"`), never
  `./output.exe`. Use synchronous `std::system` execution so normal terminal
  streams remain inherited.
- Generated artifact location: overwrite `output.cpp` and `output.exe` in the
  input `.px` file's parent directory. Fixed names are easy to inspect but
  concurrent compilations in the same directory can collide.

### Phase 3 — C++17 code generation

- The generator accepts the successfully checked `ProgramNode` and semantic
  information retained on AST nodes and the preserved scope tree.
- Generate readable, consistently indented C++17 through `std::ofstream`;
  verify the stream opened and report write/flush failures explicitly.
- Map identifiers to generated names that are valid and non-reserved in C++,
  rather than emitting Phoenix names beginning with `_` directly at namespace
  scope.
- Emit routine prototypes before definitions so mutually recursive calls work.
- Map lists to nested `std::vector` values and use C++ expressions for the
  validated arithmetic, comparisons, boolean operators, and indexing. Do not
  inject bounds checks, division-by-zero checks, or other runtime assertions.
- `Show` writes one value and a newline; nested vectors use `[item, item]` and
  booleans print as `True`/`False`. Input uses whitespace-delimited C++ stream
  extraction. The selected details and limitations are listed below.

### Phase 4 — VS Code build task

- A Windows `process` task invokes `g++` with `-std=c++17`, diagnostics
  flags, and an explicit source list. The only translation unit currently
  needed is `parser\main.cpp`: `parser\parser.h` includes
  `scanner\scanner.cpp` directly.
- It produces root `phoenix.exe` and uses `"problemMatcher": ["$gcc"]`.
- Avoid shell chaining; keep task arguments individually represented in the
  task configuration.

### Phase 5 — Local VS Code extension

- `vscode-phoenix/package.json` contributes the `phoenix` language for `.px`,
  its TextMate grammar and language configuration, and the `phoenix.compilerPath`
  setting.
- If `phoenix.compilerPath` is unset/empty, resolve `phoenix.exe` from the
  workspace folder containing the document (workspace root for the normal
  single-folder case). If it is set, use the configured path; document that an
  absolute executable path is the fallback when the compiler is outside the
  workspace.
- The extension uses one lifetime-long `vscode.languages.createDiagnosticCollection("phoenix")`.
  Recheck on save and on opening/activating a `.px` document. Use
  `child_process.execFile` with separate executable/argument values (no shell),
  map one-based line/column to zero-based `vscode.Range`, and replace/clear
  diagnostics on each result.
- Treat a non-zero check exit as diagnostics, not an `execFile` crash. Handle
  a missing/unlaunchable compiler with a clear notification. Never run default
  compile mode from an editor event.
- Build the TypeScript extension, package locally, and verify the resulting
  `.vsix`. No LSP server and no SVG icon.

### Phase 6 — End-to-end verification and hygiene

- Verify compiler/task builds, valid source behavior, readable generated
  C++, compiler failure handling, all front-end diagnostics, check-mode
  no-side-effects, extension diagnostics/clearing, and VSIX package contents.
- Retain the `.px` source files and generated `output.cpp` during manual
  verification for inspection. `*.exe` is already ignored by the repository;
  update `.gitignore` for generated `output.cpp`, extension `node_modules`, and
  TypeScript build output as appropriate.
- Do not change unrelated scanner/parser/analyzer behavior, add caching, create
  object-file caches, or add generated runtime assertions.

## Phoenix-to-C++ mapping

Mappings below follow the AST definitions in `parser\ast.h`, types and
scoping in `parser\symbol_table.h`, and validation in
`parser\semantic.h`. Generated identifiers are mangled away from C++'s
reserved leading-underscore namespace. `Integer` is signed 32-bit and is
range-checked semantically, including the valid minimum negative literal.

| Phoenix AST/type/rule | Proposed C++17 representation | Notes and constraints |
|---|---|---|
| `ProgramNode`, `RoutineDeclNode` | C++ translation unit; routine prototypes followed by definitions; generated C++ `main()` calls Phoenix `_main` | Run mode requires `_main` with no parameters and `Nothing` return. `--check` checks the front end but does not require an entry routine. |
| `Integer` / `LiteralKind::INT` | `std::int32_t` | Positive literals outside the signed 32-bit range are semantic errors; unary `-2147483648` is accepted. |
| `Float` / `LiteralKind::FLOAT` | `double` | Matches 64-bit IEEE description. |
| `Bool` / bool literals | `bool`, `true`, `false` | Conditions and logical operands must be Bool; integer truthiness described in prose is not implemented. |
| `String` / string literal | `std::string` | Scanner retains escape spelling. Generated literals preserve C++-compatible escape sequences and escape raw control characters. |
| `Nothing` | `void` return type | Analyzer prohibits it as variable, parameter, or list element. |
| `List[T]`, nested list types | `std::vector<T>` recursively | Empty list literals require a list-typed context. No runtime bounds checks. |
| `LiteralExpr` | C++ literal, with escaped string content | Existing scanner does not define a separate Phoenix escape table; C++-compatible sequences retain their conventional meaning. |
| `VarExpr` | Resolved local/parameter/generated global routine name | Use resolved symbol/scope metadata; generated names avoid C++ reserved underscore identifiers. |
| `UnaryExpr` | `-x`, `!x` | Analyzer only permits numeric negation and Bool not. |
| `BinaryExpr` arithmetic | `+`, `-`, `*`, `/` | Analyzer permits numeric operands; result is Float when either operand is Float, otherwise Integer. |
| `BinaryExpr` comparisons | `==`, `!=`, `<`, `<=`, `>`, `>=` | Relational operators require numeric operands; equality permits compatible non-Nothing types (including lists). |
| `BinaryExpr` logical | `&&`, `||` | Both operands must be Bool; C++ short-circuit behavior is the proposed mapping. |
| `CallExpr`, `CallStmt` | Generated routine invocation | Analyzer checks symbol kind, argument count/types, and rejects `Nothing` call expressions. |
| `IndexExpr`; indexed `AssignStmt`/`InputStmt` | `container[index]...` | Index type must be Integer; no injected range checks. |
| `ListLiteralExpr` | `std::vector` initializer list | Nested literal types are recursively inferred/checked. |
| `InputExpr` | `phoenixRead<T>()` with `std::cin` extraction | Unannotated expression defaults to String in analysis. Input is whitespace-delimited; extraction failure follows `std::istream` fail-state behavior. |
| `InputStmt` | Assign `phoenixRead<T>()` to a scalar or indexed list element | Whole-list input is rejected. No prompt is inserted; extraction failure follows stream behavior. |
| `ShowStmt` | Write one value and `'\n'` to `std::cout` | Lists render recursively as `[item, item]`, strings without quotes, and booleans as `True`/`False`; `Nothing` is rejected. |
| `VarDeclStmt` | Local C++ declaration; `const` for `Const` | `Let` and omitted-`Let` declarations are mutable. The written spec promises zero/default initialization, while semantic analysis rejects a read before initialization. |
| `AssignStmt` | Scalar or indexed assignment | Constants and their list elements cannot be modified. Integer-to-Float widening is allowed by semantic analysis. |
| `BlockStmt`, saved `Scope*` | Braced C++ block and lexical symbol scope | Routine body shares the routine scope with parameters; branch/loop bodies have nested scopes; ForLoop header has its own scope. Standalone local blocks are prose-only and remain unsupported by the parser. |
| `CheckStmt` branches | `if` / `else if` / `else` | Conditions are Bool under current analyzer rules. |
| `WhileStmt` | `while` | Bool condition; body has a nested scope. |
| `ForStmt` | C++ `for` header/body | Header supports a declaration or assignment, a required condition, and an assignment update. Header variable scope is preserved in AST scope metadata. |
| `MulticaseStmt`, `WhenClause` | Evaluate selector once into a temporary, then generate an `if`/`else if`/`else` chain | Supports all analyzer-accepted scalar selector types, including String and Float, without switch-type restrictions or fallthrough. |
| `HaltStmt`, `SkipStmt` | `break`, `continue` | Analyzer allows these only inside a loop; C++ control targets the nearest enclosing loop. |
| `ReturnStmt` | `return [expr]` | Return type checked; non-Nothing routines are conservatively checked for return on all paths. |

## Files added or changed

### New files and generated local artifacts

| Path | Purpose |
|---|---|
| `parser\diagnostic.h` | Shared source-located diagnostic representation for scanner, parser, analyzer, CLI, and extension output. |
| `parser\codegen.h` | AST-to-readable-C++17 code generator. |
| `.vscode\tasks.json` | Explicit-source MinGW build task for `phoenix.exe`. |
| `vscode-phoenix\` | Self-contained local VS Code extension project. |
| `vscode-phoenix\package.json` | Extension manifest, language contributions, compiler-path setting, and build scripts/dependencies. |
| `vscode-phoenix\package-lock.json` | Locked extension toolchain dependency versions, generated by npm. |
| `vscode-phoenix\tsconfig.json` | TypeScript compiler configuration. |
| `vscode-phoenix\.vscodeignore` | Controls files included/excluded from the local VSIX package. |
| `vscode-phoenix\language-configuration.json` | Phoenix comment delimiters, brackets, autoclosing, folding, and indentation behavior. |
| `vscode-phoenix\syntaxes\phoenix.tmLanguage.json` | TextMate syntax highlighting derived from actual scanner/parser syntax. |
| `vscode-phoenix\src\extension.ts` | Check-mode invocation and lifecycle-long Problems diagnostic collection. |
| `vscode-phoenix\out\extension.js` | Compiled extension entry point produced by the TypeScript build. |
| `vscode-phoenix\phoenix-0.1.0.vsix` | Locally packaged extension archive produced and verified by `vsce`. |

### Existing files to modify

| Path | Purpose of change |
|---|---|
| `roadmap.md` | Record the implemented architecture, runtime assumptions, file plan, commands, and verification. |
| `parser\main.cpp` | Implement CLI modes, diagnostics rendering, generation, g++ invocation, and execution. |
| `parser\parser.h` | Expose parse diagnostics and suppress summaries when requested, preserving recovery. |
| `parser\semantic.h` | Expose semantic diagnostics, preserve scopes, enforce 32-bit Integer literal range, and allow quiet analysis. |
| `scanner\scanner.cpp` | Collect lexical diagnostics instead of printing them during scanning. |
| `.gitignore` | Ignore generated `output.cpp`, extension dependencies/build output, in addition to the existing `/build` and `*.exe` rules. |
| `README.md` | Document compiler CLI, check format, artifact placement, and extension packaging/install. |

The scanner implementation is included from `parser\parser.h`; therefore the
VS Code compiler task's explicit C++ translation-unit list is just
`parser\main.cpp`, not a wildcard and not a second compilation of
`scanner\scanner.cpp`.

## Build, run, check, and package commands

Run these in PowerShell from the repository root. Commands are separate; no
PowerShell `&&` chaining is used.

```powershell
g++ -std=c++17 -Wall -Wextra -pedantic .\parser\main.cpp -o .\phoenix.exe
.\phoenix.exe .\test.px
.\phoenix.exe --check .\parser\sem_test.px
```

The VS Code build task will use `g++` with the explicit source argument
`.\parser\main.cpp`, `-std=c++17`, and output `.\phoenix.exe`; it will use
`"$gcc"` as the problem matcher. It will not use `*.cpp`.

Extension development and local packaging:

```powershell
Set-Location .\vscode-phoenix
npm install
npm run compile
npx @vscode/vsce package --out phoenix-0.1.0.vsix
python -c "import zipfile; z=zipfile.ZipFile(r'.\phoenix-0.1.0.vsix'); assert z.testzip() is None; print('VSIX ZIP integrity OK')"
code --install-extension .\phoenix-0.1.0.vsix
```

Alternatively, in VS Code use **Extensions: Install from VSIX...** and select
`vscode-phoenix\phoenix-0.1.0.vsix`. If the archive's package version changes,
use the generated VSIX filename in the validation/install commands. The
installed `@vscode/vsce` 3.9.2 does not provide the requested `verify`
subcommand; offline ZIP integrity and package-content checks are used instead.

## Verification plan

1. **Compiler build:** `g++ -std=c++17 -Wall -Wextra -pedantic
   .\parser\main.cpp -o .\phoenix.exe` succeeds without warnings after fixing
   signed/unsigned scanner index comparisons. The VS Code build task was also
   run successfully.
2. **Generated C++:** The root sample and an additional temporary program
   exercising nested lists, routine calls, declarations, assignments,
   `Check`/`CheckIf`/`Otherwise`, loops, `Multicase`, input, output, operators,
   and returns compiled and ran with expected output.
3. **Check mode:** Valid source returned zero and created/updated no output
   artifacts. Syntax, lexical, semantic, and 32-bit range errors produced
   one-based `<file>:<line>:<col>: error: <message>` diagnostics and non-zero
   status.
4. **Codegen gate:** A semantic error did not overwrite the previously
   generated `output.cpp`. A failing `g++` stub returned non-zero and confirmed
   that a stale `output.exe` was not run.
5. **Paths:** Run and check modes worked with a source path containing spaces;
   output files were written beside that source.
6. **Extension:** TypeScript compilation and VSIX packaging succeeded. The
   archive contains the extension manifest, language configuration, grammar,
   and compiled extension; Python `zipfile` reports valid ZIP integrity. The
   installed `vsce` has no `verify` command, so the exact requested VSIX
   verification command is unavailable.
7. **Still worth manual VS Code validation:** Install the local VSIX and check
   actual Problems-panel squiggles/clearing, switching between `.px` documents,
   missing-compiler notification, and integrated-terminal behavior. The
   extension code uses `execFile` and one diagnostic collection; packaging and
   compilation alone do not exercise the VS Code host.

## Chosen behavior and known limitations

- **Entry routine:** Run mode requires `Routine _main{} -> Nothing`; generated
  C++ `main()` calls it. `--check` validates only front-end semantics and does
  not require an entry routine. This follows the runnable sample convention;
  the grammar itself permits library-only files.
- **Boolean conditions:** Follow the analyzer: conditions and `AND`/`OR`
  operands must be Bool. Integer truthiness is not enabled. The analyzer now
  rejects Integer literals outside signed 32-bit range, with
  `-2147483648` supported.
- **Standalone blocks:** Not implemented because the parser does not accept
  them. Extension highlighting follows actual scanner/parser syntax, not the
  prose-only standalone-block example.
- **I/O:** `Show` prints one value plus newline; booleans use `True`/`False`;
  vectors use bracket/comma formatting. `Input` uses whitespace-delimited
  `std::cin` extraction with no prompt; failed extraction leaves the stream's
  fail state set.
- **Strings:** Preserve C++-compatible escape spellings already retained by
  the scanner; raw control characters are escaped for generated C++.
- **Multicase:** Evaluate the selector once and use an `if` chain so String and
  Float selectors work without C++ `switch` limitations.
- **Artifacts:** Use fixed `output.cpp` and `output.exe` beside the input
  source, overwriting them on successful generation/compilation. Concurrent
  invocations in the same folder can contend for these names.
- **Historical docs:** The old README prose and `build\lang-rules.md` describe
  a different syntax. The current scanner, parser, `parser\readme.md`, and
  `phoenix_language_specs.md` determine implemented grammar/highlighting.
- **VSIX verification:** `@vscode/vsce` 3.9.2 supports packaging and signature
  verification but does not have a general `verify <archive>` command. Use the
  offline ZIP check plus inspection of required archive entries; do not report
  the unavailable subcommand as successful.
