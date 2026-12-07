#pragma once

#include "ScoreRenderResult.h"

#include <memory>

/// Verovio 的一次性验证。SVG 光栅化之后交给调用方显示。
class VerovioProbe {
public:
    explicit VerovioProbe(const QString& dataDir);
    ~VerovioProbe();

    VerovioProbe(const VerovioProbe&) = delete;
    VerovioProbe& operator=(const VerovioProbe&) = delete;

    QString versionString() const;

    /// scale 1 对应 Verovio 的 scale 100。同一路径再次调用不会重新解析文件。
    ScoreRenderResult render(const QString& path, double scale, bool measureWarm);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

/// 把已有 SVG 按像素倍数光栅化，用来看矢量放大，而不是重新排版。
QImage rasterizeSvg(const QString& svg, double pixelScale);
