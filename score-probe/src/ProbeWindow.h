#pragma once

#include "LomseProbe.h"
#include "ProbePaths.h"
#include "ScoreRenderResult.h"
#include "VerovioProbe.h"

#include <QMainWindow>

class QLabel;
class QPlainTextEdit;
class QSlider;

/// 阶段 1.5 的窗口。左右各一块预览，和主笔记的 NotebookView 没有关系。
class ProbeWindow : public QMainWindow {
public:
    ProbeWindow(ProbePaths paths, QString dumpDirectory, QWidget* parent = nullptr);

    /// 载入示例、测耗时、试播放和编辑，并写下损坏文件的失败表现。
    void runInitialSurvey();

    void writeArtifacts() const;

private:
    void showFile(const QString& path, const QString& caption, bool measure);
    void renderCurrentScale();
    void applyImages(const ScoreRenderResult& lomse, const ScoreRenderResult& verovio);
    void setReport(const QString& text);
    QString environmentText() const;

    ProbePaths m_paths;
    QString m_dumpDirectory;
    QString m_currentPath;
    QString m_survey;

    LomseProbe m_lomse;
    VerovioProbe m_verovio;

    ScoreRenderResult m_lomseSample;
    ScoreRenderResult m_verovioSample;
    ScoreRenderResult m_lomseZoom;
    ScoreRenderResult m_verovioZoom;
    ScoreRenderResult m_lomseShown;
    ScoreRenderResult m_verovioShown;

    QSlider* m_zoom = nullptr;
    QLabel* m_zoomLabel = nullptr;
    QLabel* m_lomseCaption = nullptr;
    QLabel* m_verovioCaption = nullptr;
    QLabel* m_lomseView = nullptr;
    QLabel* m_verovioView = nullptr;
    QPlainTextEdit* m_report = nullptr;
};
