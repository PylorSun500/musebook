#pragma once

#include "ScoreRenderResult.h"

#include <memory>

/// Lomse 的一次性验证。位图画出来交给调用方，不进入笔记视图。
class LomseProbe {
public:
    explicit LomseProbe(const QString& fontsDir);
    ~LomseProbe();

    LomseProbe(const LomseProbe&) = delete;
    LomseProbe& operator=(const LomseProbe&) = delete;

    QString versionString() const;

    /// scale 1 是库的默认大小。同一路径再次调用不会重新解析文件。
    ScoreRenderResult render(const QString& path, double scale, bool measureWarm);

    /// 在另一份文档上试播放和一次插入命令，不改正在显示的那一份。
    QString exercisePlaybackAndEdit(const QString& path);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
