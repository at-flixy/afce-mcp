# Third-party software

AFCE MCP extends [Algorithm Flowchart Editor by Victor Zinkevich and contributors](https://github.com/viktor-zin/afce/tree/c008e197b00487982394d2465628677148b2dd5a). The editor, code importer, native renderer and MCP integration in this distribution use GNU GPL v3. See [LICENSE](LICENSE). Source code, including the build scripts and the revisions matching released binaries, is available from [at-flixy/afce-mcp](https://github.com/at-flixy/afce-mcp/releases).

## Qt

The application dynamically links Qt 5.15 (The Qt Company Ltd and other contributors) under the GNU Lesser General Public License v3. The license texts are in [licenses/Qt-LGPL-3.0.txt](licenses/Qt-LGPL-3.0.txt) and [LICENSE](LICENSE). Compatible replacements of the shared Qt libraries can be used. The application may be rebuilt against modified Qt libraries. See BUILDING.md in the source tree.

* Windows and Intel macOS packages use Qt 5.15.2 (MinGW and Clang respectively). [Qt 5.15.2 source archive, including third-party code and notices](https://download.qt.io/archive/qt/5.15/5.15.2/single/qt-everywhere-src-5.15.2.tar.xz).
* Apple Silicon packages use the Homebrew [qt@5 formula](https://formulae.brew.sh/formula/qt@5). See licenses/Homebrew for the formula, Qt version and bundled dependencies. Qt source releases are in the [Qt 5.15 archive](https://download.qt.io/archive/qt/5.15/). Both macOS bundles use a local signature. After replacing libraries, sign the modified application again.

## Parser

[Tree-sitter](https://github.com/tree-sitter/tree-sitter) and the [C++](https://github.com/tree-sitter/tree-sitter-cpp), [Python](https://github.com/tree-sitter/tree-sitter-python) and [JavaScript](https://github.com/tree-sitter/tree-sitter-javascript) grammars are compiled into the application. The source revisions, retrieval instructions and checksums are in tools/fetch_parsers.py. The binary distributions include the upstream MIT notices and Unicode license in the licenses directory.

## Windows runtime

The Windows package includes shared MinGW-w64 runtime libraries. See [MinGW-w64](licenses/MinGW-w64.txt), [winpthreads](licenses/winpthreads.txt), the [GCC Runtime Library Exception](licenses/GCC-Runtime-Library-Exception.txt) and [GPL v3](LICENSE). Sources are available from [MinGW-w64](https://www.mingw-w64.org/downloads/) and [GCC](https://gcc.gnu.org/releases.html).

## Python packages

The optional installer downloads the [MCP Python SDK](https://github.com/modelcontextprotocol/python-sdk), [Pydantic](https://github.com/pydantic/pydantic), [pydantic-settings](https://github.com/pydantic/pydantic-settings) and their dependencies from PyPI into an isolated environment. Their individual licenses accompany the installed packages.
