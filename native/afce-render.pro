TEMPLATE = app
TARGET = afce-render
QT += core widgets xml svg
CONFIG += console release
CONFIG -= app_bundle

include(../parsers.pri)
INCLUDEPATH += ..
SOURCES += main.cpp ../codeimport.cpp ../zvflowchart.cpp ../qflowchartstyle.cpp
HEADERS += ../afcepaths.h ../codeimport.h ../zvflowchart.h ../qflowchartstyle.h

OBJECTS_DIR = build
MOC_DIR = build
DESTDIR = $$OUT_PWD/release

# Use the exact same captions and diagnostics as the GUI, even in a standalone build.
TRANSLATIONS = ../locale/afce_ru_RU.ts
mkpath($$DESTDIR/locale)
ru.input = TRANSLATIONS
ru.output = $$DESTDIR/locale/${QMAKE_FILE_BASE}.qm
ru.commands = $$shell_quote($$[QT_INSTALL_BINS]/lrelease) ${QMAKE_FILE_IN} -qm ${QMAKE_FILE_OUT}
ru.CONFIG += no_link target_predeps
QMAKE_EXTRA_COMPILERS += ru
