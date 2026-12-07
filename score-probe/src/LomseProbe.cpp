#include "LomseProbe.h"

#include <QImage>

#include <algorithm>
#include <chrono>
#include <exception>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Woverloaded-virtual"
#pragma GCC diagnostic ignored "-Wdeprecated-enum-enum-conversion"
#pragma GCC diagnostic ignored "-Wdeprecated-enum-float-conversion"
#endif
#include <lomse_command.h>
#include <lomse_document_cursor.h>
#include <lomse_doorway.h>
#include <lomse_graphic_view.h>
#include <lomse_interactor.h>
#include <lomse_player_gui.h>
#include <lomse_presenter.h>
#include <lomse_score_player.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace {

constexpr int kBaseWidth = 1680;
constexpr int kBaseHeight = 520;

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

QImage cropViewport(const QImage& image) {
    if (image.isNull() || image.width() < 4 || image.height() < 4) {
        return image;
    }
    const QRgb corner = image.pixel(image.width() - 2, image.height() - 2);
    int minX = image.width();
    int minY = image.height();
    int maxX = 0;
    int maxY = 0;
    bool found = false;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = image.pixel(x, y);
            const bool different = qAbs(qRed(pixel) - qRed(corner)) > 18
                                   || qAbs(qGreen(pixel) - qGreen(corner)) > 18
                                   || qAbs(qBlue(pixel) - qBlue(corner)) > 18;
            if (!different) {
                continue;
            }
            found = true;
            minX = std::min(minX, x);
            minY = std::min(minY, y);
            maxX = std::max(maxX, x);
            maxY = std::max(maxY, y);
        }
    }
    if (!found) {
        return image;
    }
    constexpr int margin = 12;
    const int left = std::max(0, minX - margin);
    const int top = std::max(0, minY - margin);
    const int right = std::min(image.width() - 1, maxX + margin);
    const int bottom = std::min(image.height() - 1, maxY + margin);
    return image.copy(left, top, right - left + 1, bottom - top + 1);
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

class RecordingMidi final : public lomse::MidiServerBase {
public:
    void note_on(int channel, int pitch, int volume) override {
        if (volume <= 0) {
            return;
        }
        const std::lock_guard<std::mutex> guard(m_mutex);
        m_pitches.push_back(pitch);
        m_channels.push_back(channel);
    }

    std::vector<int> pitches() const {
        const std::lock_guard<std::mutex> guard(m_mutex);
        return m_pitches;
    }

private:
    mutable std::mutex m_mutex;
    std::vector<int> m_pitches;
    std::vector<int> m_channels;
};

} // namespace

struct LomseProbe::Impl {
    lomse::LomseDoorway lomse;
    lomse::Presenter* presenter = nullptr;
    QString loadedPath;
    bool ready = false;
    QString initError;
    QString version;

    ~Impl() { delete presenter; }
};

LomseProbe::LomseProbe(const QString& fontsDir) : m_impl(std::make_unique<Impl>()) {
    try {
        // Qt 的 Format_RGBA8888 在内存里就是 R、G、B、A 四个字节，和 Lomse 的
        // k_pix_format_rgba32 是同一种布局，所以位图可以直接交给 QImage。
        m_impl->lomse.init_library(lomse::k_pix_format_rgba32, 96);
        m_impl->lomse.set_default_fonts_path(fontsDir.toStdString());
        m_impl->version = QString::fromStdString(m_impl->lomse.get_version_long_string());
        m_impl->ready = true;
    } catch (const std::exception& ex) {
        m_impl->initError = QString::fromUtf8(ex.what());
    } catch (...) {
        m_impl->initError = QStringLiteral("初始化抛出了未知异常");
    }
}

LomseProbe::~LomseProbe() = default;

QString LomseProbe::versionString() const { return m_impl->version; }

ScoreRenderResult LomseProbe::render(const QString& path, double scale, bool measureWarm) {
    ScoreRenderResult result;
    if (!m_impl->ready) {
        result.error = QStringLiteral("Lomse 没有完成初始化。") + m_impl->initError;
        return result;
    }

    if (m_impl->loadedPath != path) {
        delete m_impl->presenter;
        m_impl->presenter = nullptr;
        m_impl->loadedPath.clear();

        std::ostringstream reporter;
        const auto started = std::chrono::steady_clock::now();
        try {
            m_impl->presenter = m_impl->lomse.open_document(
                lomse::k_view_single_system, path.toStdString(), reporter);
        } catch (const std::exception& ex) {
            result.loadMs = elapsedMs(started);
            result.log = QString::fromStdString(reporter.str());
            result.error = QStringLiteral("打开文件时抛出异常：") + QString::fromUtf8(ex.what());
            return result;
        } catch (...) {
            result.loadMs = elapsedMs(started);
            result.log = QString::fromStdString(reporter.str());
            result.error = QStringLiteral("打开文件时抛出了未知异常");
            return result;
        }
        result.loadMs = elapsedMs(started);
        result.log = QString::fromStdString(reporter.str()).trimmed();
        if (m_impl->presenter == nullptr) {
            result.error = QStringLiteral("open_document 返回了空指针。");
            if (!result.log.isEmpty()) {
                result.error += QStringLiteral("\n") + result.log;
            }
            return result;
        }
        m_impl->loadedPath = path;
    }

    lomse::SpInteractor interactor = m_impl->presenter->get_interactor(0).lock();
    if (!interactor) {
        result.error = QStringLiteral("文档打开了，但没有可用的 Interactor。");
        result.log = result.log;
        return result;
    }

    const int width = std::max(1, qRound(kBaseWidth * scale));
    const int height = std::max(1, qRound(kBaseHeight * scale));
    std::vector<unsigned char> buffer(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u,
                                      255);
    interactor->set_rendering_buffer(buffer.data(), static_cast<unsigned>(width),
                                     static_cast<unsigned>(height));
    interactor->set_scale(scale, 0, 0, false);

    const auto drawStarted = std::chrono::steady_clock::now();
    interactor->redraw_bitmap();
    result.renderMs = elapsedMs(drawStarted);

    const double* times = interactor->get_elapsed_times();
    result.detail = QStringLiteral("视图 k_view_single_system，96 ppi，缩放 %1。库内计时：建模型 %2，绘制 %3，合计 %4。")
                        .arg(QString::number(scale, 'f', 2),
                             formatMs(times[lomse::Interactor::k_timing_gmodel_build_time]),
                             formatMs(times[lomse::Interactor::k_timing_gmodel_draw_time]),
                             formatMs(times[lomse::Interactor::k_timing_total_render_time]));

    if (measureWarm) {
        std::vector<double> samples;
        samples.reserve(5);
        for (int i = 0; i < 5; ++i) {
            const auto sampleStarted = std::chrono::steady_clock::now();
            interactor->redraw_bitmap();
            samples.push_back(elapsedMs(sampleStarted));
        }
        result.warmCount = static_cast<int>(samples.size());
        result.warmMinMs = *std::min_element(samples.begin(), samples.end());
        result.warmMedianMs = medianOf(samples);
    }

    QImage image(buffer.data(), width, height, width * 4, QImage::Format_RGBA8888);
    result.image = cropViewport(image.copy());
    result.inkRatio = inkRatioOf(result.image);
    result.ok = true;
    result.detail += QStringLiteral(
        "\n位图缓冲 %1×%2，裁掉视口灰边后 %3×%4。"
        "MusicXML 导入代码里没有 work-title 的分析器，这份谱的标题「音阶练习」没有画出来。")
                        .arg(width)
                        .arg(height)
                        .arg(result.image.width())
                        .arg(result.image.height());
    if (!result.log.isEmpty()) {
        result.detail += QStringLiteral("\n导入日志：\n") + result.log;
    }
    return result;
}

QString LomseProbe::exercisePlaybackAndEdit(const QString& path) {
    QStringList lines;
    if (!m_impl->ready) {
        return QStringLiteral("未初始化，跳过。") + m_impl->initError;
    }

    std::ostringstream reporter;
    lomse::Presenter* presenter = nullptr;
    try {
        presenter = m_impl->lomse.open_document(lomse::k_view_single_system, path.toStdString(),
                                                reporter);
    } catch (const std::exception& ex) {
        return QStringLiteral("另开文档失败：") + QString::fromUtf8(ex.what());
    }
    if (presenter == nullptr) {
        return QStringLiteral("另开文档返回空指针。");
    }

    const lomse::AScore score = presenter->get_document().first_score();
    if (!score.is_valid()) {
        delete presenter;
        return QStringLiteral("MusicXML 打开了，但 first_score() 无效。导入日志：")
               + QString::fromStdString(reporter.str());
    }
    lines << QStringLiteral("乐谱对象有效，乐器数 %1。").arg(score.num_instruments());

#if defined(LOMSE_ENABLE_THREADS) && (LOMSE_ENABLE_THREADS == 1)
    {
        RecordingMidi midi;
        lomse::PlayerNoGui gui(/*metronomeMM=*/2400, /*countoffStatus=*/false,
                               /*metronomeStatus=*/false);
        std::unique_ptr<lomse::ScorePlayer> player(m_impl->lomse.create_score_player(&midi));
        player->post_tracking_events(false);
        player->load_score(score, &gui);
        const auto started = std::chrono::steady_clock::now();
        // 高速度只为了在切片里等完这段谱，不是产品里的播放速度。
        player->play(false, 2400, nullptr);
        bool sawPlaying = false;
        for (int i = 0; i < 60; ++i) {
            if (player->is_playing()) {
                sawPlaying = true;
            }
            const bool finished = sawPlaying && !player->is_playing();
            const bool neverStarted = !sawPlaying && i > 20 && midi.pitches().empty();
            if (finished || neverStarted) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        player->stop();
        const double waited = elapsedMs(started);
        player.reset();

        const std::vector<int> pitches = midi.pitches();
        QStringList pitchText;
        const int shown = std::min(static_cast<int>(pitches.size()), 8);
        for (int i = 0; i < shown; ++i) {
            pitchText << QString::number(pitches[static_cast<size_t>(i)]);
        }
        lines << QStringLiteral("播放：ScorePlayer 在 %1 内回调 note_on %2 次（前几个音高 %3）。"
                                "库不自带合成器，宿主要实现 MidiServerBase；load_score 还要求一个 "
                                "PlayerGui，这里用的是库自带的 PlayerNoGui。")
                     .arg(formatMs(waited), QString::number(static_cast<int>(pitches.size())),
                          pitchText.isEmpty() ? QStringLiteral("无") : pitchText.join(QStringLiteral(", ")));
    }
#else
    lines << QStringLiteral("这次构建关掉了 LOMSE_ENABLE_THREADS，ScorePlayer 不可用。");
#endif

    if (lomse::SpInteractor interactor = presenter->get_interactor(0).lock()) {
        try {
            interactor->set_operating_mode(lomse::Interactor::k_mode_edition);
            lomse::DocCursor* cursor = interactor->get_cursor();
            bool insideScore = false;
            if (cursor != nullptr) {
                cursor->to_start();
                for (int step = 0; step < 12 && !cursor->is_inside_terminal_node(); ++step) {
                    lomse::ImoObj* obj = cursor->get_pointee();
                    if (obj != nullptr && obj->is_score()) {
                        cursor->enter_element();
                        insideScore = cursor->is_inside_terminal_node();
                        break;
                    }
                    cursor->move_next();
                }
            }
            if (!insideScore) {
                // 刚打开的文档光标停在乐谱外面。这时 CmdInsertStaffObj 会在空的
                // ScoreCursor 上取值，直接段错误，所以这里不调用。
                lines << QStringLiteral("编辑：set_operating_mode(k_mode_edition) 可以调用，"
                                        "但光标不在乐谱内部。未把光标移进乐谱就执行 "
                                        "CmdInsertStaffObj 会崩溃。公开示例假定宿主已经从点击"
                                        "得到 DocCursorState。");
            } else {
                const bool undoBefore = interactor->should_enable_edit_undo();
                interactor->exec_command(
                    new lomse::CmdInsertStaffObj("(r q v1 p1)", "probe-insert-rest"));
                const bool undoAfter = interactor->should_enable_edit_undo();
                bool redoAfterUndo = false;
                if (undoAfter) {
                    interactor->exec_undo();
                    redoAfterUndo = interactor->should_enable_edit_redo();
                }
                lines << QStringLiteral("编辑：先把光标移进乐谱，再执行 CmdInsertStaffObj 插入四分休止符。"
                                        "执行前可撤销=%1，执行后可撤销=%2，撤销后可重做=%3。")
                             .arg(undoBefore ? QStringLiteral("是") : QStringLiteral("否"),
                                  undoAfter ? QStringLiteral("是") : QStringLiteral("否"),
                                  redoAfterUndo ? QStringLiteral("是") : QStringLiteral("否"));
            }
        } catch (const std::exception& ex) {
            lines << QStringLiteral("编辑命令抛出异常：") + QString::fromUtf8(ex.what());
        } catch (...) {
            lines << QStringLiteral("编辑命令抛出了未知异常。");
        }
    }

    delete presenter;
    return lines.join(QStringLiteral("\n"));
}
