#pragma once

#include <QString>
#include <QtGlobal>

/// 切片用到的路径。编译期写进二进制，环境变量可以盖掉，方便换机器跑。
struct ProbePaths {
    QString sampleFile;
    QString brokenFile;
    QString missingFile;
    QString lomseFonts;
    QString verovioData;

    static ProbePaths resolve() {
        const auto pick = [](const char* envName, const char* compiled) {
            const QString fromEnv = qEnvironmentVariable(envName);
            return fromEnv.isEmpty() ? QString::fromUtf8(compiled) : fromEnv;
        };

        ProbePaths paths;
        const QString sampleDir = pick("MUSEBOOK_PROBE_SAMPLE_DIR", MUSEBOOK_PROBE_SAMPLE_DIR);
        paths.sampleFile = sampleDir + QStringLiteral("/scale-fragment.musicxml");
        paths.brokenFile = sampleDir + QStringLiteral("/broken.musicxml");
        paths.missingFile = sampleDir + QStringLiteral("/no-such-score.musicxml");
        paths.lomseFonts = pick("MUSEBOOK_LOMSE_FONTS_DIR", MUSEBOOK_LOMSE_FONTS_DIR);
        paths.verovioData = pick("MUSEBOOK_VEROVIO_DATA_DIR", MUSEBOOK_VEROVIO_DATA_DIR);
        return paths;
    }
};
