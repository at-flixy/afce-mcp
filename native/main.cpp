// Single-request AFCE renderer. stdin and stdout carry only UTF-8 JSON.
#include "afcepaths.h"
#include "codeimport.h"
#include "zvflowchart.h"

#include <QApplication>
#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSvgGenerator>
#include <QTranslator>
#include <cstdio>
#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif

namespace {
// JSON escapes can expand a single ASCII byte to six bytes.
constexpr int MaxRequest = 2 * 1024 * 1024;
constexpr int MaxPngSide = 32767;
constexpr qint64 MaxPixels = 24'000'000;

QJsonObject metadata(const CodeImport::Result &result)
{
    return {
        {"language", result.language},
        {"functions", QJsonArray::fromStringList(result.functions)},
        {"selected", result.selected},
        {"blockCount", result.blockCount},
        {"warnings", QJsonArray::fromStringList(result.warnings)},
        {"error", result.error},
        {"errorLine", result.errorLine},
        {"width", 0}, {"height", 0}
    };
}

QJsonObject failure(const QString &message, QJsonObject info = metadata({}))
{
    info["error"] = message;
    return info;
}

bool paint(QFlowChart &chart, QPaintDevice &device)
{
    QPainter painter;
    if (!painter.begin(&device)) return false;
    painter.setRenderHint(QPainter::Antialiasing);
    chart.paintTo(&painter);
    return painter.end();
}

QJsonObject render(const QJsonObject &request)
{
    const int selected = request.value("selected").isUndefined() ? -1 : request.value("selected").toInt(-2);
    const double scale = request.value("scale").isUndefined() ? 1.0 : request.value("scale").toDouble(-1);
    if (!request.value("source").isString()) return failure("source must be a string.");
    if (request.contains("language") && !request.value("language").isString())
        return failure("language must be cpp, py, js, or an empty string for automatic detection.");
    if (selected < -1) return failure("selected must be -1 or a zero-based function index.");
    if (!(scale >= 0.5 && scale <= 3.0)) return failure("scale must be between 0.5 and 3.");
    if (!request.value("formats").isArray()) return failure("formats must be an array. Use [] for analysis.");
    const QJsonArray formats = request.value("formats").toArray();
    for (const QJsonValue format : formats)
        if (format != "png" && format != "svg" && format != "afc")
            return failure("Supported formats are afc, svg, png.");

    const QString source = request.value("source").toString();
    // Keep XML 1.0 output valid, including any user-provided string literals.
    for (const QChar ch : source) {
        if ((ch.unicode() < 32 && ch != '\n' && ch != '\r' && ch != '\t') ||
            ch.unicode() == 0xfffe || ch.unicode() == 0xffff)
            return failure("Remove non-text control characters from source.");
    }
    const auto result = CodeImport::parse(source, request.value("language").toString(), selected);
    QJsonObject info = metadata(result);
    if (!result.functions.isEmpty() && selected >= result.functions.size())
        return failure("Function index out of range. Use one of the listed functions.", info);
    if (!result.error.isEmpty() || formats.isEmpty()) return info;

    QFlowChart chart;
    auto style = chart.chartStyle();
    style.setNormalBackground(Qt::white);
    style.setNormalForeground(Qt::black);
    chart.setChartStyle(style);
    // Only load XML produced by the importer, never externally supplied XML.
    chart.fromString(result.xml);
    if (chart.root()->item(0)->items.isEmpty())
        return failure("The imported diagram is empty. Check the source.", info);
    if (scale != 1.0) chart.setZoom(scale);
    const QSize size = chart.size();
    info["width"] = size.width();
    info["height"] = size.height();

    // Return artifacts together, never report a partial render as a success.
    QJsonObject output = info;
    if (formats.contains("png")) {
        if (size.width() > MaxPngSide || size.height() > MaxPngSide ||
            qint64(size.width()) * size.height() > MaxPixels)
            return failure("PNG too large (24 MP or 32767 px per side). Reduce scale or request svg/afc.", info);
        QImage image(size, QImage::Format_RGB32);
        if (image.isNull()) return failure("Cannot allocate PNG. Reduce scale or request svg.", info);
        image.fill(Qt::white);
        QBuffer encoded;
        if (!paint(chart, image) || !encoded.open(QIODevice::WriteOnly) || !image.save(&encoded, "PNG"))
            return failure("PNG rendering failed.", info);
        output["png"] = QString::fromLatin1(encoded.data().toBase64());
    }
    if (formats.contains("svg")) {
        QBuffer encoded;
        QSvgGenerator svg;
        svg.setSize(size);
        svg.setViewBox(QRect(QPoint(), size));
        svg.setResolution(96);
        svg.setOutputDevice(&encoded);
        if (!encoded.open(QIODevice::WriteOnly) || !paint(chart, svg) || encoded.data().isEmpty())
            return failure("SVG rendering failed.", info);
        output["svg"] = QString::fromUtf8(encoded.data());
    }
    if (formats.contains("afc")) output["afc"] = chart.toString();
    return output;
}

QJsonObject processInput()
{
    QByteArray data(MaxRequest + 1, Qt::Uninitialized);
    const auto count = std::fread(data.data(), 1, size_t(data.size()), stdin);
    if (std::ferror(stdin)) return failure("Cannot read request from stdin.");
    if (count > MaxRequest) return failure("JSON request exceeds 2 MiB.");
    data.resize(int(count));
    const auto doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) return failure("Expected a single JSON object in UTF-8.");
    return render(doc.object());
}
} // namespace

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    // QFlowChart is a QWidget. It is never shown and no event loop is started.
    QApplication app(argc, argv);
    QTranslator translator;
    const bool localized = translator.load("afce_ru_RU.qm", afceDataPath("locale"));
    if (localized) app.installTranslator(&translator);
    auto response = processInput();
    if (!localized) {
        auto warnings = response.value("warnings").toArray();
        warnings.append("Missing locale/afce_ru_RU.qm. Using English captions.");
        response["warnings"] = warnings;
    }
    const auto bytes = QJsonDocument(response).toJson(QJsonDocument::Compact) + '\n';
    return std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stdout) == size_t(bytes.size())
            && std::fflush(stdout) == 0 ? 0 : 1;
}
