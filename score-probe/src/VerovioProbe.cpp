#include "VerovioProbe.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QSvgRenderer>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wfloat-conversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#include <vrv/toolkit.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace {

constexpr int kPageWidth = 2300;
constexpr int kPageHeight = 420;

double elapsedMs(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
        .count();
}

double medianOf(std::vector<double> values) {
    if (values.empty()) {
        return 0;
    }
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

double inkRatioOf(const QImage& image) {
    if (image.isNull()) {
        return 0;
    }
    int dark = 0;
    int sampled = 0;
    for (int y = 0; y < image.height(); y += 4) {
        for (int x = 0; x < image.width(); x += 4) {
            ++sampled;
            if (qGray(image.pixel(x, y)) < 245) {
                ++dark;
            }
        }
    }
    return sampled == 0 ? 0 : static_cast<double>(dark) / static_cast<double>(sampled);
}

int readVariableLength(const QByteArray& data, int& index) {
    int value = 0;
    for (int i = 0; i < 4 && index < data.size(); ++i) {
        const unsigned char byte = static_cast<unsigned char>(data.at(index++));
        value = (value << 7) | (byte & 0x7f);
        if ((byte & 0x80) == 0) {
            return value;
        }
    }
    return -1;
}

/// 数标准 MIDI 里速度大于 0 的 note-on。解析失败返回 -1。
int countMidiNoteOns(const QByteArray& data) {
    if (data.size() < 14 || !data.startsWith("MThd")) {
        return -1;
    }
    const int headerLength = (static_cast<unsigned char>(data.at(4)) << 24)
                             | (static_cast<unsigned char>(data.at(5)) << 16)
                             | (static_cast<unsigned char>(data.at(6)) << 8)
                             | static_cast<unsigned char>(data.at(7));
    int index = 8 + headerLength;
    int noteOns = 0;
    while (index + 8 <= data.size()) {
        if (data.mid(index, 4) != QByteArray("MTrk", 4)) {
            break;
        }
        index += 4;
        const int trackLength = (static_cast<unsigned char>(data.at(index)) << 24)
                                | (static_cast<unsigned char>(data.at(index + 1)) << 16)
                                | (static_cast<unsigned char>(data.at(index + 2)) << 8)
                                | static_cast<unsigned char>(data.at(index + 3));
        index += 4;
        const int trackEnd = std::min(index + trackLength, static_cast<int>(data.size()));
        int running = 0;
        while (index < trackEnd) {
            if (readVariableLength(data, index) < 0 || index >= trackEnd) {
                return noteOns;
            }
            unsigned char status = static_cast<unsigned char>(data.at(index));
            if (status & 0x80) {
                ++index;
                running = status;
            } else if (running == 0) {
                return -1;
            } else {
                status = static_cast<unsigned char>(running);
            }
            if (status == 0xff) {
                if (index >= trackEnd) {
                    return noteOns;
                }
                ++index;
                const int length = readVariableLength(data, index);
                if (length < 0) {
                    return noteOns;
                }
                index += length;
                continue;
            }
            if (status == 0xf0 || status == 0xf7) {
                const int length = readVariableLength(data, index);
                if (length < 0) {
                    return noteOns;
                }
                index += length;
                continue;
            }
            const int needed = ((status & 0xe0) == 0xc0 || (status & 0xe0) == 0xd0) ? 1 : 2;
            if (index + needed > trackEnd) {
                return noteOns;
            }
            const int data2 = needed == 2 ? static_cast<unsigned char>(data.at(index + 1)) : 0;
            index += needed;
            if ((status & 0xf0) == 0x90 && data2 > 0) {
                ++noteOns;
            }
        }
    }
    return noteOns;
}

QStringList sourceIdsIn(const QString& musicXml) {
    QStringList ids;
    QRegularExpression re(QStringLiteral("id=\"((?:n|m|r)\\d+)\""));
    auto it = re.globalMatch(musicXml);
    while (it.hasNext()) {
        ids << it.next().captured(1);
    }
    return ids;
}

QString identityReport(vrv::Toolkit& toolkit, const QString& path, const QString& svg) {
    QFile file(path);
    QStringList sourceIds;
    if (file.open(QIODevice::ReadOnly)) {
        sourceIds = sourceIdsIn(QString::fromUtf8(file.readAll()));
    }

    int found = 0;
    QStringList missing;
    for (const QString& id : sourceIds) {
        const bool inSvg = svg.contains(QStringLiteral("id=\"%1\"").arg(id));
        if (inSvg) {
            ++found;
        } else {
            missing << id;
        }
    }

    const QString mei = QString::fromStdString(toolkit.GetMEI());
    const bool meiHasN1 = mei.contains(QStringLiteral("xml:id=\"n1\""));
    const QString attrN1 = QString::fromStdString(toolkit.GetElementAttr("n1"));
    const QString attrN18 = QString::fromStdString(toolkit.GetElementAttr("n18"));
    const QString attrMissing = QString::fromStdString(toolkit.GetElementAttr("does-not-exist"));
    const int timeN1 = toolkit.GetTimeForElement("n1");

    const qsizetype n1At = svg.indexOf(QStringLiteral("id=\"n1\""));
    const QString n1Context =
        n1At < 0 ? QStringLiteral("（SVG 里没有 id=\"n1\"）")
                 : svg.mid(std::max(qsizetype{0}, n1At - 40), 160).simplified();

    QString generated;
    QRegularExpression graphicRe(QStringLiteral("<g\\s+([^>]*)>"));
    auto graphics = graphicRe.globalMatch(svg);
    int generatedShown = 0;
    while (graphics.hasNext() && generatedShown < 4) {
        const QString attrs = graphics.next().captured(1);
        QRegularExpression idRe(QStringLiteral("\\bid=\"([^\"]+)\""));
        QRegularExpression classRe(QStringLiteral("\\bclass=\"([^\"]+)\""));
        const auto idMatch = idRe.match(attrs);
        const auto classMatch = classRe.match(attrs);
        if (!idMatch.hasMatch() || !classMatch.hasMatch()) {
            continue;
        }
        const QString id = idMatch.captured(1);
        const QString className = classMatch.captured(1);
        const bool looksLikeMusic =
            className.contains(QStringLiteral("clef")) || className.contains(QStringLiteral("keySig"))
            || className.contains(QStringLiteral("meterSig"));
        const bool fromSource = sourceIds.contains(id);
        if (looksLikeMusic && !fromSource) {
            generated += QStringLiteral("    <%1 id=\"%2\">\n").arg(className, id);
            ++generatedShown;
        }
    }

    QStringList lines;
    lines << QStringLiteral("源文件里的音符、小节、休止符 id 有 %1 个，SVG 的 id 属性命中 %2 个。")
                 .arg(sourceIds.size())
                 .arg(found);
    if (!missing.isEmpty()) {
        lines << QStringLiteral("未出现在 SVG 里的 id：%1").arg(missing.join(QStringLiteral(", ")));
    }
    lines << QStringLiteral("GetMEI() 含 xml:id=\"n1\"：%1").arg(meiHasN1 ? QStringLiteral("是")
                                                                        : QStringLiteral("否"));
    lines << QStringLiteral("GetTimeForElement(\"n1\") = %1 ms").arg(timeN1);
    lines << QStringLiteral("GetElementAttr(\"n1\")：%1").arg(attrN1.left(400));
    lines << QStringLiteral("GetElementAttr(\"n18\")：%1").arg(attrN18.left(400));
    lines << QStringLiteral("GetElementAttr(\"does-not-exist\")：%1").arg(attrMissing.left(240));
    lines << QStringLiteral("n1 附近的 SVG：%1").arg(n1Context);
    if (!generated.isEmpty()) {
        lines << QStringLiteral("源文件没有写 id 的谱号、调号或拍号，SVG 仍给了生成的 id：\n") + generated;
    } else {
        lines << QStringLiteral("没有在 SVG 里找到带生成 id 的谱号、调号或拍号。");
    }
    lines << QStringLiteral("svgHtml5 为 false 时标识写在 id 上。打开这个选项后同一标识改写到 data-id，"
                            "避免嵌进网页时 id 冲突。点击选中要读的是这一处，不是另外一套编号。");
    return lines.join(QStringLiteral("\n"));
}

QString midiReport(vrv::Toolkit& toolkit, double* midiMs, int* noteOns) {
    const auto started = std::chrono::steady_clock::now();
    const std::string encoded = toolkit.RenderToMIDI();
    *midiMs = elapsedMs(started);
    const QByteArray midi = QByteArray::fromBase64(QByteArray::fromStdString(encoded));
    *noteOns = countMidiNoteOns(midi);
    if (encoded.empty()) {
        return QStringLiteral("RenderToMIDI() 返回空字符串。");
    }
    return QStringLiteral("RenderToMIDI() 得到 base64 %1 字节，解码后 %2 字节，note-on %3 个，耗时 %4。"
                          "这是 MIDI 文件，不是播放器。")
        .arg(encoded.size())
        .arg(midi.size())
        .arg(*noteOns)
        .arg(formatMs(*midiMs));
}

} // namespace

QImage rasterizeSvgWithQt(const QString& svg, double pixelScale) {
    QSvgRenderer renderer(svg.toUtf8());
    if (!renderer.isValid()) {
        return {};
    }
    const QSize base = renderer.defaultSize();
    const int width = std::max(1, qRound(base.width() * pixelScale));
    const int height = std::max(1, qRound(base.height() * pixelScale));
    QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    renderer.render(&painter);
    return image;
}

QImage rasterizeSvg(const QString& svg, double pixelScale) {
    // Verovio 的 SVG 把乐谱放在内层 <svg> 里，音符用 <use xlink:href> 引用。
    // Qt 6.4 的 QSvgRenderer 会丢掉这层，谱号和符头都不会出现。
    // librsvg 能按原样光栅化，所以窗口走 rsvg-convert。
    QProcess proc;
    QStringList args{QStringLiteral("--background-color=#ffffff")};
    if (std::abs(pixelScale - 1.0) > 0.01) {
        args << QStringLiteral("--zoom") << QString::number(pixelScale, 'f', 3);
    }
    proc.start(QStringLiteral("rsvg-convert"), args);
    if (proc.waitForStarted(2000)) {
        proc.write(svg.toUtf8());
        proc.closeWriteChannel();
        if (proc.waitForFinished(20000) && proc.exitCode() == 0) {
            const QImage image = QImage::fromData(proc.readAllStandardOutput(), "PNG");
            if (!image.isNull()) {
                return image;
            }
        }
    }
    return rasterizeSvgWithQt(svg, pixelScale);
}

QImage stackImages(const QImage& above, const QImage& below) {
    if (above.isNull()) {
        return below;
    }
    if (below.isNull()) {
        return above;
    }
    const int width = std::max(above.width(), below.width());
    QImage combined(width, above.height() + below.height(), QImage::Format_ARGB32);
    combined.fill(Qt::white);
    QPainter painter(&combined);
    painter.drawImage(0, 0, above);
    painter.drawImage(0, above.height(), below);
    return combined;
}

struct VerovioProbe::Impl {
    std::unique_ptr<vrv::Toolkit> toolkit;
    QString loadedPath;
    bool ready = false;
    bool optionsReady = false;
    QString initError;
    QString version;
    QString optionLog;
};

VerovioProbe::VerovioProbe(const QString& dataDir) : m_impl(std::make_unique<Impl>()) {
    try {
        m_impl->toolkit = std::make_unique<vrv::Toolkit>(false);
        m_impl->version = QString::fromStdString(m_impl->toolkit->GetVersion());
        if (!m_impl->toolkit->SetResourcePath(dataDir.toStdString())) {
            m_impl->initError = QStringLiteral("SetResourcePath 失败：")
                                + QString::fromStdString(m_impl->toolkit->GetLog());
            return;
        }
        QJsonObject options;
        options.insert(QStringLiteral("pageWidth"), kPageWidth);
        options.insert(QStringLiteral("pageHeight"), kPageHeight);
        options.insert(QStringLiteral("adjustPageHeight"), true);
        options.insert(QStringLiteral("pageMarginTop"), 36);
        options.insert(QStringLiteral("pageMarginBottom"), 16);
        options.insert(QStringLiteral("pageMarginLeft"), 48);
        options.insert(QStringLiteral("pageMarginRight"), 36);
        options.insert(QStringLiteral("header"), QStringLiteral("auto"));
        options.insert(QStringLiteral("footer"), QStringLiteral("none"));
        options.insert(QStringLiteral("svgHtml5"), false);
        options.insert(QStringLiteral("breaks"), QStringLiteral("auto"));
        const QByteArray json = QJsonDocument(options).toJson(QJsonDocument::Compact);
        m_impl->optionsReady = m_impl->toolkit->SetOptions(json.toStdString());
        m_impl->optionLog = QString::fromStdString(m_impl->toolkit->GetLog()).trimmed();
        m_impl->ready = true;
    } catch (const std::exception& ex) {
        m_impl->initError = QString::fromUtf8(ex.what());
    } catch (...) {
        m_impl->initError = QStringLiteral("初始化抛出了未知异常");
    }
}

VerovioProbe::~VerovioProbe() = default;

QString VerovioProbe::versionString() const { return m_impl->version; }

ScoreRenderResult VerovioProbe::render(const QString& path, double scale, bool measureWarm) {
    ScoreRenderResult result;
    if (!m_impl->ready || m_impl->toolkit == nullptr) {
        result.error = QStringLiteral("Verovio 没有完成初始化。") + m_impl->initError;
        return result;
    }

    vrv::Toolkit& toolkit = *m_impl->toolkit;
    if (!m_impl->optionsReady) {
        result.detail = QStringLiteral("SetOptions 未被接受。日志：") + m_impl->optionLog;
    }

    if (m_impl->loadedPath != path) {
        const auto started = std::chrono::steady_clock::now();
        const bool loaded = toolkit.LoadFile(path.toStdString());
        result.loadMs = elapsedMs(started);
        result.log = QString::fromStdString(toolkit.GetLog()).trimmed();
        if (!loaded) {
            result.error = QStringLiteral("LoadFile 返回 false。");
            if (!result.log.isEmpty()) {
                result.error += QStringLiteral("\n") + result.log;
            }
            m_impl->loadedPath.clear();
            return result;
        }
        m_impl->loadedPath = path;
    }

    const int percent = std::max(1, qRound(scale * 100.0));
    toolkit.SetScale(percent);
    const int pages = std::max(1, toolkit.GetPageCount());

    const auto drawStarted = std::chrono::steady_clock::now();
    const std::string svg = toolkit.RenderToSVG(1, false);
    result.renderMs = elapsedMs(drawStarted);
    result.svg = QString::fromStdString(svg);
    result.log = QString::fromStdString(toolkit.GetLog()).trimmed();

    if (measureWarm) {
        std::vector<double> samples;
        samples.reserve(5);
        for (int i = 0; i < 5; ++i) {
            const auto sampleStarted = std::chrono::steady_clock::now();
            toolkit.RenderToSVG(1, false);
            samples.push_back(elapsedMs(sampleStarted));
        }
        result.warmCount = static_cast<int>(samples.size());
        result.warmMinMs = *std::min_element(samples.begin(), samples.end());
        result.warmMedianMs = medianOf(samples);
    }

    if (result.svg.isEmpty()) {
        result.error = QStringLiteral("RenderToSVG 返回空字符串。");
        if (!result.log.isEmpty()) {
            result.error += QStringLiteral("\n") + result.log;
        }
        return result;
    }

    result.image = rasterizeSvg(result.svg, 1.0);
    for (int page = 2; page <= pages; ++page) {
        const QString pageSvg = QString::fromStdString(toolkit.RenderToSVG(page, false));
        result.image = stackImages(result.image, rasterizeSvg(pageSvg, 1.0));
    }
    if (result.image.isNull()) {
        result.error = QStringLiteral("SVG 无法被 Qt 解析。");
        return result;
    }
    result.inkRatio = inkRatioOf(result.image);
    result.ok = true;

    const bool chineseInSvg = result.svg.contains(QStringLiteral("音阶练习"));
    const bool latinInSvg = result.svg.contains(QStringLiteral("Musebook"));
    double midiMs = 0;
    int noteOns = 0;
    QString extra;
    if (measureWarm) {
        extra = identityReport(toolkit, path, result.svg);
        extra += QStringLiteral("\n") + midiReport(toolkit, &midiMs, &noteOns);
    }
    result.detail = QStringLiteral("scale %1，%2 页，页面宽 %3，adjustPageHeight，页眉 auto，页脚 none。"
                                   "光栅化用 rsvg-convert（Qt 的 QSvgRenderer 会丢掉内层 svg 和音符的 use）。"
                                   "画面 %4×%5。标题「音阶练习」在 SVG 文本里：%6；「Musebook」：%7。")
                        .arg(percent)
                        .arg(pages)
                        .arg(kPageWidth)
                        .arg(result.image.width())
                        .arg(result.image.height())
                        .arg(chineseInSvg ? QStringLiteral("是") : QStringLiteral("否"),
                             latinInSvg ? QStringLiteral("是") : QStringLiteral("否"));
    if (!m_impl->optionsReady) {
        result.detail += QStringLiteral("\nSetOptions 失败：") + m_impl->optionLog;
    }
    if (!extra.isEmpty()) {
        result.detail += QStringLiteral("\n") + extra;
    }
    if (!result.log.isEmpty()) {
        result.detail += QStringLiteral("\n导入日志：\n") + result.log.left(1500);
    }
    return result;
}
