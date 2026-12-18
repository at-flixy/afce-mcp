# Run from an unpacked AFCE-MCP bundle. Keep the original positional arguments.
param(
    [string]$Workspace = $PSScriptRoot,
    [string]$Output = (Join-Path $Workspace "outputs\flowcharts"),
    [ValidateSet("codex", "claude")][string]$Client = "codex"
)
$ErrorActionPreference = "Stop"
$python = if ($env:PYTHON) { $env:PYTHON } else { "python" }
& $python -I -X utf8 (Join-Path $PSScriptRoot "register.py") --client $Client.ToLowerInvariant() --workspace $Workspace --output $Output
if ($LASTEXITCODE -ne 0) { throw "AFCE MCP setup failed. See the error above." }
