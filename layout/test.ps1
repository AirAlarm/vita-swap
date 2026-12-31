# Builds the layout code for this PC, tests it, and builds build\layout_tool.exe.
param(
    [string]$Tools = "$HOME\.local\vita-buildtools",
    [string]$Sqlite = "$HOME\.local\vita-buildtools\sqlite\sqlite-amalgamation-3550000"
)
$ErrorActionPreference = 'Stop'
$build = Join-Path $PSScriptRoot 'build'
$python = "$Tools\Scripts\python.exe"
New-Item -ItemType Directory -Force $build | Out-Null

function Invoke-Step([string]$Name, [scriptblock]$Command) {
    & $Command
    if ($LASTEXITCODE -ne 0) { throw "$Name failed with exit code $LASTEXITCODE" }
}

if (-not (Test-Path "$build\sqlite3.o")) {
    Invoke-Step 'SQLite' { & $python -m ziglang cc -O1 -fno-sanitize=undefined -c "$Sqlite\sqlite3.c" -o "$build\sqlite3.o" }
}
foreach ($program in 'test_layout', 'layout_tool') {
    Invoke-Step "Build $program" {
        & $python -m ziglang cc -std=gnu11 -g -Wall -Wextra "-I$Sqlite" "$PSScriptRoot\$program.c" `
            "$PSScriptRoot\layout.c" "$PSScriptRoot\memdb.c" "$build\sqlite3.o" -o "$build\$program.exe"
    }
}
Invoke-Step 'Test' { & "$build\test_layout.exe" }
