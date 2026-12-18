#ifndef IMPORTDIALOG_H
#define IMPORTDIALOG_H

#include <QDialog>

class QComboBox;
class QFlowChart;
class QFlowChartStyle;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QTimer;

class ImportDialog : public QDialog
{
    Q_OBJECT

public:
    ImportDialog(const QString &initialSource, const QFlowChartStyle &style,
                 QWidget *parent = nullptr);
    QString chartXml() const { return xml; }
    QString sourceText() const;
    void loadFile(const QString &path);
    void accept() override;

private:
    void replaceSource(const QString &text);
    void refresh();
    void updateZoom();
    void markLine(int line, bool error);
    bool eventFilter(QObject *watched, QEvent *event) override;

    QPlainTextEdit *source;
    QComboBox *language;
    QComboBox *function;
    QComboBox *zoom;
    QScrollArea *scroll;
    QStackedWidget *pages;
    QFlowChart *preview;
    QLabel *message;
    QLabel *status;
    QPlainTextEdit *warnings;
    QPushButton *apply;
    QTimer *timer;
    QString xml;
    int selected = -1;
};

#endif
