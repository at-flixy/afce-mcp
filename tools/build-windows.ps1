# Run from a Qt 5.15 x64 MinGW shell, with Python 3.12 available.
param([int]$Jobs = 4, [string]$Output = "outputs")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $root
try {
    & python tools/fetch_parsers.py
    if ($LASTEXITCODE) { throw "Parser setup failed" }
    foreach ($name in "build", "native", "tests") {
        $dir = New-Item -ItemType Directory -Force -Path ".local/$name"
        Push-Location -LiteralPath $dir.FullName
        try {
            $project = if ($name -eq "native") { "../../native/afce-render.pro" } else { "../../afce.pro" }
            $options = @("CONFIG+=release")
            if ($name -eq "tests") { $options += "CONFIG+=afce_tests" }
            & qmake $project @options
            if ($LASTEXITCODE) { throw "qmake failed for $name" }
            & mingw32-make "-j$Jobs" -f Makefile.Release
            if ($LASTEXITCODE) { throw "Compilation failed for $name" }
            if ($name -eq "tests") {
                Copy-Item -LiteralPath locale,../../generators,../../help -Destination release -Recurse -Force
                & ./release/afce_tests.exe -o qt-tests.txt,txt
                $failed = $LASTEXITCODE
                Get-Content -LiteralPath qt-tests.txt -Encoding UTF8
                if ($failed) { throw "Qt tests failed" }
            }
        } finally { Pop-Location }
    }
    & ./tools/package.ps1 -Output $Output
    & ./tools/package-mcp.ps1 -Output $Output
} finally { Pop-Location }
