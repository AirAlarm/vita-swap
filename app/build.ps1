# Tests everything that runs on a PC, then builds build\VitaSwap.vpk.
param(
    [string]$Sdk = "$HOME\.local\vitasdk",
    [string]$Tools = "$HOME\.local\vita-buildtools",
    [string]$Sqlite = "$HOME\.local\vita-buildtools\sqlite\sqlite-amalgamation-3550000"
)
$ErrorActionPreference = 'Stop'
$build = Join-Path $PSScriptRoot 'build'
$env:VITASDK = $Sdk -replace '\\', '/'
$env:PATH = "$Sdk\bin;$Tools\Scripts;$env:PATH"
New-Item -ItemType Directory -Force $build | Out-Null

function Invoke-Step([string]$Name, [scriptblock]$Command) {
    & $Command
    if ($LASTEXITCODE -ne 0) { throw "$Name failed with exit code $LASTEXITCODE" }
}

& "$PSScriptRoot\..\layout\test.ps1" -Tools $Tools -Sqlite $Sqlite
& "$PSScriptRoot\..\diag\test.ps1" -Tools $Tools -Sqlite $Sqlite
Invoke-Step 'Test build' {
    & "$Tools\Scripts\python.exe" -m ziglang cc -std=gnu11 -g -Wall -Wextra "$PSScriptRoot\test_app.c" `
        "$PSScriptRoot\config.c" -o "$build\test_app.exe"
}
Invoke-Step 'Test' { & "$build\test_app.exe" }
Invoke-Step 'Startup test build' {
    & "$Tools\Scripts\python.exe" -m ziglang cc -std=gnu11 -g -Wall -Wextra -Werror "$PSScriptRoot\test_probe.c" `
        -o "$build\test_probe.exe"
}
Invoke-Step 'Startup test' { & "$build\test_probe.exe" }
Invoke-Step 'Screen test build' {
    & "$Tools\Scripts\python.exe" -m ziglang cc -std=gnu11 -g -Wall -Wextra "$PSScriptRoot\preview.c" `
        "$PSScriptRoot\ui.c" -o "$build\preview.exe"
}
Invoke-Step 'Screen test' { & "$build\preview.exe" $build }
Invoke-Step 'Configure' {
    & "$Tools\Scripts\cmake.exe" -S $PSScriptRoot -B "$build\vita" -G Ninja "-DSQLITE_INCLUDE=$($Sqlite -replace '\\', '/')"
}
Invoke-Step 'Vita build' { & "$Tools\Scripts\cmake.exe" --build "$build\vita" }
Copy-Item "$build\vita\VitaSwap.vpk" "$build\VitaSwap.vpk" -Force
Get-FileHash "$build\VitaSwap.vpk" | Format-List Hash, Path
