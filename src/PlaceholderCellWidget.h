#pragma once

#include "CellType.h"

#include <QFrame>
#include <QString>

class QFontMetrics;
class QLabel;

/// 单元格的三种视觉状态。只影响绘制，不改变尺寸：
/// 边框和色条都画在内边距里，切换状态不会让虚拟化重算高度。
enum class CellVisualState {
    Normal,
    Selected,
    Editing,
};

/// 占位单元格的文本内容。
///
/// 内容由视图生成并保存，不由 widget 持有：不可见的单元格没有 widget，
/// 但它的高度仍然必须算得出来。这是虚拟化成立的前提。
///
/// serial 是创建时分配的序号，不是单元格在文档中的位置。
/// 因此插入、删除和移动都不会改变已有单元格的文本，
/// 标签上的数字跟着单元格走，用肉眼就能看出排序操作是否生效。
QString placeholderCellText(CellType type, int serial, bool wrapping);

/// 不创建 widget 就能算出的单元格高度。
///
/// 结果必须与 PlaceholderCellWidget 的实际渲染一致，因此两者共用本文件里的边距常量。
int placeholderCellHeight(const QFontMetrics& metrics, CellType type, const QString& text,
                          int cellWidth, bool wrapping);

/// 阶段 1 的占位单元格，只负责占据版面并显示类型。
///
/// 它可以复用：滚出可见区域的 widget 回到视图的池中，再用 setCell 装上另一个单元格的内容。
/// 几何尺寸由视图直接 setGeometry 给定，widget 不参与任何父级布局计算。
class PlaceholderCellWidget : public QFrame {
    Q_OBJECT

public:
    explicit PlaceholderCellWidget(QWidget* parent = nullptr);

    /// wrapping 为真时，Text 单元格自动换行且高度由内容决定。
    /// 固定高度的占位单元格会低估布局开销，所以测量必须覆盖换行这一路。
    void setCell(CellType type, const QString& text, bool wrapping);

    /// 普通、选中、编辑。复用过来的 widget 会带着上一个单元格的状态，
    /// 调用方每次物化都要显式设定。
    void setVisualState(CellVisualState state);
    CellVisualState visualState() const { return m_state; }

    CellType cellType() const { return m_type; }
    /// 当前显示的文本。复用 widget 时它必须与所装单元格一致。
    QString text() const;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    CellType m_type = CellType::Text;
    CellVisualState m_state = CellVisualState::Normal;
    QLabel* m_label;
};
