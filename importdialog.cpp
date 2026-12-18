#include "importdialog.h"

#include "codeimport.h"
#include "zvflowchart.h"

#include <QtWidgets>

namespace {

// Use the document's own block positions, including the first partially visible line.
class CodeEditor : public QPlainTextEdit
{
    QWidget *numbers = new QWidget(this);

    void layoutNumbers()
    {
        const int digits = QString::number(qMax(99, blockCount())).size();
        const int width = digits * fontMetrics().horizontalAdvance('9') + 16;
        setViewportMargins(width, 0, 0, 0);
        numbers->setGeometry(contentsRect().left(), viewport()->y(), width, viewport()->height());
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QPlainTextEdit::resizeEvent(event);
        layoutNumbers();
    }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object != numbers || event->type() != QEvent::Paint)
            return QPlainTextEdit::eventFilter(object, event);
        QPainter painter(numbers);
        painter.fillRect(numbers->rect(), palette().alternateBase());
        painter.setPen(palette().color(QPalette::Disabled, QPalette::Text));
        for (auto block = firstVisibleBlock(); block.isValid(); block = block.next()) {
            const int y = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
            if (y >= numbers->height())
                break;
            painter.drawText(0, y, numbers->width() - 8, fontMetrics().height(),
                             Qt::AlignRight | Qt::AlignVCenter, QString::number(block.blockNumber() + 1));
        }
        return true;
    }

public:
    CodeEditor()
    {
        QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
#ifdef Q_OS_WIN
        mono.setFamily("Consolas");
#endif
        mono.setPointSize(11);
        setFont(mono);
        setTabStopDistance(4 * fontMetrics().horizontalAdvance(' '));
        setLineWrapMode(NoWrap);
        document()->setDocumentMargin(10);
        numbers->installEventFilter(this);
        connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::layoutNumbers);
        connect(this, &QPlainTextEdit::updateRequest, this, [this] { numbers->update(); });
    }
};

class CodeHighlight : public QSyntaxHighlighter
{
    const QRegularExpression tokens{R"((//.*|#(?!include\b).*|"(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*')|\b(if|else|elif|while|for|do|in|return|break|continue|throw|raise|def|function|const|let|var|int|bool|float|double|void|auto|class|struct|true|false|True|False|None|null)\b)"};
    QColor keyword, literal;

    void highlightBlock(const QString &line) override
    {
        auto matches = tokens.globalMatch(line);
        while (matches.hasNext()) {
            const auto match = matches.next();
            setFormat(match.capturedStart(), match.capturedLength(),
                      match.capturedStart(1) < 0 ? keyword : literal);
        }
    }

public:
    explicit CodeHighlight(QPlainTextEdit *editor) : QSyntaxHighlighter(editor->document())
    {
        const bool light = editor->palette().base().color().lightness() > 128;
        keyword = light ? QColor("#2859a4") : QColor("#92baff");
        literal = light ? QColor("#18735e") : QColor("#82d7bd");
    }
};

QString example(const QString &language)
{
    if (language == "py")
        return "def larger(a, b):\n    if a > b:\n        return a\n    return b\n";
    const QString head = language == "js" ? "function larger(a, b)" : "int larger(int a, int b)";
    return head + " {\n    if (a > b) {\n        return a;\n    }\n    return b;\n}";
}

QHBoxLayout *heading(const QString &text, QWidget *buddy)
{
    auto *layout = new QHBoxLayout;
    auto *label = new QLabel(text);
    label->setBuddy(buddy);
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    layout->addWidget(label);
    layout->addStretch();
    return layout;
}

} // namespace

ImportDialog::ImportDialog(const QString &initialSource, const QFlowChartStyle &style, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Flowchart from code"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setWindowFlag(Qt::WindowMaximizeButtonHint);
    resize(QSize(1080, 700).boundedTo(screen()->availableGeometry().size() * 0.92));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    auto *options = new QHBoxLayout;
    language = new QComboBox;
    language->setObjectName("languageCombo");
    language->addItem(tr("Auto"));
    language->addItem("C / C++", "cpp");
    language->addItem("Python", "py");
    language->addItem("JavaScript", "js");
    language->setMinimumContentsLength(14);
    language->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    function = new QComboBox;
    function->setObjectName("functionCombo");
    function->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    auto *languageLabel = new QLabel(tr("&Language"));
    auto *functionLabel = new QLabel(tr("&Function"));
    languageLabel->setBuddy(language);
    functionLabel->setBuddy(function);
    options->addWidget(languageLabel);
    options->addWidget(language);
    options->addSpacing(16);
    options->addWidget(functionLabel);
    options->addWidget(function, 1);
    layout->addLayout(options);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(12);
    layout->addWidget(splitter, 1);
    auto *left = new QVBoxLayout(new QWidget(splitter));
    left->setContentsMargins(0, 0, 0, 0);
    source = new CodeEditor;
    source->setObjectName("sourceEdit");
    source->setPlaceholderText(tr("Paste a function or a code snippet here.\nYou can also drop a UTF-8 file."));
    new CodeHighlight(source);
    auto *sourceBar = heading(tr("&Code"), source);
    auto action = [sourceBar](const QString &caption) {
        auto *button = new QToolButton;
        button->setText(caption);
        button->setAutoRaise(true);
        button->setMinimumHeight(28);
        sourceBar->addWidget(button);
        return button;
    };
    auto *paste = action(tr("Paste"));
    auto *open = action(tr("Open…"));
    auto *sample = action(tr("Example"));
    sample->setObjectName("exampleButton");
    left->addLayout(sourceBar);
    left->addWidget(source);

    auto *right = new QVBoxLayout(new QWidget(splitter));
    right->setContentsMargins(0, 0, 0, 0);
    preview = new QFlowChart;
    preview->setObjectName("preview");
    preview->setChartStyle(style);
    preview->setStatus(QFlowChart::Selectable);
    scroll = new QScrollArea;
    scroll->setBackgroundRole(QPalette::Base);
    scroll->setAlignment(Qt::AlignCenter);
    scroll->setWidget(preview);
    auto *previewBar = heading(tr("Preview"), scroll);
    zoom = new QComboBox;
    zoom->setAccessibleName(tr("Zoom"));
    zoom->setMinimumHeight(28);
    zoom->addItem(tr("Fit"));
    for (int percent : {25, 50, 75, 100, 125, 150, 200})
        zoom->addItem(QString::number(percent) + "%", percent);
    previewBar->addWidget(zoom);
    right->addLayout(previewBar);
    pages = new QStackedWidget;
    message = new QLabel;
    message->setObjectName("previewMessage");
    message->setWordWrap(true);
    message->setTextFormat(Qt::PlainText);
    message->setAlignment(Qt::AlignCenter);
    message->setMargin(20);
    message->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    message->setFrameStyle(QFrame::StyledPanel | QFrame::Sunken);
    message->setAutoFillBackground(true);
    message->setBackgroundRole(QPalette::Base);
    pages->addWidget(message);
    pages->addWidget(scroll);
    right->addWidget(pages);
    splitter->setSizes({480, 560});

    warnings = new QPlainTextEdit;
    warnings->setReadOnly(true);
    warnings->setObjectName("importWarnings");
    warnings->setMaximumHeight(fontMetrics().height() * 3 + 12);
    layout->addWidget(warnings);
    auto *footer = new QHBoxLayout;
    status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    footer->addWidget(status, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    apply = buttons->addButton(tr("Create flowchart"), QDialogButtonBox::AcceptRole);
    apply->setObjectName("applyButton");
    apply->setDefault(true);
    apply->setToolTip("Ctrl+Enter");
    footer->addWidget(buttons);
    layout->addLayout(footer);

    timer = new QTimer(this);
    timer->setSingleShot(true);
    timer->setInterval(220);
    source->viewport()->installEventFilter(this);
    scroll->viewport()->installEventFilter(this);
    connect(timer, &QTimer::timeout, this, &ImportDialog::refresh);
    connect(source, &QPlainTextEdit::textChanged, this, [this] {
        xml.clear();
        apply->setEnabled(false);
        function->setEnabled(false);
        warnings->hide();
        source->setExtraSelections({});
        status->setText(tr("Updating preview…"));
        timer->start();
    });
    connect(language, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        selected = -1;
        refresh();
    });
    connect(function, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index) {
        selected = index;
        refresh();
    });
    connect(zoom, qOverload<int>(&QComboBox::currentIndexChanged), this, &ImportDialog::updateZoom);
    connect(preview, &QFlowChart::changed, this, [this] {
        if (!xml.isEmpty() && preview->activeBlock())
            markLine(preview->activeBlock()->attributes.value("line").toInt(), false);
    });
    connect(sample, &QToolButton::clicked, this, [this] { replaceSource(example(language->currentData().toString())); });
    connect(paste, &QToolButton::clicked, this, [this] {
        const auto text = QApplication::clipboard()->text();
        if (!text.isEmpty())
            replaceSource(text);
    });
    connect(open, &QToolButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Open source file"), {},
            tr("Source files (*.c *.cpp *.cc *.cxx *.h *.hpp *.py *.js *.mjs *.txt);;All files (*)"));
        if (!path.isEmpty())
            loadFile(path);
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &ImportDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &ImportDialog::reject);
    for (int key : {Qt::Key_Return, Qt::Key_Enter})
        connect(new QShortcut(QKeySequence(Qt::CTRL | key), this), &QShortcut::activated, this, &ImportDialog::accept);
    source->setPlainText(initialSource);
    source->selectAll();
    source->setFocus();
    refresh();
}

QString ImportDialog::sourceText() const
{
    return source->toPlainText();
}

void ImportDialog::accept()
{
    if (timer->isActive())
        refresh();
    if (!xml.isEmpty())
        QDialog::accept();
}

void ImportDialog::loadFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, windowTitle(), file.errorString());
        return;
    }
    const auto bytes = file.read(CodeImport::MaxBytes + 1);
    QTextCodec::ConverterState state;
    const auto text = QTextCodec::codecForName("UTF-8")->toUnicode(bytes.constData(), bytes.size(), &state);
    if (file.error() != QFile::NoError)
        QMessageBox::warning(this, windowTitle(), file.errorString());
    else if (bytes.size() > CodeImport::MaxBytes)
        QMessageBox::warning(this, windowTitle(), tr("Choose a file up to %1 KiB.").arg(CodeImport::MaxBytes / 1024));
    else if (state.invalidChars || state.remainingChars || bytes.contains('\0'))
        QMessageBox::warning(this, windowTitle(), tr("Choose a UTF-8 text file."));
    else {
        const auto ext = QFileInfo(path).suffix().toLower();
        const QSignalBlocker blocker(language);
        if (ext == "py") language->setCurrentIndex(language->findData("py"));
        else if (ext == "js" || ext == "mjs") language->setCurrentIndex(language->findData("js"));
        else if (QStringList{"cpp","cc","c","h","hpp","cxx"}.contains(ext))
            language->setCurrentIndex(language->findData("cpp"));
        else language->setCurrentIndex(0);
        replaceSource(text);
    }
}

void ImportDialog::replaceSource(const QString &text)
{
    // Treat opening an example or a file as one undoable edit.
    selected = -1;
    source->selectAll();
    source->insertPlainText(text);
    source->moveCursor(QTextCursor::Start);
    source->setFocus();
    refresh();
}

void ImportDialog::refresh()
{
    timer->stop();
    xml.clear();
    const auto text = sourceText();
    const auto result = text.trimmed().isEmpty() ? CodeImport::Result()
        : CodeImport::parse(text, language->currentData().toString(), selected);
    const QSignalBlocker block(function);
    function->clear();
    function->addItems(result.functions);
    function->setCurrentIndex(result.selected);
    function->setEnabled(function->count() > 1);

    const bool ready = !result.xml.isEmpty() && result.error.isEmpty();
    apply->setEnabled(ready);
    zoom->setEnabled(ready);
    pages->setCurrentWidget(ready ? static_cast<QWidget *>(scroll) : message);
    warnings->setVisible(ready && !result.warnings.isEmpty());
    warnings->setPlainText(result.warnings.join('\n'));
    source->setExtraSelections({});
    if (!ready) {
        status->setText(tr("Code stays on this computer and is never executed."));
        if (result.error.isEmpty()) {
            message->setText(tr("Your flowchart will appear here as you type."));
            selected = -1;
        } else if (result.errorLine > 0) {
            message->setText(tr("Line %1").arg(result.errorLine) + "\n\n" + result.error);
            markLine(result.errorLine, true);
        } else {
            message->setText(result.error);
        }
        return;
    }

    preview->fromString(result.xml);
    xml = result.xml;
    updateZoom();
    scroll->verticalScrollBar()->setValue(0);
    scroll->horizontalScrollBar()->setValue(scroll->horizontalScrollBar()->maximum() / 2);
    const auto name = language->itemText(language->findData(result.language));
    status->setText(name + "   ·   " + tr("Blocks") + "  " + QString::number(result.blockCount)
                    + "      " + tr("Click a block to highlight its line of code."));
}

void ImportDialog::markLine(int line, bool error)
{
    const auto block = source->document()->findBlockByNumber(line - 1);
    if (!block.isValid())
        return;
    QTextEdit::ExtraSelection selection;
    selection.cursor = QTextCursor(block);
    QColor color = error ? QColor("#da4e36") : palette().color(QPalette::Active, QPalette::Highlight);
    color.setAlpha(48);
    selection.format.setBackground(color);
    selection.format.setProperty(QTextFormat::FullWidthSelection, true);
    source->setExtraSelections({selection});
    if (!error) {
        source->setTextCursor(selection.cursor);
        source->ensureCursorVisible();
    }
}

void ImportDialog::updateZoom()
{
    if (xml.isEmpty())
        return;
    double factor = zoom->currentData().toInt() / 100.0;
    if (factor == 0) {
        const QSize space = scroll->maximumViewportSize() - QSize(16, 16);
        const double fitWidth = preview->zoom() * space.width() / preview->root()->width;
        const double fitHeight = preview->zoom() * space.height() / preview->root()->height;
        factor = qBound(0.5, qMin(fitWidth, fitHeight), 1.25);
    }
    if (qAbs(preview->zoom() - factor) > 0.01)
        preview->setZoom(factor);
}

bool ImportDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == source->viewport() && (event->type() == QEvent::DragEnter ||
        event->type() == QEvent::DragMove || event->type() == QEvent::Drop)) {
        auto *drop = static_cast<QDropEvent *>(event);
        const auto urls = drop->mimeData()->urls();
        if (urls.size() == 1 && urls.first().isLocalFile()) {
            drop->setDropAction(Qt::CopyAction);
            drop->accept();
            if (event->type() == QEvent::Drop)
                loadFile(urls.first().toLocalFile());
            return true;
        }
    }
    if (event->type() == QEvent::Resize && watched == scroll->viewport())
        updateZoom();
    return QDialog::eventFilter(watched, event);
}
