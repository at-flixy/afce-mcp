# Run from a Qt 5.15 MinGW x64 build environment after a release build.
param([string]$Build = ".local/build", [string]$Output = "outputs")

$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$buildDir = (Resolve-Path $Build).Path
$qt = (& qmake -query QT_INSTALL_PREFIX).Trim()
$mingw = Split-Path (Get-Command g++).Source
$bundle = Join-Path $Output "AFCE"
New-Item -ItemType Directory -Force -Path $bundle | Out-Null
$bundle = (Resolve-Path $bundle).Path

Copy-Item -LiteralPath (Join-Path $buildDir "release/afce.exe") -Destination $bundle -Force
foreach ($folder in "generators", "help", "examples") {
    Copy-Item -LiteralPath (Join-Path $root $folder) -Destination $bundle -Recurse -Force
}
Copy-Item -LiteralPath (Join-Path $buildDir "locale") -Destination $bundle -Recurse -Force
Copy-Item -LiteralPath (Join-Path $root "LICENSE"), (Join-Path $root "CODE-IMPORT.md") -Destination $bundle -Force

foreach ($lib in "Core", "Gui", "Widgets", "PrintSupport", "Svg", "Xml") {
    Copy-Item -LiteralPath (Join-Path $qt "bin/Qt5$lib.dll") -Destination $bundle -Force
}
foreach ($lib in "libwinpthread-1.dll", "libstdc++-6.dll", "libgcc_s_seh-1.dll") {
    Copy-Item -LiteralPath (Join-Path $mingw $lib) -Destination $bundle -Force
}
foreach ($plugin in "platforms/qwindows", "styles/qwindowsvistastyle", "printsupport/windowsprintersupport",
                     "iconengines/qsvgicon", "imageformats/qsvg", "imageformats/qico", "imageformats/qjpeg", "imageformats/qgif") {
    $folder = Join-Path $bundle (Split-Path $plugin)
    New-Item -ItemType Directory -Force -Path $folder | Out-Null
    Copy-Item -LiteralPath (Join-Path $qt "plugins/$plugin.dll") -Destination $folder -Force
}
Set-Content -LiteralPath (Join-Path $bundle 'qt.conf') -Encoding ascii -Value "[Paths]", "Prefix=.", "Plugins=."
$notices = Join-Path $bundle "licenses"
New-Item -ItemType Directory -Force -Path $notices | Out-Null
Copy-Item -LiteralPath (Join-Path $root "THIRD-PARTY.md") -Destination $bundle -Force
Get-ChildItem -LiteralPath (Join-Path $root "licenses") -File -Filter "*.txt" | Copy-Item -Destination $notices -Force
foreach ($name in "tree-sitter", "tree-sitter-cpp", "tree-sitter-python", "tree-sitter-javascript") {
    Copy-Item -LiteralPath (Join-Path $root ".deps/$name/LICENSE") -Destination (Join-Path $notices "$name.txt") -Force
}
Copy-Item -LiteralPath (Join-Path $root ".deps/tree-sitter/lib/src/unicode/LICENSE") -Destination (Join-Path $notices "unicode.txt") -Force
Compress-Archive -LiteralPath $bundle -DestinationPath (Join-Path $Output "AFCE-Windows-x64.zip") -Force
