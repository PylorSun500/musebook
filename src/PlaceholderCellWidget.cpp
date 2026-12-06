#include "PlaceholderCellWidget.h"

#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPalette>

namespace {

/// 单元格内部边距。高度计算与实际渲染必须用同一组数值，
/// 否则虚拟化分配的槽位会与 widget 的真实高度错开。
///
/// 垂直方向收到 4：文字和边框之间仍留得开，不再用内边距制造留白。
/// 水平 8 能放下左侧色条（3）并在色条和文字之间留出空隙。
constexpr int horizontalPadding = 8;
constexpr int verticalPadding = 4;

/// 当前单元格的左侧标记宽度。画在内边距里，不占文字宽度，因此不影响高度计算。
constexpr int currentMarkerWidth = 3;

/// 标签的对齐与换行标志。测量与渲染用同一组标志，理由同上。
constexpr Qt::Alignment labelAlignment = Qt::AlignLeft | Qt::AlignTop;

/// 画上去的视觉边框不进入布局，三种状态因此同高。
/// 这里仍然询问 QFrame 的 frameWidth：一旦改回带框的 QFrame，边框会重新占用空间，
/// 高度计算必须跟着变。写死 0 会在那一天让每个单元格错开一圈像素。
int frameThickness() {
    static const int thickness = [] {
        const PlaceholderCellWidget probe;
        return probe.frameWidth();
    }();
    return thickness;
}

QString typeName(CellType type) {
    switch (type) {
    case CellType::Text:
        return QStringLiteral("Text");
    case CellType::Score:
        return QStringLiteral("Score");
    case CellType::Media:
        return QStringLiteral("Media");
    }
    return QStringLiteral("Unknown");
}

/// 三种类型给不同高度，让滚动测试面对不均匀的行高，
/// 这比等高单元格更接近真实文档。
/// 这是内容占位，不是控件留白：文本、乐谱、媒体将来占用的块高不同，所以不随间距一起改小。
int preferredHeight(CellType type) {
    switch (type) {
    case CellType::Text:
        return 72;
    case CellType::Score:
        return 120;
    case CellType::Media:
        return 160;
    }
    return 72;
}

/// 长度不等的段落，让换行计算面对不同的文本量。
QString sampleParagraph(int index) {
    static const QString base =
        QStringLiteral("大调音阶的全音与半音排列是三四级之间与七八级之间为半音，其余为全音。"
                       "这一结构决定了调式的色彩，也是理解调性和声的起点。");
    const int repeat = 1 + (index % 4);
    QString text = QStringLiteral("%1  ·  Text\n").arg(index);
    for (int i = 0; i < repeat; ++i) {
        text += base;
    }
    return text;
}

/// 换行高度由内容决定，固定高度不由内容决定。两处都要判断，因此集中在这里。
bool wrapsContent(CellType type, bool wrapping) {
    return wrapping && type == CellType::Text;
}

QColor mixColors(const QColor& base, const QColor& accent, int accentWeight, int total) {
    const int baseWeight = total - accentWeight;
    return QColor((base.red() * baseWeight + accent.red() * accentWeight) / total,
                  (base.green() * baseWeight + accent.green() * accentWeight) / total,
                  (base.blue() * baseWeight + accent.blue() * accentWeight) / total);
}

/// 1px 边框画在 widget 内侧，不改变几何，因此选中和编辑可以随时开关。
void fillBorder(QPainter& painter, const QRect& area, const QColor& color) {
    constexpr int thickness = 1;
    painter.fillRect(area.left(), area.top(), area.width(), thickness, color);
    painter.fillRect(area.left(), area.bottom() - thickness + 1, area.width(), thickness, color);
    painter.fillRect(area.left(), area.top(), thickness, area.height(), color);
    painter.fillRect(area.right() - thickness + 1, area.top(), thickness, area.height(), color);
}

} // namespace

QString placeholderCellText(CellType type, int serial, bool wrapping) {
    if (wrapsContent(type, wrapping)) {
        return sampleParagraph(serial);
    }
    return QStringLiteral("%1  ·  %2").arg(serial).arg(typeName(type));
}

int placeholderCellHeight(const QFontMetrics& metrics, CellType type, const QString& text,
                          int cellWidth, bool wrapping) {
    if (!wrapsContent(type, wrapping)) {
        return preferredHeight(type);
    }

    const int available = cellWidth - 2 * (horizontalPadding + frameThickness());
    if (available <= 0) {
        return preferredHeight(type);
    }

    const QRect bounds =
        metrics.boundingRect(QRect(0, 0, available, 0), Qt::TextWordWrap | labelAlignment, text);
    return bounds.height() + 2 * (verticalPadding + frameThickness());
}

PlaceholderCellWidget::PlaceholderCellWidget(QWidget* parent)
    : QFrame(parent), m_label(new QLabel(this)) {
    // 边框由 paintEvent 按状态绘制。用 QFrame 的样式框会让三种状态共用同一种凹槽，
    // 而且框的像素会计入高度，选中时无法只改颜色。
    setFrameShape(QFrame::NoFrame);
    setAttribute(Qt::WA_OpaquePaintEvent);

    // 占位单元格没有任何自己的交互，鼠标事件一律上传到 viewport，
    // 由视图根据落点决定当前单元格。widget 被复用，它不知道自己是第几个，
    // 让视图统一处理比给每个 widget 维护位置更简单。
    // 阶段 2 的单元格具备编辑能力后，这里需要改为各自处理。
    setAttribute(Qt::WA_TransparentForMouseEvents);
    m_label->setAttribute(Qt::WA_TransparentForMouseEvents);

    m_label->setAlignment(labelAlignment);

    auto* layout = new QHBoxLayout(this);
    layout->setSpacing(0);
    layout->setContentsMargins(horizontalPadding, verticalPadding, horizontalPadding,
                               verticalPadding);
    layout->addWidget(m_label);
}

void PlaceholderCellWidget::setCell(CellType type, const QString& text, bool wrapping) {
    m_type = type;
    m_label->setWordWrap(wrapsContent(type, wrapping));
    m_label->setText(text);
}

QString PlaceholderCellWidget::text() const {
    return m_label->text();
}

void PlaceholderCellWidget::setVisualState(CellVisualState state) {
    if (m_state == state) {
        return;
    }
    m_state = state;
    update();
}

void PlaceholderCellWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    const QRect area = rect();
    const QPalette pal = palette();
    const QColor window = pal.color(QPalette::Window);
    const QColor highlight = pal.color(QPalette::Highlight);

    // 普通：与页面同色，边框只从页面色走向 Mid 的三分之二。
    // 原先的 StyledPanel 直接用 Mid，一排单元格看起来是盒子；淡一档后边界还在，但退后了。
    QColor fill = window;
    QColor border = mixColors(window, pal.color(QPalette::Mid), 2, 3);
    bool drawBorder = true;
    bool drawMarker = false;

    switch (m_state) {
    case CellVisualState::Normal:
        break;
    case CellVisualState::Selected:
        // 整格淡底比单独一条色条更容易被找到。不画方框，避免和编辑状态抢同一个轮廓。
        fill = mixColors(window, highlight, 1, 4);
        drawBorder = false;
        drawMarker = true;
        break;
    case CellVisualState::Editing:
        // Base 是输入区的底色，强调色细边是焦点。左侧色条保留，当前格在两种状态里都能认出来。
        fill = pal.color(QPalette::Base);
        border = highlight;
        drawMarker = true;
        break;
    }

    painter.fillRect(area, fill);
    if (drawBorder) {
        fillBorder(painter, area, border);
    }
    if (drawMarker) {
        painter.fillRect(QRect(area.left(), area.top(), currentMarkerWidth, area.height()),
                         highlight);
    }
}
