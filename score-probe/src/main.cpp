#include "ProbeWindow.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QTimer>

#include <cstdio>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Musebook 乐谱库切片"));
    QApplication::setApplicationVersion(QStringLiteral(MUSEBOOK_VERSION));
    QApplication::setOrganizationName(QStringLiteral("Musebook"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("用 Lomse 和 Verovio 把同一份 MusicXML 画到窗口里。"));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption dumpOption(QStringLiteral("dump"),
                                  QStringLiteral("把预览图、SVG 和报告写到这个目录。"),
                                  QStringLiteral("dir"));
    QCommandLineOption reportOnlyOption(QStringLiteral("report-only"),
                                        QStringLiteral("测量并写报告，不进入事件循环。"));
    QCommandLineOption quitAfterOption(QStringLiteral("quit-after"),
                                       QStringLiteral("窗口显示这么多毫秒后退出。"),
                                       QStringLiteral("ms"));
    parser.addOption(dumpOption);
    parser.addOption(reportOnlyOption);
    parser.addOption(quitAfterOption);
    parser.process(app);

    ProbeWindow window(ProbePaths::resolve(), parser.value(dumpOption));
    window.runInitialSurvey();
    window.writeArtifacts();

    if (parser.isSet(reportOnlyOption)) {
        return 0;
    }

    window.show();
    if (parser.isSet(quitAfterOption)) {
        QTimer::singleShot(parser.value(quitAfterOption).toInt(), &app, &QApplication::quit);
    }
    return QApplication::exec();
}
