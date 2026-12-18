param([string]$Native = ".local/native", [string]$Output = "outputs")
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$desktop = Join-Path $Output "AFCE"
$bundle = Join-Path $Output "AFCE-MCP"
if (-not (Test-Path -LiteralPath (Join-Path $desktop "afce.exe"))) { throw "Build and package AFCE first." }
New-Item -ItemType Directory -Force -Path $bundle | Out-Null
Get-ChildItem -LiteralPath $desktop | Copy-Item -Destination $bundle -Recurse -Force
Copy-Item -LiteralPath (Join-Path $Native "release/afce-render.exe") -Destination $bundle -Force
foreach ($file in "afce_mcp.py", "requirements.txt", "install.ps1", "register.py", "MCP.md") {
    Copy-Item -LiteralPath (Join-Path $root "mcp/$file") -Destination $bundle -Force
}
Compress-Archive -LiteralPath $bundle -DestinationPath (Join-Path $Output "AFCE-MCP-Windows-x64.zip") -Force
