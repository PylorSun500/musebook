#include "ProbeWindow.h"

#include <QAction>
#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLibraryInfo>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QSlider>
#include <QStatusBar>
#include <QSysInfo>
#include <QVBoxLayout>

#include <QDir>
#include <QFile>

#include <cstdio>
#include <utility>

namespace {

QString captionFor(const QString& name, const ScoreRenderResult& result) {
    if (!result.ok) {
        return name + QStringLiteral("：失败");
    }
    return QStringLiteral("%1：载入 %2，绘制 %3，画面 %4×%5，着墨 %6%")
        .arg(name, formatMs(result.loadMs), formatMs(result.renderMs))
        .arg(result.image.width())
        .arg(result.image.height())
        .arg(QString::number(result.inkRatio * 100.0, 'f', 2));
}

void showIn(QLabel* view, const ScoreRenderResult& result) {
    if (!result.ok || result.image.isNull()) {
        view->setPixmap({});
        view->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        view->setWordWrap(true);
        view->setStyleSheet(QStringLiteral("color: #8a1c1c; background: #fff6f6; padding: 12px;"));
        view->setText(result.error.isEmpty() ? QStringLiteral("没有画出乐谱。") : result.error);
        view->setMinimumSize(420, 220);
        view->adjustSize();
        return;
    }
    view->setStyleSheet(QStringLiteral("background: white;"));
    view->setText({});
    view->setPixmap(QPixmap::fromImage(result.image));
    view->setMinimumSize(0, 0);
    view->adjustSize();
}

QScrollArea* scrolling(QLabel* view) {
    auto* area = new QScrollArea;
    area->setWidget(view);
    area->setWidgetResizable(false);
    area->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    area->setBackgroundRole(QPalette::Base);
    return area;
}

QString failureBlock(const QString& title, const ScoreRenderResult& lomse,
                     const ScoreRenderResult& verovio) {
    const auto one = [](const QString& name, const ScoreRenderResult& result) {
        QString body = result.ok
                           ? QStringLiteral("仍画出了 %1×%2 的图，着墨 %3%。这不是一次干净的失败。")
                                 .arg(result.image.width())
                                 .arg(result.image.height())
                                 .arg(QString::number(result.inkRatio * 100.0, 'f', 2))
                           : result.error;
        if (!result.log.isEmpty()) {
            body += QStringLiteral(" 日志：") + result.log.left(240);
        }
        return QStringLiteral("%1：%2").arg(name, body);
    };
    return title + QStringLiteral("\n") + one(QStringLiteral("  Lomse"), lomse) + QStringLiteral("\n")
           + one(QStringLiteral("  Verovio"), verovio);
}

} // namespace

ProbeWindow::ProbeWindow(ProbePaths paths, QString dumpDirectory, QWidget* parent)
    : QMainWindow(parent)
    , m_paths(std::move(paths))
    , m_dumpDirectory(std::move(dumpDirectory))
    , m_lomse(m_paths.lomseFonts)
    , m_verovio(m_paths.verovioData)
    , m_zoom(new QSlider(Qt::Horizontal, this))
    , m_zoomLabel(new QLabel(this))
    , m_lomseCaption(new QLabel(this))
    , m_verovioCaption(new QLabel(this))
    , m_lomseView(new QLabel)
    , m_verovioView(new QLabel)
    , m_report(new QPlainTextEdit(this)) {
    setWindowTitle(tr("乐谱库切片"));
    resize(1280, 860);

    m_zoom->setRange(50, 200);
    m_zoom->setValue(100);
    m_zoom->setPageStep(25);
    m_zoomLabel->setText(QStringLiteral("100%"));

    m_lomseView->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_verovioView->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_report->setReadOnly(true);
    m_report->setMinimumHeight(220);

    auto* zoomBox = new QHBoxLayout;
    zoomBox->addWidget(new QLabel(tr("缩放"), this));
    zoomBox->addWidget(m_zoom, 1);
    zoomBox->addWidget(m_zoomLabel);

    auto* left = new QVBoxLayout;
    left->addWidget(m_lomseCaption);
    left->addWidget(scrolling(m_lomseView), 1);
    auto* right = new QVBoxLayout;
    right->addWidget(m_verovioCaption);
    right->addWidget(scrolling(m_verovioView), 1);
    auto* columns = new QHBoxLayout;
    columns->addLayout(left, 1);
    columns->addLayout(right, 1);

    auto* central = new QWidget(this);
    auto* page = new QVBoxLayout(central);
    page->addLayout(zoomBox);
    page->addLayout(columns, 1);
    page->addWidget(m_report);
    setCentralWidget(central);
    statusBar();

    auto* sampleAction = new QAction(tr("示例乐谱"), this);
    auto* brokenAction = new QAction(tr("损坏的乐谱"), this);
    auto* missingAction = new QAction(tr("不存在的文件"), this);
    auto* redrawAction = new QAction(tr("按当前缩放重新渲染"), this);
    auto* quitAction = new QAction(tr("退出"), this);
    auto* aboutAction = new QAction(tr("关于"), this);
    aboutAction->setMenuRole(QAction::AboutRole);

    connect(sampleAction, &QAction::triggered, this, [this] {
        showFile(m_paths.sampleFile, QStringLiteral("示例乐谱"), false);
    });
    connect(brokenAction, &QAction::triggered, this, [this] {
        showFile(m_paths.brokenFile, QStringLiteral("损坏的乐谱"), false);
    });
    connect(missingAction, &QAction::triggered, this, [this] {
        showFile(m_paths.missingFile, QStringLiteral("不存在的文件"), false);
    });
    connect(redrawAction, &QAction::triggered, this, [this] { renderCurrentScale(); });
    connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);
    connect(aboutAction, &QAction::triggered, this, [this] {
        QMessageBox::about(this, tr("关于乐谱库切片"),
                           tr("这是阶段 1.5 的一次性验证窗口，用来确认 MusicXML 能被画出来。"
                              "它不是笔记程序，不保存文档，也不接入单元格。"));
    });
    connect(m_zoom, &QSlider::valueChanged, this, [this](int value) {
        m_zoomLabel->setText(QString::number(value) + QStringLiteral("%"));
    });
    connect(m_zoom, &QSlider::sliderReleased, this, [this] { renderCurrentScale(); });

    auto* fileMenu = menuBar()->addMenu(tr("文件"));
    fileMenu->addAction(sampleAction);
    fileMenu->addAction(brokenAction);
    fileMenu->addAction(missingAction);
    fileMenu->addSeparator();
    fileMenu->addAction(redrawAction);
    fileMenu->addSeparator();
    fileMenu->addAction(quitAction);
    menuBar()->addMenu(tr("帮助"))->addAction(aboutAction);
}

void ProbeWindow::runInitialSurvey() {
    m_lomseSample = m_lomse.render(m_paths.sampleFile, 1.0, true);
    m_verovioSample = m_verovio.render(m_paths.sampleFile, 1.0, true);
    m_lomseZoom = m_lomse.render(m_paths.sampleFile, 2.0, false);
    m_verovioZoom = m_verovio.render(m_paths.sampleFile, 2.0, false);

    const QString playback = m_lomse.exercisePlaybackAndEdit(m_paths.sampleFile);
    const ScoreRenderResult lomseBroken = m_lomse.render(m_paths.brokenFile, 1.0, false);
    const ScoreRenderResult verovioBroken = m_verovio.render(m_paths.brokenFile, 1.0, false);
    const ScoreRenderResult lomseMissing = m_lomse.render(m_paths.missingFile, 1.0, false);
    const ScoreRenderResult verovioMissing = m_verovio.render(m_paths.missingFile, 1.0, false);

    // 测失败路径时把两个库的当前文档换成了坏文件。再载入一次示例，让随后的缩放仍画这份谱。
    // 窗口上显示的是第一次测量的那张图，标题里的耗时才是冷启动数字。
    m_lomse.render(m_paths.sampleFile, 1.0, false);
    m_verovio.render(m_paths.sampleFile, 1.0, false);
    m_currentPath = m_paths.sampleFile;
    m_lomseShown = m_lomseSample;
    m_verovioShown = m_verovioSample;
    applyImages(m_lomseSample, m_verovioSample);

    const auto block = [](const QString& title, const ScoreRenderResult& result) {
        QString text = title + QStringLiteral("\n") + result.detail;
        if (!result.ok) {
            text += QStringLiteral("\n失败：") + result.error;
        }
        text += QStringLiteral("\n载入 %1，首次绘制 %2，热绘制 %3 次，最小 %4，中位 %5。")
                    .arg(formatMs(result.loadMs), formatMs(result.renderMs))
                    .arg(result.warmCount)
                    .arg(formatMs(result.warmMinMs), formatMs(result.warmMedianMs));
        return text;
    };

    const QImage zoomedSvg = rasterizeSvg(m_verovioSample.svg, 2.0);
    m_survey = environmentText()
               + QStringLiteral("\n\n示例文件：%1\n").arg(m_paths.sampleFile)
               + block(QStringLiteral("Lomse %1").arg(m_lomse.versionString()), m_lomseSample)
               + QStringLiteral("\n200% 重新绘制 %1，画面 %2×%3，着墨 %4%。")
                     .arg(formatMs(m_lomseZoom.renderMs))
                     .arg(m_lomseZoom.image.width())
                     .arg(m_lomseZoom.image.height())
                     .arg(QString::number(m_lomseZoom.inkRatio * 100.0, 'f', 2))
               + QStringLiteral("\n") + playback
               + QStringLiteral("\n\n")
               + block(QStringLiteral("Verovio %1").arg(m_verovio.versionString()), m_verovioSample)
               + QStringLiteral("\n200% 重新排版绘制 %1，画面 %2×%3，着墨 %4%。")
                     .arg(formatMs(m_verovioZoom.renderMs))
                     .arg(m_verovioZoom.image.width())
                     .arg(m_verovioZoom.image.height())
                     .arg(QString::number(m_verovioZoom.inkRatio * 100.0, 'f', 2))
               + QStringLiteral("\n同一份 100% SVG 只放大、不再排版，得到 %1×%2。")
                     .arg(zoomedSvg.width())
                     .arg(zoomedSvg.height())
               + QStringLiteral("\n\n")
               + failureBlock(QStringLiteral("损坏的 MusicXML"), lomseBroken, verovioBroken)
               + QStringLiteral("\n\n")
               + failureBlock(QStringLiteral("不存在的文件"), lomseMissing, verovioMissing)
               + QStringLiteral("\n");
    setReport(m_survey);
    statusBar()->showMessage(tr("示例乐谱已画好。左右拖动缩放后松开，会按新比例重新绘制。"));
    std::fputs(qPrintable(m_survey), stdout);
    std::fputc('\n', stdout);
}

void ProbeWindow::showFile(const QString& path, const QString& caption, bool measure) {
    const double scale = m_zoom->value() / 100.0;
    m_lomseShown = m_lomse.render(path, scale, measure);
    m_verovioShown = m_verovio.render(path, scale, measure);
    m_currentPath = path;
    applyImages(m_lomseShown, m_verovioShown);
    setReport(QStringLiteral("当前显示：%1\n%2\n\n").arg(caption, path) + m_survey);
    statusBar()->showMessage(caption);
}

void ProbeWindow::renderCurrentScale() {
    if (m_currentPath.isEmpty()) {
        return;
    }
    showFile(m_currentPath, QStringLiteral("缩放 %1%").arg(m_zoom->value()), false);
}

void ProbeWindow::applyImages(const ScoreRenderResult& lomse, const ScoreRenderResult& verovio) {
    m_lomseCaption->setText(captionFor(QStringLiteral("Lomse"), lomse));
    m_verovioCaption->setText(captionFor(QStringLiteral("Verovio"), verovio));
    showIn(m_lomseView, lomse);
    showIn(m_verovioView, verovio);
}

void ProbeWindow::setReport(const QString& text) { m_report->setPlainText(text); }

QString ProbeWindow::environmentText() const {
    return QStringLiteral("平台：%1 %2，编译器 %3，Qt %4，构建 %5。Lomse 这个目标使用 C++%6，"
                          "其余代码是 C++20。本次在 Linux 上编译和绘制，没有在 macOS 上验证。")
        .arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(),
             QStringLiteral(__VERSION__), QLibraryInfo::version().toString(),
             QStringLiteral(MUSEBOOK_PROBE_BUILD_TYPE),
             QStringLiteral(MUSEBOOK_LOMSE_CXX_STANDARD_TEXT));
}

void ProbeWindow::writeArtifacts() const {
    if (m_dumpDirectory.isEmpty()) {
        return;
    }
    QDir().mkpath(m_dumpDirectory);
    const auto save = [this](const QString& name, const QImage& image) {
        if (!image.isNull()) {
            image.save(m_dumpDirectory + QLatin1Char('/') + name);
        }
    };
    save(QStringLiteral("lomse-100.png"), m_lomseSample.image);
    save(QStringLiteral("lomse-200.png"), m_lomseZoom.image);
    if (!m_lomseSample.image.isNull()) {
        save(QStringLiteral("lomse-100-scaled-2x.png"),
             m_lomseSample.image.scaled(m_lomseSample.image.size() * 2, Qt::IgnoreAspectRatio,
                                        Qt::SmoothTransformation));
    }
    save(QStringLiteral("verovio-100.png"), m_verovioSample.image);
    save(QStringLiteral("verovio-200.png"), m_verovioZoom.image);
    save(QStringLiteral("verovio-svg-scaled-2x.png"), rasterizeSvg(m_verovioSample.svg, 2.0));

    QFile svg(m_dumpDirectory + QStringLiteral("/verovio-100.svg"));
    if (svg.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        svg.write(m_verovioSample.svg.toUtf8());
    }
    QFile report(m_dumpDirectory + QStringLiteral("/report.txt"));
    if (report.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        report.write(m_survey.toUtf8());
    }
}
