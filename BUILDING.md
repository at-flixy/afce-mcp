How to build AFCE?
==================

This edition was tested on Windows x64 with Qt 5.15.2, qmake and MinGW.
The original Linux and macOS instructions below are unverified for the importer.

Requirements
------------
* C++14 and C11 compilers, make
* Qt 5.15 including QtGui, QtSvg, QtXml, QtWidgets, QtPrintSupport and lrelease
* Python 3.9+ at build time. Run `python tools/fetch_parsers.py` in
  the source root before qmake. It downloads and verifies four pinned
  source archives under .deps. A populated .deps can be reused offline.
  The application runs without Python or network access.

Windows x64
-----------
Use a Qt 5.15 MinGW x64 environment with qmake, g++ and mingw32-make on PATH.
In PowerShell at the root of this checkout, run

    python tools/fetch_parsers.py
    New-Item -ItemType Directory -Force .local/build
    Push-Location .local/build
    qmake ../../afce.pro CONFIG+=release
    mingw32-make -j4 -f Makefile.Release
    Pop-Location
    ./tools/package.ps1
    ./outputs/AFCE/afce.exe

The packaging script creates outputs/AFCE-Windows-x64.zip and copies the
runtime libraries, translations, generators, help, licenses and examples.
Use an empty output directory for a new distribution.

Tests
-----
With QtTest installed, from the same source root, run

    Push-Location .local/build
    qmake ../../afce.pro CONFIG+=release CONFIG+=afce_tests
    mingw32-make -j4 -f Makefile.Release
    Copy-Item -LiteralPath locale,../../generators,../../help -Destination release -Recurse -Force
    ./release/afce_tests.exe
    Pop-Location

Set AFCE_CAPTURE_DIR to capture the test screenshots, SVG and AFC file.
The clipboard shortcut test uses a separate Qt offscreen process. Ensure
the qoffscreen platform plugin is available in the Qt development kit.
Run qmake again without CONFIG+=afce_tests to return to the app target.

Local MCP server for Codex
--------------------------
After the Windows x64 desktop build and packaging, use the same Qt 5.15
environment and the same .deps to build the console helper and bundle.

    New-Item -ItemType Directory -Force .local/native
    Push-Location .local/native
    qmake ../../native/afce-render.pro CONFIG+=release
    mingw32-make -j4 -f Makefile.Release
    Pop-Location
    ./tools/package-mcp.ps1

The native process handles one JSON request from stdin and exits. The
Python MCP service runs over stdio and uses that process for all parsing
and drawing. The file outputs/AFCE-MCP-Windows-x64.zip contains both
the editor and the service. Follow [mcp/MCP.md](mcp/MCP.md) to register it.

To run local integration tests without changing any Codex settings, use
Python 3.12 in a throwaway environment and the packaged application.

    python -m venv .local/mcp-tests
    ./.local/mcp-tests/Scripts/python.exe -m pip install -r mcp/requirements.txt
    ./.local/mcp-tests/Scripts/python.exe -I -X utf8 tests/mcp_test.py --bundle outputs/AFCE-MCP

The suite calls the server with an SDK client. It checks the ten read-only
cases in tests/mcp-evaluation.xml, pagination, partial success, invalid
inputs, output formats and non-execution of supplied code.

Building in Linux
-----------------
* Install Qt 5.15 development packages and qttools5-dev-tools.
* Run `python3 tools/fetch_parsers.py` in the source root.
* `qmake` (or `qmake afce.pro`)
* `make`

Installation
------------
`make install`
or
`make install INSTALL_ROOT=dir`
if you want to install in the specific directory (dir).

Using Qt Creator
----------------
Also you can use Qt Creator. Just open afce.pro and build AFCE (`Ctrl+B`).

Creation Windows installer
--------------------------
There is `afce.nsi` file in the source files. This file can be compiled by Nullsoft Installation System (NSIS). You can correct some constants for your environment.

Building on MacOS X
------------------
Before building application be sure that XCode is installed. Then you can install Qt.
Correct version of `QMAKE_MAC_SDK` in `afce.pro`. Now you can build AFCE:

* qmake
* make

You should put folders `help`, `generators`, `locale` and `images` into `afce.app/Contents/MacOS`. To make a complete bundle run `macdeployqt afce.app`. This will populate the bundle with required files.
