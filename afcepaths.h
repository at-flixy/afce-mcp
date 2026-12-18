#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QLocale>

// The editor and the MCP renderer share resources inside a signed Mac app.
// Standalone tools and Windows bundles keep data next to the executable.
inline QString afceDataPath(const QString &relative)
{
#ifdef PROGRAM_DATA_DIR
    return QDir(PROGRAM_DATA_DIR).filePath(relative);
#else
    QString base = QCoreApplication::applicationDirPath();
#ifdef Q_OS_MACOS
    if (base.endsWith(".app/Contents/MacOS"))
        base = QDir::cleanPath(base + "/../Resources");
#endif
    return QDir(base).filePath(relative);
#endif
}

inline QStringList afceHelpPaths()
{
    return {afceDataPath("help/" + QLocale().name()), afceDataPath("help/en_US")};
}
