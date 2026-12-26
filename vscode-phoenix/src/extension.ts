import { execFile } from 'child_process';
import * as fs from 'fs';
import * as path from 'path';
import * as vscode from 'vscode';

const diagnosticPattern = /^(.*):(\d+):(\d+): (error|warning): (.*)$/gm;

function isPhoenixDocument(document: vscode.TextDocument): boolean {
    return document.uri.scheme === 'file' &&
        path.extname(document.uri.fsPath).toLowerCase() === '.px';
}

function compilerPathFor(document: vscode.TextDocument): string | undefined {
    const workspace = vscode.workspace.getWorkspaceFolder(document.uri);
    const configuredPath = vscode.workspace
        .getConfiguration('phoenix', document.uri)
        .get<string>('compilerPath', '')
        .trim();

    if (configuredPath) {
        return path.isAbsolute(configuredPath)
            ? configuredPath
            : workspace
                ? path.resolve(workspace.uri.fsPath, configuredPath)
                : undefined;
    }

    return workspace
        ? path.join(workspace.uri.fsPath, 'phoenix.exe')
        : undefined;
}

function parseDiagnostics(output: string, uri: vscode.Uri): vscode.Diagnostic[] {
    const diagnostics: vscode.Diagnostic[] = [];
    diagnosticPattern.lastIndex = 0;
    let match: RegExpExecArray | null;
    while ((match = diagnosticPattern.exec(output)) !== null) {
        const line = Math.max(0, Number.parseInt(match[2], 10) - 1);
        const character = Math.max(0, Number.parseInt(match[3], 10) - 1);
        const range = new vscode.Range(
            new vscode.Position(line, character),
            new vscode.Position(line, character + 1)
        );
        const severity = match[4] === 'warning'
            ? vscode.DiagnosticSeverity.Warning
            : vscode.DiagnosticSeverity.Error;
        const diagnostic = new vscode.Diagnostic(range, match[5].trimEnd(), severity);
        diagnostic.source = 'Phoenix';
        diagnostics.push(diagnostic);
    }
    return diagnostics;
}

export function activate(context: vscode.ExtensionContext): void {
    const collection = vscode.languages.createDiagnosticCollection('phoenix');
    const activeChecks = new Map<string, number>();
    let checkSequence = 0;
    let lastMissingCompilerPath: string | undefined;

    const checkDocument = (document: vscode.TextDocument): void => {
        if (!isPhoenixDocument(document)) {
            return;
        }

        const key = document.uri.toString();
        const sequence = ++checkSequence;
        activeChecks.set(key, sequence);
        const compilerPath = compilerPathFor(document);
        if (!compilerPath) {
            collection.set(document.uri, []);
            void vscode.window.showErrorMessage(
                'Phoenix needs an open workspace folder or an absolute phoenix.compilerPath.'
            );
            return;
        }
        if (!fs.existsSync(compilerPath)) {
            collection.set(document.uri, []);
            if (lastMissingCompilerPath !== compilerPath) {
                lastMissingCompilerPath = compilerPath;
                void vscode.window.showErrorMessage(
                    `Phoenix compiler not found at "${compilerPath}". Build phoenix.exe or set phoenix.compilerPath to its absolute path.`
                );
            }
            return;
        }

        lastMissingCompilerPath = undefined;
        const workspace = vscode.workspace.getWorkspaceFolder(document.uri);
        execFile(
            compilerPath,
            ['--check', document.uri.fsPath],
            {
                cwd: workspace?.uri.fsPath,
                windowsHide: true,
                encoding: 'utf8',
                maxBuffer: 1024 * 1024
            },
            (error, stdout, stderr) => {
                if (activeChecks.get(key) !== sequence) {
                    return;
                }

                const output = `${stderr}${stderr && stdout ? '\n' : ''}${stdout}`;
                const diagnostics = parseDiagnostics(output, document.uri);
                collection.set(document.uri, diagnostics);

                if (error && diagnostics.length === 0) {
                    const processError = error as NodeJS.ErrnoException;
                    if (processError.code === 'ENOENT') {
                        if (lastMissingCompilerPath !== compilerPath) {
                            lastMissingCompilerPath = compilerPath;
                            void vscode.window.showErrorMessage(
                                `Unable to launch Phoenix compiler "${compilerPath}". Check phoenix.compilerPath and rebuild phoenix.exe.`
                            );
                        }
                    } else {
                        void vscode.window.showErrorMessage(
                            `Phoenix check failed: ${stderr.trim() || error.message}`
                        );
                    }
                }
            }
        );
    };

    context.subscriptions.push(
        collection,
        vscode.workspace.onDidOpenTextDocument(checkDocument),
        vscode.workspace.onDidSaveTextDocument(checkDocument),
        vscode.window.onDidChangeActiveTextEditor(editor => {
            if (editor) {
                checkDocument(editor.document);
            }
        }),
        vscode.workspace.onDidCloseTextDocument(document => {
            activeChecks.delete(document.uri.toString());
            collection.delete(document.uri);
        }),
        vscode.workspace.onDidChangeConfiguration(event => {
            if (event.affectsConfiguration('phoenix.compilerPath')) {
                lastMissingCompilerPath = undefined;
                const document = vscode.window.activeTextEditor?.document;
                if (document) {
                    checkDocument(document);
                }
            }
        })
    );

    for (const document of vscode.workspace.textDocuments) {
        checkDocument(document);
    }
}

export function deactivate(): void {}
