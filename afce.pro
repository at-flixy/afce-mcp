TEMPLATE = app
TARGET = afce
include(parsers.pri)
VERSION = 0.9.9-alpha

  system(echo $$VERSION > version.txt)

INCLUDEPATH += .
QT += gui
QT += xml
QT += printsupport
QT += svg
QT += widgets

CONFIG += exceptions \
    rtti \
    stl

OBJECTS_DIR = build
UI_DIR = build
MOC_DIR = build
RCC_DIR = build


win32 {


    RC_FILE = afce.rc

    # Enable console in Debug mode on Windows, with useful logging messages
    Debug:CONFIG += console

    Release:DEFINES += NO_CONSOLE

    gcc48:QMAKE_CXXFLAGS += -Wno-unused-local-typedefs

}

QT_QM = $$[QT_INSTALL_TRANSLATIONS]/qt_ru.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qt_uk.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qtbase_ru.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qtscript_ru.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qtquick1_ru.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qtmultimedia_ru.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qtxmlpatterns_ru.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qtbase_uk.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qtscript_uk.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qtquick1_uk.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qtmultimedia_uk.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qtxmlpatterns_uk.qm

mkpath($$OUT_PWD/locale)
for(qm, QT_QM) {
    exists($$qm): system($$QMAKE_COPY $$shell_quote($$shell_path($$qm)) $$shell_quote($$shell_path($$OUT_PWD/locale)))
}

macx:!contains(CONFIG, afce_tests) {
    # Use the active Xcode SDK and the Info.plist supplied by qmake.
    ICON = afce.icns
    QMAKE_TARGET_BUNDLE_PREFIX = io.github.at-flixy
    QMAKE_POST_LINK = mkdir -p afce.app/Contents/Resources && \
                      cp -R locale $$shell_quote($$PWD/help) $$shell_quote($$PWD/generators) afce.app/Contents/Resources/
}


unix:!mac {
  # This is to keep symbols for backtraces
  QMAKE_CXXFLAGS += -rdynamic
  QMAKE_LFLAGS += -rdynamic

  ## uncomment to force debug mode
  # QMAKE_CXXFLAGS += -g


    # Install prefix: first try to use qmake's PREFIX variable,
    # then $PREFIX from system environment, and if both fails,
    # use the hardcoded /usr.
    PREFIX = $${PREFIX}
    isEmpty( PREFIX ):PREFIX = $$(PREFIX)
    isEmpty( PREFIX ):PREFIX = /usr
    message(Install Prefix is: $$PREFIX)

    DEFINES += PROGRAM_DATA_DIR=\\\"$$PREFIX/share/afce/\\\"
    target.path = $$PREFIX/bin/
    locale.path = $$PREFIX/share/afce/locale/
    locale.files = $$OUT_PWD/locale/*.qm
    INSTALLS += target \
        locale
    pixmaps.path = $$PREFIX/share/pixmaps
    pixmaps.files = afce.png
    INSTALLS += pixmaps
    icons.path = $$PREFIX/share/icons
    icons.files = afc.ico
    INSTALLS += icons
    desktops.path = $$PREFIX/share/applications
    desktops.files = afce.desktop
    INSTALLS += desktops
    helps.path = $$PREFIX/share/afce/help/
    helps.files = help/*
    INSTALLS += helps
    generators.path = $$PREFIX/share/afce/generators
    generators.files = generators/*
    INSTALLS += generators
    mime.path = $$PREFIX/share/mime/packages
    mime.files = afce.xml
    INSTALLS += mime
}
DEFINES += PROGRAM_VERSION=\\\"$$VERSION\\\"

contains(CONFIG, afce_tests) {
    TARGET = afce_tests
    QT += testlib
    CONFIG += console
    macx:CONFIG -= app_bundle
    SOURCES += tests/import_test.cpp
} else {
    SOURCES += main.cpp
}

SOURCES += codeimport.cpp \
    importdialog.cpp \
    mainwindow.cpp \
    thelpwindow.cpp \
    zvflowchart.cpp \
    qflowchartstyle.cpp \
    sourcecodegenerator.cpp

HEADERS += mainwindow.h \
    afcepaths.h \
    codeimport.h \
    importdialog.h \
    thelpwindow.h \
    zvflowchart.h \
    qflowchartstyle.h \
    sourcecodegenerator.h

RESOURCES += afce.qrc
CONFIG += release
TRANSLATIONS += locale/afce_en_US.ts \
    locale/afce_ru_RU.ts \
    locale/afce_uk_UA.ts


# Compile translations next to the application, including shadow builds.

isEmpty(QMAKE_LRELEASE):QMAKE_LRELEASE = $$[QT_INSTALL_BINS]/lrelease

updateqm.input = TRANSLATIONS
updateqm.output = $$OUT_PWD/locale/${QMAKE_FILE_BASE}.qm
updateqm.commands = $$QMAKE_LRELEASE \
    ${QMAKE_FILE_IN} \
    -qm \
    ${QMAKE_FILE_OUT}
updateqm.CONFIG += no_link target_predeps
QMAKE_EXTRA_COMPILERS += updateqm
