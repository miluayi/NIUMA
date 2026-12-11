/**
 * @file HeatmapWidget.cpp
 * @brief 工作密度热力图控件实现
 *
 * 绘制 12 行（月）× 变长列（每月实际天数）网格，5 级颜色映射，
 * 顶部绘制日期刻度（1, 5, 10, 15, 20, 25, 30），动态自适应高度确保图例永不遮挡网格，
 * 周末采用克制的冷灰蓝细描边，悬停 tooltip 显示"X月Y日: N 项任务"。
 */
#include "HeatmapWidget.h"

#include <QBrush>
#include <QFont>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QResizeEvent>
#include <QToolTip>

namespace {
constexpr int kLeftMargin   = 48;   // 月份标签宽度
constexpr int kTopMargin    = 28;   // 顶部日期刻度区高度
constexpr int kCellGap      = 3;    // 单元格间距
constexpr int kRowGap       = 8;    // 行间距
constexpr int kBottomMargin = 42;   // 底部图例区高度
constexpr int kRightPadding = 16;   // 右侧留白
constexpr int kMinCellSize  = 14;
constexpr int kMaxCellSize  = 24;
}

HeatmapWidget::HeatmapWidget(QWidget *parent)
    : QWidget(parent)
    , year_(QDate::currentDate().year())
    , today_(QDate::currentDate())
{
    for (int m = 0; m < 12; ++m) {
        daysInMonth_[m] = QDate(year_, m + 1, 1).daysInMonth();
        for (int d = 0; d < 31; ++d) {
            grid_[m][d] = 0;
        }
    }

    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::MinimumExpanding);
    syncMinimumHeight();
}

int HeatmapWidget::computedCellSize(int totalWidth) const
{
    const int availableWidth = totalWidth - kLeftMargin - kRightPadding;
    const int raw = (availableWidth - kCellGap * 30) / 31;
    return qBound(kMinCellSize, raw, kMaxCellSize);
}

void HeatmapWidget::syncMinimumHeight()
{
    const int cellSize = computedCellSize(width() > 0 ? width() : sizeHint().width());
    const int requiredHeight = kTopMargin + 12 * (cellSize + kRowGap) - kRowGap + kBottomMargin;
    if (minimumHeight() != requiredHeight) {
        setMinimumHeight(requiredHeight);
    }
}

void HeatmapWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    syncMinimumHeight();
}

void HeatmapWidget::setData(const QList<HeatmapData> &data, int year)
{
    year_ = year;
    today_ = QDate::currentDate();

    for (int m = 0; m < 12; ++m) {
        daysInMonth_[m] = QDate(year_, m + 1, 1).daysInMonth();
        for (int d = 0; d < 31; ++d) {
            grid_[m][d] = 0;
        }
    }

    for (const HeatmapData &item : data) {
        if (!item.date.isValid()) {
            continue;
        }
        const int month = item.date.month();
        const int day = item.date.day();
        if (month >= 1 && month <= 12 && day >= 1 && day <= 31) {
            grid_[month - 1][day - 1] += item.count;
        }
    }

    update();
}

QSize HeatmapWidget::sizeHint() const
{
    const int defaultCell = 22;
    const int width = kLeftMargin + 31 * (defaultCell + kCellGap) - kCellGap + kRightPadding;
    const int height = kTopMargin + 12 * (defaultCell + kRowGap) - kRowGap + kBottomMargin;
    return QSize(width, height);
}

QSize HeatmapWidget::minimumSizeHint() const
{
    return QSize(kLeftMargin + 28 * (kMinCellSize + kCellGap) - kCellGap + kRightPadding,
                 kTopMargin + 12 * (kMinCellSize + kRowGap) - kRowGap + kBottomMargin);
}

int HeatmapWidget::colorLevel(int count) const
{
    if (count == 0) return 0;
    if (count <= 2) return 1;
    if (count <= 5) return 2;
    if (count <= 9) return 3;
    return 4;
}

QColor HeatmapWidget::levelColor(int level) const
{
    switch (level) {
        case 0:  return QColor("#F1F5F9");
        case 1:  return QColor("#D1FAE5");
        case 2:  return QColor("#6EE7B7");
        case 3:  return QColor("#34D399");
        case 4:  return QColor("#059669");
        default: return QColor("#F1F5F9");
    }
}

void HeatmapWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const int cellSize = computedCellSize(width());
    const int gridBottom = kTopMargin + 12 * (cellSize + kRowGap) - kRowGap;

    // --- 顶部日期刻度（1, 5, 10, 15, 20, 25, 30）---
    QFont tickFont(QStringLiteral("Segoe UI"));
    tickFont.setPixelSize(11);
    tickFont.setStyleName(QStringLiteral("Normal"));
    painter.setFont(tickFont);
    painter.setPen(QColor("#64748B"));
    const int ticks[] = {1, 5, 10, 15, 20, 25, 30};
    for (int day : ticks) {
        const int x = kLeftMargin + (day - 1) * (cellSize + kCellGap);
        painter.drawText(QRect(x - 6, 4, cellSize + 12, kTopMargin - 8),
                         Qt::AlignCenter,
                         QStringLiteral("%1日").arg(day));
    }

    // --- 月份标签（左侧，1月..12月）---
    QFont labelFont(QStringLiteral("Segoe UI"));
    labelFont.setPixelSize(12);
    labelFont.setStyleName(QStringLiteral("Normal"));
    painter.setFont(labelFont);
    painter.setPen(QColor("#475569"));
    for (int m = 0; m < 12; ++m) {
        const int y = kTopMargin + m * (cellSize + kRowGap) + cellSize / 2;
        painter.drawText(QRect(0, y - 9, kLeftMargin - 8, 18),
                         Qt::AlignRight | Qt::AlignVCenter,
                         QStringLiteral("%1月").arg(m + 1));
    }

    // --- 单元格绘制 ---
    cells_.clear();
    for (int m = 0; m < 12; ++m) {
        const int days = daysInMonth_[m];
        const int y = kTopMargin + m * (cellSize + kRowGap);

        for (int d = 0; d < days; ++d) {
            const int day = d + 1;
            const int x = kLeftMargin + d * (cellSize + kCellGap);
            const QRect rect(x, y, cellSize, cellSize);
            const QDate cellDate(year_, m + 1, day);
            const bool isWeekend = (cellDate.dayOfWeek() == 6 || cellDate.dayOfWeek() == 7);
            const bool isActive = !(year_ == today_.year() && cellDate > today_);

            if (isActive) {
                const int count = grid_[m][d];
                const int level = colorLevel(count);
                // 周末无任务时使用柔和淡蓝灰底并加细描边，有任务时叠加淡灰蓝外圈避免与绿块撞色
                const QColor fillColor = (level == 0 && isWeekend)
                    ? QColor("#E2E8F0")
                    : levelColor(level);
                painter.setBrush(QBrush(fillColor));
                if (isWeekend) {
                    painter.setPen(QPen(QColor("#94A3B8"), 1));
                    painter.drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
                } else {
                    painter.setPen(Qt::NoPen);
                    painter.drawRoundedRect(rect, 3, 3);
                }

                cells_.append({rect, m + 1, day, count, true});
            } else {
                painter.setBrush(QBrush(QColor("#FAFBFC")));
                painter.setPen(QPen(QColor(isWeekend ? "#CBD5E1" : "#E2E8F0"), 1, Qt::DashLine));
                painter.drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);

                cells_.append({rect, m + 1, day, 0, false});
            }
        }
    }

    // --- 图例（锚定在 12 月行正下方，永不遮挡热力格）---
    const int legendY = gridBottom + 14;
    const int legendCellSize = 14;
    const int legendGap = 4;

    QFont legendFont(QStringLiteral("Segoe UI"));
    legendFont.setPixelSize(12);
    legendFont.setStyleName(QStringLiteral("Normal"));
    painter.setFont(legendFont);

    const int scaleBlockW = 20 + 5 * (legendCellSize + legendGap) - legendGap + 20;
    const int weekendBlockW = 54;
    const int totalLegendW = weekendBlockW + 18 + scaleBlockW;
    const int legendStartX = qMax(kLeftMargin, width() - totalLegendW - kRightPadding);

    // 周末图例
    painter.setBrush(QColor("#E2E8F0"));
    painter.setPen(QPen(QColor("#94A3B8"), 1));
    painter.drawRoundedRect(QRectF(legendStartX + 0.5, legendY + 1.5, legendCellSize - 1, legendCellSize - 1), 3, 3);
    painter.setPen(QColor("#475569"));
    painter.drawText(QRect(legendStartX + legendCellSize + 6, legendY, 36, 16),
                     Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("周末"));

    // 少 → 5 色块 → 多
    const int scaleStartX = legendStartX + weekendBlockW + 18;
    painter.drawText(QRect(scaleStartX, legendY, 20, 16), Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("少"));

    painter.setPen(Qt::NoPen);
    int blockX = scaleStartX + 20;
    for (int lv = 0; lv < 5; ++lv) {
        painter.setBrush(QBrush(levelColor(lv)));
        painter.drawRoundedRect(QRect(blockX, legendY + 1, legendCellSize, legendCellSize), 3, 3);
        blockX += legendCellSize + legendGap;
    }

    painter.setPen(QColor("#475569"));
    painter.drawText(QRect(blockX + 2, legendY, 20, 16), Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("多"));
}

void HeatmapWidget::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint pos = event->pos();
    for (const CellInfo &info : cells_) {
        if (info.rect.contains(pos)) {
            const QString tip = info.active
                ? QStringLiteral("%1月%2日: %3 项任务").arg(info.month).arg(info.day).arg(info.count)
                : QStringLiteral("%1月%2日（未经过）").arg(info.month).arg(info.day);
            QToolTip::showText(event->globalPos(), tip, this);
            return;
        }
    }
    QToolTip::hideText();
    QWidget::mouseMoveEvent(event);
}
