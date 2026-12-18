#include "codeimport.h"
#include "importdialog.h"
#include "mainwindow.h"
#include "sourcecodegenerator.h"

#include <QtTest>
#include <QtWidgets>
#include <QSvgGenerator>

using CodeImport::parse;

namespace {
const QString sum = QString::fromUtf8(R"(int sumPositive(int a[], int n) {
    int sum = 0;
    for (int i = 0; i < n; ++i) {
        if (a[i] > 0) {
            sum += a[i];
        }
    }
    return sum;
})");

QDomElement body(const CodeImport::Result &result)
{
    QDomDocument doc;
    doc.setContent(result.xml);
    return doc.documentElement().firstChildElement("branch");
}

void capture(QWidget &widget, const QString &file)
{
    QString dir = qEnvironmentVariable("AFCE_CAPTURE_DIR");
    if (!dir.isEmpty()) {
        QDir().mkpath(dir);
        QVERIFY(widget.grab().save(QDir(dir).filePath(file + ".png")));
    }
}
}

class ImportTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        setApplicationLocale("ru_RU");
    }

    void nestedCpp()
    {
        auto r = parse(sum);
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(r.language, QString("cpp"));
        QCOMPARE(r.blockCount, 5);
        auto loop = body(r).firstChildElement("for");
        QCOMPARE(loop.attribute("header"), QString("int i = 0; i < n; ++i"));
        auto choice = loop.firstChildElement().firstChildElement();
        QCOMPARE(choice.attribute("cond"), QString("a[i] > 0"));
        QCOMPARE(choice.childNodes().size(), 2);
        QCOMPARE(choice.firstChildElement().firstChildElement().attribute("text"), QString("sum += a[i]"));
        QCOMPARE(body(r).lastChildElement().attribute("jump"), QString("return"));
        QCOMPARE(body(r).lastChildElement().attribute("line"), QString("8"));
    }

    void fragment()
    {
        auto r = parse(QString::fromUtf8("cin >> n;\nif (n < 0) n = -n;\ncout << \"Ответ, <x>&\" << n << endl;"));
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        auto seq = body(r);
        QCOMPARE(seq.firstChildElement().tagName(), QString("io"));
        QCOMPARE(seq.firstChildElement().attribute("line"), QString("1"));
        QCOMPARE(seq.lastChildElement().tagName(), QString("ou"));
        QCOMPARE(seq.lastChildElement().attribute("vars"), QString::fromUtf8("cout << \"Ответ, <x>&\" << n << endl"));
        QCOMPARE(seq.elementsByTagName("assign").size(), 1);
    }

    void multiple()
    {
        QString source = "#include <stdio.h>\nint add(int x) { return x + 1; }\n"
                         "int main(void) { int a; scanf(\"%d\", &a); printf(\"%d\", add(a)); return 0; }";
        auto r = parse(source);
        QCOMPARE(r.functions.size(), 2);
        QCOMPARE(r.selected, 1);
        QCOMPARE(body(r).elementsByTagName("io").size(), 1);
        QCOMPARE(body(r).elementsByTagName("ou").size(), 1);
        auto first = parse(source, "cpp", 0);
        QCOMPARE(first.blockCount, 1);
        QCOMPARE(body(first).firstChildElement().attribute("text"), QString("return x + 1"));
    }

    void loops()
    {
        auto r = parse("do { while (ok) { if (x) break; else continue; } x--; } while (x > 0);", "cpp");
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(body(r).firstChildElement().tagName(), QString("post"));
        QCOMPARE(body(r).firstChildElement().attribute("cond"), QString("x > 0"));
        QCOMPARE(body(r).elementsByTagName("pre").size(), 1);
        QVERIFY(r.xml.contains("jump=\"break\""));
        QVERIFY(r.xml.contains("jump=\"continue\""));
        auto range = parse("for (const auto &v : values) { total += v; }");
        QCOMPARE(body(range).firstChildElement().attribute("header"), QString("const auto &v : values"));
    }

    void python()
    {
        auto r = parse("def sign(x):\n    if x < 0:\n        return -1\n    elif x == 0:\n"
                       "        return 0\n    else:\n        return 1\n    print('unreachable')\n");
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(r.language, QString("py"));
        QCOMPARE(body(r).elementsByTagName("if").size(), 2);
        QCOMPARE(r.blockCount, 5);
        QVERIFY(!r.warnings.isEmpty());
        QVERIFY(!r.xml.contains("unreachable"));
        auto fragment = parse("    n = int(input())\n    for i in range(n):\n        print(i)\n");
        QVERIFY2(fragment.error.isEmpty(), qPrintable(fragment.error));
        QCOMPARE(body(fragment).firstChildElement().tagName(), QString("io"));
        QCOMPARE(body(fragment).lastChildElement().attribute("header"), QString("i in range(n)"));
    }

    void javascript()
    {
        auto source = "const next = x => x+1;\nfunction find(items, x) { for (const item of items) "
                      "{ if (item === x) return true; } return false; }\nconsole.log(next(1));";
        auto r = parse(source);
        QCOMPARE(r.language, QString("js"));
        QCOMPARE(r.functions.size(), 3);
        QCOMPARE(body(r).firstChildElement().attribute("text"), QString("return x+1"));
        QCOMPARE(parse(source, "js", 1).blockCount, 4);
        QCOMPARE(body(parse(source, "js", 2)).firstChildElement().tagName(), QString("ou"));
    }

    void conditionalReturn()
    {
        QStringList sources = {"int max(int a, int b) { return a > b ? a : b; }",
                               "def larger(a, b):\n    return a if a > b else b\n",
                               "const max = (a,b) => a > b ? a : b;"};
        for (const auto &source : sources) {
            auto r = parse(source);
            QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
            auto test = body(r).firstChildElement("if");
            QCOMPARE(test.attribute("cond"), QString("a > b"));
            QCOMPARE(test.firstChildElement().firstChildElement().attribute("text"), QString("return a"));
            QCOMPARE(test.lastChildElement().firstChildElement().attribute("text"), QString("return b"));
        }
        auto post = parse("do { return 1; } while (x); return 2;", "cpp");
        QVERIFY(!post.warnings.isEmpty());
        QVERIFY(!post.xml.contains("return 2"));
    }

    void commonEnd_data()
    {
        QTest::addColumn<QString>("source");
        QTest::addColumn<int>("links");
        QTest::newRow("ternary") << QString("int larger(int a,int b){return a > b ? a : b;}") << 0;
        QTest::newRow("if-else") << QString("if (a>b) return a; else return b;") << 0;
        QTest::newRow("early") << QString("if (a>b) return a; return b;") << 0;
        QTest::newRow("normal fallthrough") << QString("if (a) return; printValue();") << 0;
        QTest::newRow("nested") << QString("def sign(x):\n    if x < 0:\n        return -1\n"
                                           "    elif x == 0:\n        return 0\n    return 1") << 2;
        QTest::newRow("in loop") << QString("while (n) { if (valid(n)) return n; --n; } return 0;") << 2;
        QTest::newRow("do return") << QString("do {return n;} while(n);") << 2;
        QTest::newRow("plain") << QString("f();") << 0;
    }

    void commonEnd()
    {
        QFETCH(QString, source);
        QFETCH(int, links);
        const auto parsed = parse(source);
        QVERIFY2(parsed.error.isEmpty(), qPrintable(parsed.error));
        QFlowChart chart;
        chart.fromString(parsed.xml);
        for (double zoom : {0.75, 1.5}) {
            chart.setZoom(zoom);
            QBuffer buffer;
            QVERIFY(buffer.open(QIODevice::WriteOnly));
            QSvgGenerator svg;
            svg.setOutputDevice(&buffer);
            svg.setSize(chart.size());
            QPainter painter(&svg);
            chart.paintTo(&painter);
            painter.end();
            QDomDocument doc;
            QVERIFY(doc.setContent(buffer.data()));
            QStringList labels;
            const auto texts = doc.elementsByTagName("text");
            for (int i = 0; i < texts.size(); ++i)
                labels << texts.at(i).toElement().text();
            QCOMPARE(labels.count(QBlock::tr("BEGIN")), 1);
            QCOMPARE(labels.count(QBlock::tr("END")), 1);
            QCOMPARE(labels.count("R"), links);
        }
    }

    void returnBranchesJoin()
    {
        // Check the actual pixels below both return blocks, not just the number of labels.
        QFlowChart chart;
        chart.fromString(parse("int larger(int a,int b){return a > b ? a : b;}").xml);
        chart.setZoom(1.5);
        const auto *choice = chart.root()->item(0)->item(0);
        const auto *a = choice->item(0);
        const auto *b = choice->item(1);
        int left = qRound(a->x + a->width / 2);
        int right = qRound(b->x + b->width / 2);
        int row = qRound(a->y + a->height);
        QImage image(chart.size(), QImage::Format_RGB32);
        auto style = chart.chartStyle();
        style.setNormalBackground(Qt::white);
        style.setNormalForeground(Qt::black);
        chart.setChartStyle(style);
        QPainter painter(&image);
        chart.paintTo(&painter);
        painter.end();
        const auto ink = [&](int x, int y) { return qGray(image.pixel(x, y)) < 128; };
        int limit = qRound(choice->y + choice->height);
        while (row < limit && !ink((left + right) / 2, row)) {
            QVERIFY(ink(left, row) && ink(right, row));
            ++row;
        }
        QVERIFY(row < limit);
        for (int x = left; x <= right; ++x) QVERIFY(ink(x, row));
        for (; row < limit + 12; ++row) QVERIFY(ink((left + right) / 2, row));
    }

    void switchCases()
    {
        auto r = parse("int grade(int n) { switch(n) { case 0: return 0; case 1: case 2: n++; break; "
                       "default: return -1; } return n; }");
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(body(r).elementsByTagName("if").size(), 2);
        QVERIFY(r.xml.contains("n == 1 || n == 2"));
        QVERIFY(r.xml.contains("return n"));
        QVERIFY(!r.xml.contains("break"));
        auto js = parse("function f(x) { switch(x) { case 1: return true; default: return false; } }");
        QCOMPARE(body(js).firstChildElement().attribute("cond"), QString("x === 1"));
    }

    void invalid_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<QString>("lang");
        QTest::newRow("empty") << QString() << QString();
        QTest::newRow("comment") << QString("// while (x) {}") << QString("cpp");
        QTest::newRow("missing brace") << QString("int f() { if (x) return 1;") << QString("cpp");
        QTest::newRow("no indentation") << QString("if x:\nprint(x)") << QString("py");
        QTest::newRow("unsupported") << QString("try { f(); } catch (e) { log(e); }") << QString("js");
        QTest::newRow("orphan break") << QString("break;") << QString("cpp");
        QTest::newRow("fallthrough") << QString("switch(x){case 1:x++;case 2:y++;}") << QString("cpp");
        QTest::newRow("side effect") << QString("switch(fn()){case 1: break;}") << QString("cpp");
        QTest::newRow("too large") << QString(CodeImport::MaxBytes + 1, 'x') << QString("cpp");
        QTest::newRow("too many") << QString("x++;\n").repeated(501) << QString("cpp");
        QTest::newRow("depth") << QString("if(x)").repeated(60).append("y++;") << QString("cpp");
    }

    void invalid()
    {
        QFETCH(QString, input);
        QFETCH(QString, lang);
        auto r = parse(input, lang);
        QVERIFY(r.xml.isEmpty());
        QVERIFY(!r.error.isEmpty());
    }

    void roundTrip()
    {
        QFlowChart chart;
        chart.makeUndo();
        chart.fromString(parse(sum).xml);
        QString saved = chart.toString();
        chart.undo();
        QCOMPARE(chart.root()->item(0)->items.size(), 0);
        QVERIFY(!chart.root()->attributes.contains("signature"));
        chart.redo();
        QCOMPARE(chart.toString(), saved);
        QFlowChart reopened;
        reopened.fromString(saved);
        QCOMPARE(reopened.toString(), saved);
        SourceCodeGenerator gen;
        gen.loadRule(QFINDTESTDATA("../generators/cpp.json"));
        auto code = gen.applyRule(chart.document());
        QVERIFY2(code.contains("int sumPositive(int a[], int n)"), qPrintable(code));
        QVERIFY(code.contains("for (int i = 0; i < n; ++i)"));
        QCOMPARE(parse(code).blockCount, 5);
        QBuffer svg;
        svg.open(QIODevice::WriteOnly);
        QSvgGenerator image;
        image.setSize(reopened.size());
        image.setOutputDevice(&svg);
        QPainter painter(&image);
        reopened.paintTo(&painter);
        painter.end();
        QVERIFY(svg.data().contains("<svg"));
        QVERIFY(svg.data().contains("return sum"));
        const auto dir = qEnvironmentVariable("AFCE_CAPTURE_DIR");
        if (!dir.isEmpty()) {
            QDir().mkpath(dir);
            QFile example(QDir(dir).filePath("positive.afc"));
            QVERIFY(example.open(QIODevice::WriteOnly));
            QVERIFY(example.write(saved.toUtf8()) > 0);
            QFile vector(QDir(dir).filePath("positive.svg"));
            QVERIFY(vector.open(QIODevice::WriteOnly));
            QCOMPARE(vector.write(svg.data()), qint64(svg.size()));
        }
        capture(reopened, "diagram");
    }

    void sampleFiles()
    {
        QFlowChart base;
        ImportDialog dialog({}, base.chartStyle());
        dialog.setAttribute(Qt::WA_DontShowOnScreen);
        dialog.show();
        auto *languages = dialog.findChild<QComboBox *>("languageCombo");
        for (auto name : {"positive.cpp", "choice.js", "fragment.py"}) {
            auto path = QFINDTESTDATA(QString("../examples/") + name);
            dialog.loadFile(path);
            QCoreApplication::processEvents();
            QCOMPARE(languages->currentData().toString(), QFileInfo(path).suffix());
            QVERIFY(!dialog.chartXml().isEmpty());
            capture(dialog, QFileInfo(path).baseName());
        }
    }

    void recovery()
    {
        QFlowChart base;
        ImportDialog dialog("int bad() { try { f(); } catch(...) { return -1; } } "
                            "int ok() { return 42; }", base.chartStyle());
        auto *functions = dialog.findChild<QComboBox *>("functionCombo");
        QVERIFY(dialog.chartXml().isEmpty());
        QVERIFY(functions->isEnabled());
        functions->setCurrentIndex(1);
        QVERIFY(dialog.chartXml().contains("42"));
        dialog.reject();
        QCOMPARE(dialog.result(), int(QDialog::Rejected));
    }

    void preview()
    {
        QFlowChart base;
        ImportDialog dialog({}, base.chartStyle());
        dialog.setAttribute(Qt::WA_DontShowOnScreen);
        dialog.show();
        auto *editor = dialog.findChild<QPlainTextEdit *>("sourceEdit");
        auto *apply = dialog.findChild<QPushButton *>("applyButton");
        auto *functions = dialog.findChild<QComboBox *>("functionCombo");
        auto *chart = dialog.findChild<QFlowChart *>("preview");
        QVERIFY(editor && apply && functions && chart);
        QVERIFY(!apply->isEnabled());
        editor->setPlainText("int bad() {");
        QTRY_VERIFY(dialog.findChild<QLabel *>("previewMessage")->text().contains('1'));
        QVERIFY(!apply->isEnabled());
        editor->setPlainText(sum + "\nint main() { return 0; }");
        QTRY_VERIFY(apply->isEnabled());
        QCOMPARE(functions->currentIndex(), 1);
        functions->setCurrentIndex(0);
        QTRY_VERIFY(dialog.chartXml().contains("sumPositive"));
        QCoreApplication::processEvents();
        capture(dialog, "import");
        auto *node = chart->root()->item(0)->item(0);
        QTest::mouseClick(chart, Qt::LeftButton, {}, QPoint(node->x+node->width/2, node->y+node->height/2));
        QCOMPARE(editor->textCursor().blockNumber(), 1);
        dialog.resize(760, 520);
        QCoreApplication::processEvents();
        capture(dialog, "compact");
        editor->setPlainText("x = 2;");
        QVERIFY(!apply->isEnabled());
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        QVERIFY(!dialog.chartXml().contains("sumPositive"));
    }

    void editorFlow()
    {
        MainWindow window;
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
        auto *action = window.findChild<QAction *>("importCode");
        QVERIFY(action && action->isEnabled());
        QTimer::singleShot(0, [&] {
            auto *dlg = qobject_cast<ImportDialog *>(QApplication::activeModalWidget());
            if (!dlg) return;
            dlg->findChild<QPlainTextEdit *>("sourceEdit")->setPlainText(sum);
            dlg->accept();
        });
        action->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(window.document()->root()->item(0)->items.size(), 3);
        capture(window, "editor");
        window.document()->undo();
        QCOMPARE(window.document()->root()->item(0)->items.size(), 0);
        window.document()->redo();
        QVERIFY(window.document()->toString().contains("sumPositive"));
        QTemporaryDir temp;
        QString path = temp.filePath("test.afc");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(window.document()->toString().toUtf8());
        file.close();
        MainWindow loaded;
        loaded.slotOpenDocument(path);
        QCOMPARE(loaded.document()->toString(), window.document()->toString());
        QTimer::singleShot(0, [] {
            auto *dlg = qobject_cast<ImportDialog *>(QApplication::activeModalWidget());
            if (!dlg) return;
            dlg->findChild<QPlainTextEdit *>("sourceEdit")->setPlainText("x = 42;");
            dlg->accept();
        });
        loaded.findChild<QAction *>("importCode")->trigger();
        QCOMPARE(loaded.document()->toString(), window.document()->toString());
        MainWindow *created = nullptr;
        for (QWidget *w : QApplication::topLevelWidgets())
            if (w != &loaded && w != &window && qobject_cast<MainWindow *>(w))
                created = qobject_cast<MainWindow *>(w);
        QVERIFY(created && created->document()->toString().contains("42"));
        delete created;
    }

    void paste()
    {
        // Use only the in-memory clipboard of Qt's offscreen platform.
        if (QApplication::platformName() != "offscreen") {
            QProcess child;
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("QT_QPA_PLATFORM", "offscreen");
            child.setProcessEnvironment(env);
            child.start(QCoreApplication::applicationFilePath(), {"paste"});
            bool finished = child.waitForFinished(12000);
            auto output = child.readAllStandardOutput() + child.readAllStandardError();
            QVERIFY2(finished && child.exitCode() == 0, output.constData());
            return;
        }
        MainWindow window;
        window.show();
        window.activateWindow();
        QCoreApplication::processEvents();
        QApplication::clipboard()->setText(sum);
        QTimer::singleShot(150, [] {
            auto *dlg = qobject_cast<ImportDialog *>(QApplication::activeModalWidget());
            if (dlg) QTest::keyClick(dlg->findChild<QPlainTextEdit *>("sourceEdit"), Qt::Key_Return, Qt::ControlModifier);
        });
        QTimer::singleShot(2000, [] {
            auto *dlg = qobject_cast<ImportDialog *>(QApplication::activeModalWidget());
            if (dlg) dlg->reject();
        });
        QTest::keyClick(&window, Qt::Key_V, Qt::ControlModifier);
        QVERIFY(window.document()->toString().contains("sumPositive"));
        window.document()->selectAll();
        window.slotEditCopy();
        window.slotEditPaste();
        QCOMPARE(window.document()->status(), int(QFlowChart::Insertion));
    }
};

QTEST_MAIN(ImportTests)
#include "import_test.moc"
