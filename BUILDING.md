# Build AFCE from source

This project uses qmake, Qt 5.15 (Core, Gui, Svg, Xml, Widgets, PrintSupport, Test and lrelease), a C11 compiler and a C++14 compiler. The [CI matrix](.github/workflows/build.yml) builds for Windows x64 and for macOS on Apple Silicon and Intel. Use a separate, clean checkout for a release so the package cannot pick up older build files. Build scripts write to `.local/`, `.deps/` and `outputs/`.

Python 3.12 is used in CI. `tools/fetch_parsers.py` fetches four pinned Tree-sitter archives and checks their SHA-256 digests before extracting sources into `.deps/`. Pre-populated archives can be reused offline. Python is optional for end users who only run the editor.

## Windows x64

In a PowerShell session with Qt 5.15.2 MinGW x64 and its matching MinGW 8.1 x64 tools available, check the toolchain, build the editor, renderer and Qt tests, and package both ZIPs.

```powershell
qmake -v
g++ --version
mingw32-make --version
.\tools\build-windows.ps1
```

The workflow shows how to install the same toolchain with aqtinstall. The build script compiles the editor and test target in separate directories. To rebuild only the ZIPs after changing documentation or the Python server, run `.\tools\package.ps1` followed by `.\tools\package-mcp.ps1` using the same environment.

* `outputs/AFCE-Windows-x64.zip` contains the desktop editor, its Qt dependencies, translations, examples, generators, help and licenses.
* `outputs/AFCE-MCP-Windows-x64.zip` additionally contains the renderer, Python server and installer.

To extract the package for smoke tests, use

```powershell
Expand-Archive outputs/AFCE-MCP-Windows-x64.zip ".local/Extracted package"
```

## macOS

Use a native Terminal on macOS 15, Xcode with the macOS SDK selected, and Python 3.12. Install Qt for your architecture or use a compatible Qt 5.15 installation containing qmake, lrelease, the offscreen platform plug-in and macdeployqt. The [Homebrew Qt 5 formula](https://formulae.brew.sh/formula/qt@5) is deprecated. Building with Qt 6 is currently unsupported.

Apple Silicon

```bash
brew install qt@5
export PATH="$(brew --prefix qt@5)/bin:$PATH"
```

Intel (from the checkout root)

```bash
python3 -m venv .local/aqt
.local/aqt/bin/python -m pip install aqtinstall==3.3.0
.local/aqt/bin/python -m aqt install-qt mac desktop 5.15.2 clang_64 -O .local/Qt --archives qtbase qtsvg qttools qttranslations qtmacextras
export PATH="$PWD/.local/Qt/5.15.2/clang_64/bin:$PATH"
```

Build and extract on either architecture

```bash
qmake -v
python3 tools/fetch_parsers.py
bash tools/package-macos.sh
ditto -x -k "outputs/AFCE-MCP-macOS-$(uname -m).zip" ".local/Extracted package"
codesign --verify --deep --strict ".local/Extracted package/AFCE-MCP/afce.app"
```

Each machine builds one architecture (`arm64` or `x86_64`). The script runs QtTest, builds the GUI, places the MCP renderer in `afce.app/Contents/MacOS`, deploys the Qt frameworks and checks linked libraries. It applies an ad hoc signature for local execution. This does not provide Apple notarization or a Developer ID signature. Retain framework symlinks and executable permissions when unpacking or moving the application. Use Finder or `ditto` on macOS.

## Integration tests

Create a virtual environment and run the actual MCP client against an extracted package with the native renderer. These tests require no AI credentials, do not modify existing client registrations, and write diagrams to a temporary folder.

Windows PowerShell

```powershell
python -m venv .local/mcp-tests
.\.local\mcp-tests\Scripts\python.exe -m pip install -r mcp/requirements.txt
.\.local\mcp-tests\Scripts\python.exe -I -X utf8 tests/mcp_test.py --bundle ".local/Extracted package/AFCE-MCP"
```

macOS

```bash
python3 -m venv .local/mcp-tests
.local/mcp-tests/bin/python -m pip install -r mcp/requirements.txt
.local/mcp-tests/bin/python -I -X utf8 tests/mcp_test.py --bundle ".local/Extracted package/AFCE-MCP"
```

The suite covers tool discovery, previews, read-only cases in tests/mcp-evaluation.xml, error handling, pagination, output formats, the common exit and non-execution of supplied code. The Qt suite tests import, rendering and editor interactions. Its clipboard test uses the in-memory clipboard provided by the Qt offscreen plug-in. Set `AFCE_CAPTURE_DIR` before running QtTest to capture screenshots and exported files.

For client setup and a first prompt see [MCP.md](mcp/MCP.md).

## Linux

The original qmake install targets remain available. Linux packaging and MCP installation are outside the tested release matrix. With Qt 5.15 development packages and qttools5-dev-tools, run `python3 tools/fetch_parsers.py`, `qmake afce.pro`, `make` and optionally `make install INSTALL_ROOT=/path/to/staging`. You may also open afce.pro in Qt Creator after fetching the parsers.
