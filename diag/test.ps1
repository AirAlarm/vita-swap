# Tests the diagnostic report on this PC. The report itself is part of the VitaSwap app.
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
    Invoke-Step 'SQLite for the test' { & $python -m ziglang cc -O1 -fno-sanitize=undefined -c "$Sqlite\sqlite3.c" -o "$build\sqlite3.o" }
}
Invoke-Step 'Test build' {
    & $python -m ziglang cc -std=gnu11 -g -Wall -Wextra "-I$Sqlite" "$PSScriptRoot\test_report.c" `
        "$PSScriptRoot\report.c" "$PSScriptRoot\memvfs.c" "$build\sqlite3.o" -o "$build\test_report.exe"
}
Invoke-Step 'Test' { & "$build\test_report.exe" }
