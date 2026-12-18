PARSER_ROOT = $$PWD/.deps
!exists($$PARSER_ROOT/tree-sitter/lib/src/lib.c): error(Run python tools/fetch_parsers.py before qmake)
INCLUDEPATH += $$PARSER_ROOT/tree-sitter/lib/include $$PARSER_ROOT/tree-sitter/lib/src
SOURCES += $$PARSER_ROOT/tree-sitter/lib/src/lib.c
GRAMMARS = cpp python javascript
for(lang, GRAMMARS) {
    SOURCES += $$PARSER_ROOT/tree-sitter-$$lang/src/tree-sitter-$$lang-parser.c \
               $$PARSER_ROOT/tree-sitter-$$lang/src/tree-sitter-$$lang-scanner.c
}
CONFIG += c++14
gcc: QMAKE_CFLAGS += -std=gnu11
msvc: QMAKE_CXXFLAGS += /utf-8
