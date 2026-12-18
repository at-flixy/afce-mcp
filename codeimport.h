#ifndef CODEIMPORT_H
#define CODEIMPORT_H

#include <QStringList>

namespace CodeImport {
constexpr int MaxBytes = 256 * 1024;

struct Result {
    QString language;
    QStringList functions;
    int selected = 0;
    QString xml;
    QString error;
    int errorLine = 0;
    QStringList warnings;
    int blockCount = 0;
};

// Empty language selects automatically. A negative index prefers main().
Result parse(const QString &source, const QString &language = QString(), int selected = -1);
}
#endif
