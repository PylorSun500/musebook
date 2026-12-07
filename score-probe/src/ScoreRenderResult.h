#pragma once

#include <QImage>
#include <QString>

/// 一次「载入文件并画出预览」的结果。两个库共用这一份，窗口只看这些字段。
struct ScoreRenderResult {
    bool ok = false;
    QString error;
    QString log;
    QImage image;
    double loadMs = 0;
    double renderMs = 0;
    double warmMinMs = 0;
    double warmMedianMs = 0;
    int warmCount = 0;
    /// 抽样像素里不是近白的比例，用来发现「库说成功但画面是空白」的情况。
    double inkRatio = 0;
    QString detail;
    /// Verovio 的原始 SVG。Lomse 留空。
    QString svg;
};

inline QString formatMs(double milliseconds) {
    return QString::number(milliseconds, 'f', 2) + QStringLiteral(" ms");
}
