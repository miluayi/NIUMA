/**
 * @file TitleBar.cpp
 * @brief 自定义标题栏实现（含全局搜索内置放大镜、Top-5 候选下拉及最大化拖出还原）
 */
#include "TitleBar.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QStyleOptionButton>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>
#include <functional>

namespace {

constexpr int kRoleRowType = Qt::UserRole + 10;   // 0=candidate, 1=footer, 2=empty
constexpr int kRoleKind = Qt::UserRole + 11;
constexpr int kRoleId = Qt::UserRole + 12;
constexpr int kRoleCode = Qt::UserRole + 13;
constexpr int kRoleTitle = Qt::UserRole + 14;
constexpr int kRoleCategory = Qt::UserRole + 15;
constexpr int kRoleStatus = Qt::UserRole + 16;
constexpr int kRoleHint = Qt::UserRole + 17;
constexpr int kRoleIsKey = Qt::UserRole + 18;
constexpr int kRoleKeyword = Qt::UserRole + 19;

class AppLogoLabel final : public QLabel {
public:
    explicit AppLogoLabel(QWidget *parent) : QLabel(parent), icon_(":/icons/app-icon.svg") {}
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        icon_.paint(&painter, rect(), Qt::AlignCenter, QIcon::Normal);
    }
private:
    QIcon icon_;
};

class WindowControlButton final : public QPushButton {
public:
    enum Glyph { Minimize, Maximize, Close };
    WindowControlButton(Glyph glyph, QWidget *parent) : QPushButton(parent), glyph_(glyph) {}
protected:
    void paintEvent(QPaintEvent *event) override {
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        // Do not delegate pressed/focused backgrounds to the OS button theme.
        if (isEnabled() && (isDown() || underMouse())) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(isDown()
                ? QColor(glyph_ == Close ? "#D8DEE8" : "#E1E7F0")
                : QColor("#E5EAF2"));
            painter.drawRoundedRect(rect(), 4, 4);
        }
        QStyleOptionButton option;
        initStyleOption(&option);
        if ((option.state & QStyle::State_HasFocus) && (option.state & QStyle::State_KeyboardFocusChange)) {
            painter.setPen(QPen(QColor("#2463EB"), 1));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 4, 4);
        }
        if (glyph_ == Close) {
            static const QIcon closeIcon(":/icons/window-close.svg");
            closeIcon.paint(&painter, QRect((width() - 14) / 2, (height() - 14) / 2, 14, 14),
                            Qt::AlignCenter, QIcon::Normal);
            return;
        }
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#171717"), 1));
        painter.setBrush(Qt::NoBrush);
        painter.translate((width() - 10) / 2.0 + .5, (height() - 10) / 2.0 + .5);
        if (glyph_ == Minimize) {
            painter.drawLine(QPointF(0, 5), QPointF(9, 5));
        } else if (property("windowControlRestore").toBool()) {
            painter.drawLine(QPointF(2, 1), QPointF(2, 0));
            painter.drawLine(QPointF(2, 0), QPointF(9, 0));
            painter.drawLine(QPointF(9, 0), QPointF(9, 7));
            painter.drawLine(QPointF(9, 7), QPointF(8, 7));
            painter.drawRect(QRectF(0, 2, 7, 7));
        } else {
            painter.drawRect(QRectF(0, 0, 9, 9));
        }
    }
private:
    Glyph glyph_;
};

void categoryPillColors(const QString &category, QColor &bg, QColor &fg)
{
    if (category == QStringLiteral("催")) {
        bg = QColor("#F5EBFF"); fg = QColor("#7E22CE");
    } else if (category == QStringLiteral("查")) {
        bg = QColor("#EFF6FF"); fg = QColor("#1D4ED8");
    } else if (category == QStringLiteral("报")) {
        bg = QColor("#FFF7ED"); fg = QColor("#C2410C");
    } else if (category == QStringLiteral("办")) {
        bg = QColor("#ECFDF5"); fg = QColor("#047857");
    } else {
        bg = QColor("#F1F5F9"); fg = QColor("#334155");
    }
}

void statusPillColors(const QString &status, QColor &bg, QColor &fg)
{
    if (status == QStringLiteral("进行中")) {
        bg = QColor("#FFF3C4"); fg = QColor("#92400E");
    } else if (status == QStringLiteral("已完成")) {
        bg = QColor("#DDF8E7"); fg = QColor("#14532D");
    } else if (status == QStringLiteral("他人办理")) {
        bg = QColor("#EFF6FF"); fg = QColor("#1D4ED8");
    } else {
        bg = QColor("#F1F5F9"); fg = QColor("#475569");
    }
}

class SearchCandidateDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const int rowType = index.data(kRoleRowType).toInt();
        if (rowType == 1) return QSize(option.rect.width(), 38);
        if (rowType == 2) return QSize(option.rect.width(), 44);
        const QString hint = index.data(kRoleHint).toString();
        return QSize(option.rect.width(), hint.isEmpty() ? 46 : 58);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const int rowType = index.data(kRoleRowType).toInt();
        const bool selected = (option.state & QStyle::State_Selected) || (option.state & QStyle::State_MouseOver);
        const QRectF itemRect = QRectF(option.rect).adjusted(4, 2, -4, -2);

        if (rowType == 2) {
            QFont f = option.font;
            f.setPixelSize(13);
            painter->setFont(f);
            painter->setPen(QColor("#64748B"));
            painter->drawText(itemRect, Qt::AlignCenter, index.data(Qt::DisplayRole).toString());
            painter->restore();
            return;
        }

        if (selected) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor("#EFF6FF"));
            painter->drawRoundedRect(itemRect, 6, 6);
        }

        if (rowType == 1) {
            painter->setPen(QPen(QColor("#E2E8F0"), 1));
            painter->drawLine(QPointF(option.rect.left() + 8, option.rect.top() + 0.5),
                              QPointF(option.rect.right() - 8, option.rect.top() + 0.5));
            QFont f = option.font;
            f.setPixelSize(13);
            painter->setFont(f);
            painter->setPen(QColor("#2463EB"));
            painter->drawText(itemRect, Qt::AlignCenter, index.data(Qt::DisplayRole).toString());
            painter->restore();
            return;
        }

        const QString category = index.data(kRoleCategory).toString();
        const QString title = index.data(kRoleTitle).toString();
        const QString code = index.data(kRoleCode).toString();
        const QString status = index.data(kRoleStatus).toString();
        const QString hint = index.data(kRoleHint).toString();
        const bool isKey = index.data(kRoleIsKey).toBool();
        const QString keyword = index.data(kRoleKeyword).toString();

        const int leftPad = 10;
        const int rightPad = 10;
        const qreal topRowY = hint.isEmpty() ? itemRect.center().y() : itemRect.top() + 18;

        // 左侧分类/类型胶囊
        QFont badgeFont = option.font;
        badgeFont.setPixelSize(12);
        const QFontMetrics badgeFm(badgeFont);
        const int badgeW = qMax(26, badgeFm.horizontalAdvance(category) + 12);
        const int badgeH = 22;
        const QRectF badgeRect(itemRect.left() + leftPad, topRowY - badgeH / 2.0, badgeW, badgeH);
        QColor catBg, catFg;
        categoryPillColors(category, catBg, catFg);
        painter->setPen(Qt::NoPen);
        painter->setBrush(catBg);
        painter->drawRoundedRect(badgeRect, 5, 5);
        painter->setFont(badgeFont);
        painter->setPen(catFg);
        painter->drawText(badgeRect, Qt::AlignCenter, category);

        // 右侧状态胶囊 + 编号
        qreal rightEdge = itemRect.right() - rightPad;
        if (!status.isEmpty()) {
            const int statusW = badgeFm.horizontalAdvance(status) + 12;
            const QRectF statusRect(rightEdge - statusW, topRowY - 10, statusW, 20);
            QColor stBg, stFg;
            statusPillColors(status, stBg, stFg);
            painter->setPen(Qt::NoPen);
            painter->setBrush(stBg);
            painter->drawRoundedRect(statusRect, 4, 4);
            painter->setFont(badgeFont);
            painter->setPen(stFg);
            painter->drawText(statusRect, Qt::AlignCenter, status);
            rightEdge = statusRect.left() - 8;
        }
        if (!code.isEmpty()) {
            QFont codeFont = option.font;
            codeFont.setPixelSize(12);
            const QFontMetrics codeFm(codeFont);
            const int codeW = codeFm.horizontalAdvance(code);
            const QRectF codeRect(rightEdge - codeW, topRowY - 10, codeW, 20);
            painter->setFont(codeFont);
            painter->setPen(QColor("#64748B"));
            painter->drawText(codeRect, Qt::AlignVCenter | Qt::AlignRight, code);
            rightEdge = codeRect.left() - 10;
        }

        // 中间标题（带【重点】标识与匹配关键词蓝色高亮）
        qreal textX = badgeRect.right() + 10;
        const qreal availW = qMax<qreal>(40.0, rightEdge - textX);
        QFont titleFont = option.font;
        titleFont.setPixelSize(13);
        const QFontMetrics titleFm(titleFont);
        painter->setFont(titleFont);

        qreal cursorX = textX;
        qreal remainingW = availW;
        if (isKey) {
            const QString keyPrefix = QStringLiteral("【重点】");
            const int kw = titleFm.horizontalAdvance(keyPrefix);
            if (kw < remainingW) {
                painter->setPen(QColor("#DC2626"));
                painter->drawText(QRectF(cursorX, topRowY - 11, kw, 22),
                                  Qt::AlignVCenter | Qt::AlignLeft, keyPrefix);
                cursorX += kw;
                remainingW -= kw;
            }
        }

        const QString elidedTitle = titleFm.elidedText(title, Qt::ElideRight, qRound(remainingW));
        const int matchPos = keyword.isEmpty() ? -1 : elidedTitle.indexOf(keyword, 0, Qt::CaseInsensitive);
        if (matchPos >= 0) {
            const QString before = elidedTitle.left(matchPos);
            const QString match = elidedTitle.mid(matchPos, qMin(keyword.length(), elidedTitle.length() - matchPos));
            const QString after = elidedTitle.mid(matchPos + match.length());
            const int beforeW = titleFm.horizontalAdvance(before);
            const int matchW = titleFm.horizontalAdvance(match);
            if (!before.isEmpty()) {
                painter->setPen(QColor("#111827"));
                painter->drawText(QRectF(cursorX, topRowY - 11, beforeW + 2, 22),
                                  Qt::AlignVCenter | Qt::AlignLeft, before);
                cursorX += beforeW;
            }
            if (!match.isEmpty()) {
                painter->setPen(QColor("#2463EB"));
                painter->drawText(QRectF(cursorX, topRowY - 11, matchW + 2, 22),
                                  Qt::AlignVCenter | Qt::AlignLeft, match);
                cursorX += matchW;
            }
            if (!after.isEmpty()) {
                painter->setPen(QColor("#111827"));
                painter->drawText(QRectF(cursorX, topRowY - 11, qMax<qreal>(0, rightEdge - cursorX), 22),
                                  Qt::AlignVCenter | Qt::AlignLeft, after);
            }
        } else {
            painter->setPen(QColor("#111827"));
            painter->drawText(QRectF(cursorX, topRowY - 11, remainingW, 22),
                              Qt::AlignVCenter | Qt::AlignLeft, elidedTitle);
        }

        // 第二行命中提示（如“命中附件：xxx.xlsx”或“来源：xxx”）
        if (!hint.isEmpty()) {
            QFont hintFont = option.font;
            hintFont.setPixelSize(12);
            const QFontMetrics hintFm(hintFont);
            const QRectF hintRect(textX, itemRect.top() + 33, itemRect.right() - rightPad - textX, 18);
            painter->setFont(hintFont);
            painter->setPen(QColor("#64748B"));
            painter->drawText(hintRect, Qt::AlignVCenter | Qt::AlignLeft,
                              hintFm.elidedText(hint, Qt::ElideRight, qRound(hintRect.width())));
        }

        painter->restore();
    }
};

} // namespace

class TitleBar::SearchPopup final : public QWidget {
public:
    explicit SearchPopup(QWidget *owner)
        : QWidget(owner, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus)
    {
        setObjectName(QStringLiteral("shellSearchPopup"));
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TranslucentBackground);
        setAutoFillBackground(false);

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(12, 12, 12, 12);
        layout->setSpacing(0);

        list_ = new QListWidget(this);
        list_->setObjectName(QStringLiteral("shellSearchPopupList"));
        list_->setFrameShape(QFrame::NoFrame);
        list_->setFocusPolicy(Qt::NoFocus);
        list_->setMouseTracking(true);
        list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list_->setItemDelegate(new SearchCandidateDelegate(list_));
        list_->setStyleSheet(QStringLiteral(
            "QListWidget#shellSearchPopupList { background:transparent; border:none; outline:none; padding:2px; }"
            "QListWidget#shellSearchPopupList::item { border:none; background:transparent; }"));
        layout->addWidget(list_);

        connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
            if (!item) return;
            const int rowType = item->data(kRoleRowType).toInt();
            if (rowType == 0 && onCandidateClicked) {
                onCandidateClicked(item->data(kRoleKind).toInt(), item->data(kRoleId).toInt());
            } else if (rowType == 1 && onFooterClicked) {
                onFooterClicked();
            }
        });
    }

    std::function<void(int, int)> onCandidateClicked;
    std::function<void()> onFooterClicked;

    void setResults(const QString &keyword,
                    const QList<TitleBar::SearchCandidate> &candidates,
                    int totalCount)
    {
        list_->clear();
        list_->setCurrentRow(-1);

        if (candidates.isEmpty()) {
            auto *empty = new QListWidgetItem(QStringLiteral("未找到匹配的任务或参考资料"), list_);
            empty->setFlags(Qt::NoItemFlags);
            empty->setData(kRoleRowType, 2);
            return;
        }

        const int count = qMin(5, candidates.size());
        for (int i = 0; i < count; ++i) {
            const auto &c = candidates.at(i);
            auto *item = new QListWidgetItem(c.title, list_);
            item->setData(kRoleRowType, 0);
            item->setData(kRoleKind, c.kind);
            item->setData(kRoleId, c.id);
            item->setData(kRoleCode, c.code);
            item->setData(kRoleTitle, c.title);
            item->setData(kRoleCategory, c.category);
            item->setData(kRoleStatus, c.status);
            item->setData(kRoleHint, c.matchHint);
            item->setData(kRoleIsKey, c.isKey);
            item->setData(kRoleKeyword, keyword);
        }

        if (totalCount > count) {
            auto *footer = new QListWidgetItem(
                QStringLiteral("查看全部 %1 条相关结果 →").arg(totalCount), list_);
            footer->setData(kRoleRowType, 1);
        }
    }

    void showBelow(QLineEdit *anchor)
    {
        if (!anchor || !anchor->isVisible()) return;
        const int popupW = qBound(420, anchor->width() + 140, 560);
        int contentH = 4;
        for (int i = 0; i < list_->count(); ++i) {
            contentH += list_->itemDelegate()->sizeHint(QStyleOptionViewItem(), list_->model()->index(i, 0)).height();
        }
        const int popupH = contentH + 24;
        resize(popupW, popupH);

        QPoint pos = anchor->mapToGlobal(QPoint(0, anchor->height() + 4)) - QPoint(8, 8);
        if (QScreen *screen = QGuiApplication::screenAt(anchor->mapToGlobal(QPoint(0, 0)))) {
            const QRect avail = screen->availableGeometry();
            pos.setX(qBound(avail.left(), pos.x(), qMax(avail.left(), avail.right() - popupW + 1)));
            if (pos.y() + popupH > avail.bottom() + 1) {
                pos.setY(anchor->mapToGlobal(QPoint(0, 0)).y() - popupH + 4);
            }
        }
        move(pos);
        show();
        raise();
    }

    void moveSelection(int delta)
    {
        if (!isVisible() || list_->count() == 0) return;
        // 仅允许在可选项之间移动
        QList<int> selectable;
        for (int i = 0; i < list_->count(); ++i) {
            if (list_->item(i)->flags() & Qt::ItemIsEnabled) {
                selectable.append(i);
            }
        }
        if (selectable.isEmpty()) return;
        const int cur = list_->currentRow();
        const int pos = selectable.indexOf(cur);
        if (pos < 0) {
            list_->setCurrentRow(delta > 0 ? selectable.first() : selectable.last());
            return;
        }
        const int nextPos = pos + delta;
        if (nextPos < 0 || nextPos >= selectable.size()) {
            list_->setCurrentRow(-1);
        } else {
            list_->setCurrentRow(selectable.at(nextPos));
        }
    }

    bool activateSelected()
    {
        if (!isVisible()) return false;
        QListWidgetItem *item = list_->currentItem();
        if (!item || !(item->flags() & Qt::ItemIsEnabled)) return false;
        const int rowType = item->data(kRoleRowType).toInt();
        if (rowType == 0 && onCandidateClicked) {
            onCandidateClicked(item->data(kRoleKind).toInt(), item->data(kRoleId).toInt());
            return true;
        }
        if (rowType == 1 && onFooterClicked) {
            onFooterClicked();
            return true;
        }
        return false;
    }

    QListWidget *listWidget() const { return list_; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(rect(), Qt::transparent);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);

        const QRectF body = QRectF(rect()).adjusted(8.5, 8.5, -8.5, -8.5);
        painter.setPen(Qt::NoPen);
        for (int spread = 7; spread >= 1; --spread) {
            painter.setBrush(QColor(30, 45, 65, spread < 4 ? 7 : 3));
            painter.drawRoundedRect(body.translated(0, 1).adjusted(-spread, -spread, spread, spread),
                                    8 + spread, 8 + spread);
        }
        painter.setPen(QPen(QColor("#DCE3EF"), 1));
        painter.setBrush(Qt::white);
        painter.drawRoundedRect(body, 8, 8);
    }

private:
    QListWidget *list_ = nullptr;
};

TitleBar::TitleBar(QWidget *parent)
    : QWidget(parent)
    , titleLabel_(nullptr)
    , btnMinimize_(nullptr)
    , btnMaximize_(nullptr)
    , btnClose_(nullptr)
    , btnBack_(nullptr)
    , btnForward_(nullptr)
    , btnRefresh_(nullptr)
    , btnCreate_(nullptr)
    , searchEdit_(nullptr)
{
    setFixedHeight(52);
    setObjectName("titlebar");

    // NIUMA icon (blue rounded square with "N")
    QLabel *iconLabel = new AppLogoLabel(this);
    iconLabel->setObjectName("titleIcon");
    iconLabel->setFixedSize(30, 30);
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setProperty("appUiNoLabelReset", true);
    iconLabel->setStyleSheet("background:transparent; border:none; padding:0;");

    // NIUMA keeps the product mark regular-weight and reserves the same
    // title slot as the approved shell so navigation controls align consistently.
    titleLabel_ = new QLabel(QStringLiteral("NIUMA"), this);
    QFont titleFont(QStringLiteral("Segoe UI"), 17, QFont::Normal);
    titleLabel_->setFont(titleFont);
    titleLabel_->setFixedWidth(126);
    titleLabel_->setProperty("appUiNoLabelReset", true);
    titleLabel_->setStyleSheet("color:#111827; padding-left:10px; font-size:17pt;");

    // Window control buttons
    btnMinimize_ = new WindowControlButton(WindowControlButton::Minimize, this);
    btnMaximize_ = new WindowControlButton(WindowControlButton::Maximize, this);
    btnClose_ = new WindowControlButton(WindowControlButton::Close, this);
    btnMinimize_->setAccessibleName(QStringLiteral("最小化"));
    btnMaximize_->setAccessibleName(QStringLiteral("最大化"));
    btnClose_->setAccessibleName(QStringLiteral("关闭"));

    btnMinimize_->setObjectName("btnMinimize");
    btnMaximize_->setObjectName("btnMaximize");
    btnMaximize_->setToolTip(QStringLiteral("最大化"));
    btnClose_->setObjectName("btnClose");

    btnBack_ = new QPushButton(QStringLiteral("‹"), this);
    btnForward_ = new QPushButton(QStringLiteral("›"), this);
    btnRefresh_ = new QPushButton(QStringLiteral("↻"), this);
    btnBack_->setObjectName(QStringLiteral("shellBack"));
    btnForward_->setObjectName(QStringLiteral("shellForward"));
    btnRefresh_->setObjectName(QStringLiteral("shellRefresh"));
    for (QPushButton *button : {btnBack_, btnForward_, btnRefresh_}) {
        button->setFixedSize(32, 36);
        button->setCursor(Qt::PointingHandCursor);
    }
    btnBack_->setToolTip(QStringLiteral("后退"));
    btnForward_->setToolTip(QStringLiteral("前进"));
    btnRefresh_->setToolTip(QStringLiteral("刷新当前页面"));

    searchEdit_ = new QLineEdit(this);
    searchEdit_->setObjectName(QStringLiteral("shellSearch"));
    searchEdit_->setPlaceholderText(QStringLiteral("搜索任务、资料、编号或附件名..."));

    // 先添加右侧内置放大镜图标（固定位于最右侧），再添加红色清除按钮（紧邻放大镜左侧）
    searchSubmitAction_ = searchEdit_->addAction(
        QIcon(QStringLiteral(":/icons/search.svg")), QLineEdit::TrailingPosition);
    searchSubmitAction_->setObjectName(QStringLiteral("shellSearchSubmitAction"));
    searchSubmitAction_->setToolTip(QStringLiteral("搜索全部相关结果"));
    connect(searchSubmitAction_, &QAction::triggered, this, [this]() {
        hideSearchPopup();
        const QString text = searchEdit_->text().trimmed();
        if (text.isEmpty()) {
            searchEdit_->setFocus();
            return;
        }
        emit searchSubmitted(text);
    });

    auto *clearSearch = searchEdit_->addAction(
        QIcon(QStringLiteral(":/icons/clear-red.svg")), QLineEdit::TrailingPosition);
    clearSearch->setObjectName(QStringLiteral("shellSearchClearAction"));
    clearSearch->setToolTip(QStringLiteral("清除搜索"));
    clearSearch->setVisible(false);
    connect(clearSearch, &QAction::triggered, this, [this]() {
        searchEdit_->clear();
        hideSearchPopup();
    });
    connect(searchEdit_, &QLineEdit::textChanged, clearSearch, [this, clearSearch](const QString &text) {
        clearSearch->setVisible(!text.isEmpty());
        if (text.trimmed().isEmpty()) {
            if (searchDebounceTimer_) searchDebounceTimer_->stop();
            hideSearchPopup();
        }
    });

    searchDebounceTimer_ = new QTimer(this);
    searchDebounceTimer_->setSingleShot(true);
    searchDebounceTimer_->setInterval(160);
    connect(searchDebounceTimer_, &QTimer::timeout, this, &TitleBar::triggerSearchQuery);
    connect(searchEdit_, &QLineEdit::textEdited, this, [this](const QString &text) {
        if (text.trimmed().isEmpty()) {
            searchDebounceTimer_->stop();
            hideSearchPopup();
        } else {
            searchDebounceTimer_->start();
        }
    });
    searchEdit_->installEventFilter(this);

    searchEdit_->setFixedHeight(38);
    searchEdit_->setMinimumWidth(210);
    searchEdit_->setMaximumWidth(340);

    btnCreate_ = new QPushButton(QStringLiteral("＋ 新建"), this);
    btnCreate_->setObjectName(QStringLiteral("shellCreate"));
    btnCreate_->setFixedSize(82, 38);
    btnCreate_->setCursor(Qt::PointingHandCursor);

    btnMinimize_->setFixedSize(46, 32);
    btnMaximize_->setFixedSize(46, 32);
    btnClose_->setFixedSize(46, 32);

    // Keep the window control glyphs black in every state.
    setStyleSheet(
        "QWidget#titlebar { background:#F5F6FA; border:none; }"
        "QPushButton#btnMinimize, QPushButton#btnMaximize {"
        "  border: none;"
        "  background: transparent;"
        "  font-size: 15px;"
        "  color: #000000;"
        "  border-radius: 4px;"
        "}"
        "QPushButton#btnMinimize:hover, QPushButton#btnMaximize:hover {"
        "  background: #E5EAF2;"
        "}"
        "QPushButton#btnMinimize:pressed, QPushButton#btnMaximize:pressed {"
        "  background: #E1E7F0;"
        "}"
        "QPushButton#btnClose {"
        "  border: none;"
        "  background: transparent;"
        "  font-size: 15px;"
        "  color: #000000;"
        "  border-radius: 4px;"
        "}"
        "QPushButton#btnClose:hover {"
        "  background: #E5EAF2;"
        "}"
        "QPushButton#btnClose:pressed {"
        "  background: #D8DEE8;"
        "}"
    );

    // Layout: icon + title on left, stretch, buttons on right
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(20, 0, 12, 0);
    layout->setSpacing(8);
    layout->addWidget(iconLabel);
    layout->addWidget(titleLabel_);
    layout->addWidget(btnBack_);
    layout->addWidget(btnForward_);
    layout->addWidget(btnRefresh_);
    layout->addWidget(searchEdit_, 1);
    layout->addWidget(btnCreate_);
    layout->addStretch();
    auto *group = new QWidget(this);
    group->setObjectName("windowControlsGroup");
    group->setFixedSize(138, 39);
    auto *column = new QVBoxLayout(group);
    column->setContentsMargins(0, 7, 0, 0);
    column->setSpacing(0);
    auto *controls = new QHBoxLayout;
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(0);
    controls->addWidget(btnMinimize_);
    controls->addWidget(btnMaximize_);
    controls->addWidget(btnClose_);
    column->addLayout(controls);
    layout->addWidget(group, 0, Qt::AlignTop);

    // Signal connections
    connect(btnMinimize_, &QPushButton::clicked, this, &TitleBar::minimizeClicked);
    connect(btnMaximize_, &QPushButton::clicked, this, &TitleBar::maximizeClicked);
    connect(btnClose_, &QPushButton::clicked, this, &TitleBar::closeClicked);
    connect(btnBack_, &QPushButton::clicked, this, &TitleBar::navigateBackClicked);
    connect(btnForward_, &QPushButton::clicked, this, &TitleBar::navigateForwardClicked);
    connect(btnRefresh_, &QPushButton::clicked, this, &TitleBar::refreshClicked);
    connect(btnCreate_, &QPushButton::clicked, this, &TitleBar::createTaskClicked);
    connect(searchEdit_, &QLineEdit::returnPressed, this, &TitleBar::activateCurrentCandidateOrSubmit);
}

TitleBar::~TitleBar()
{
    if (appFilterInstalled_ && qApp) {
        qApp->removeEventFilter(this);
    }
    delete searchPopup_;
}

void TitleBar::triggerSearchQuery()
{
    if (!searchEdit_) return;
    const QString keyword = searchEdit_->text().trimmed();
    if (keyword.isEmpty()) {
        hideSearchPopup();
        return;
    }
    emit searchQueryChanged(keyword);
}

void TitleBar::setSearchCandidates(const QString &keyword,
                                   const QList<SearchCandidate> &candidates,
                                   int totalCount)
{
    if (!searchEdit_) return;
    const QString current = searchEdit_->text().trimmed();
    if (current.isEmpty() || current != keyword.trimmed()) {
        hideSearchPopup();
        return;
    }
    if (!searchPopup_) {
        searchPopup_ = new SearchPopup(window());
        searchPopup_->onCandidateClicked = [this](int kind, int id) {
            hideSearchPopup();
            emit searchCandidateSelected(kind, id);
        };
        searchPopup_->onFooterClicked = [this]() {
            hideSearchPopup();
            emit searchSubmitted(searchEdit_->text().trimmed());
        };
    }
    searchPopup_->setResults(current, candidates, totalCount);
    searchPopup_->showBelow(searchEdit_);
    if (!appFilterInstalled_ && qApp) {
        qApp->installEventFilter(this);
        appFilterInstalled_ = true;
    }
}

void TitleBar::hideSearchPopup()
{
    if (searchPopup_ && searchPopup_->isVisible()) {
        searchPopup_->hide();
    }
    if (appFilterInstalled_ && qApp) {
        qApp->removeEventFilter(this);
        appFilterInstalled_ = false;
    }
}

void TitleBar::activateCurrentCandidateOrSubmit()
{
    if (searchPopup_ && searchPopup_->isVisible() && searchPopup_->activateSelected()) {
        return;
    }
    hideSearchPopup();
    emit searchSubmitted(searchEdit_->text());
}

bool TitleBar::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == searchEdit_) {
        if (event->type() == QEvent::KeyPress) {
            auto *key = static_cast<QKeyEvent *>(event);
            if (key->key() == Qt::Key_Down && searchPopup_ && searchPopup_->isVisible()) {
                searchPopup_->moveSelection(1);
                return true;
            }
            if (key->key() == Qt::Key_Up && searchPopup_ && searchPopup_->isVisible()) {
                searchPopup_->moveSelection(-1);
                return true;
            }
            if (key->key() == Qt::Key_Escape) {
                if (searchPopup_ && searchPopup_->isVisible()) {
                    hideSearchPopup();
                    return true;
                }
                if (!searchEdit_->text().isEmpty()) {
                    searchEdit_->clear();
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonPress) {
            if (!searchEdit_->text().trimmed().isEmpty()
                && (!searchPopup_ || !searchPopup_->isVisible())) {
                QTimer::singleShot(0, this, &TitleBar::triggerSearchQuery);
            }
        }
    } else if (searchPopup_ && searchPopup_->isVisible()) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *widget = qobject_cast<QWidget *>(watched);
            if (widget && widget != searchEdit_ && !searchEdit_->isAncestorOf(widget)
                && widget != searchPopup_ && !searchPopup_->isAncestorOf(widget)) {
                hideSearchPopup();
            }
        } else if (event->type() == QEvent::WindowDeactivate
                   || event->type() == QEvent::Move
                   || event->type() == QEvent::Resize) {
            if (watched == window()) {
                hideSearchPopup();
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void TitleBar::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    hideSearchPopup();
    // Keep equal visible clearance, reduced to 60% of the previous spacing.
    const int center = qRound((height() / 2.0 - 5.0) * 0.6 + 5.0);
    const int right = qMax(0, center - btnClose_->width() / 2);
    if (layout() && layout()->contentsMargins().right() != right)
        layout()->setContentsMargins(20, 0, right, 0);
    if (auto *group = findChild<QWidget *>("windowControlsGroup", Qt::FindDirectChildrenOnly)) {
        const int top = qMax(0, center - btnClose_->height() / 2);
        if (group->layout()->contentsMargins().top() != top)
            group->layout()->setContentsMargins(0, top, 0, 0);
        if (group->height() != top + btnClose_->height())
            group->setFixedHeight(top + btnClose_->height());
    }
}

void TitleBar::setMaximized(bool maximized)
{
    btnMaximize_->setProperty("windowControlRestore", maximized);
    btnMaximize_->setAccessibleName(maximized ? QStringLiteral("还原") : QStringLiteral("最大化"));
    btnMaximize_->update();
    btnMaximize_->setToolTip(maximized ? QStringLiteral("还原") : QStringLiteral("最大化"));
}

void TitleBar::setNavigationEnabled(bool canGoBack, bool canGoForward)
{
    btnBack_->setEnabled(canGoBack);
    btnForward_->setEnabled(canGoForward);
}

void TitleBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && !isInteractiveArea(event->pos())) {
        hideSearchPopup();
        dragPos_ = event->globalPos() - window()->frameGeometry().topLeft();
        draggingTitleBar_ = true;
        event->accept();
        return;
    }
    draggingTitleBar_ = false;
    QWidget::mousePressEvent(event);
}

void TitleBar::mouseMoveEvent(QMouseEvent *event)
{
    if (draggingTitleBar_ && (event->buttons() & Qt::LeftButton)) {
        QWidget *win = window();
        if (win && win->isMaximized()) {
            const qreal ratio = width() > 0
                ? qBound(0.1, static_cast<qreal>(event->pos().x()) / width(), 0.9)
                : 0.5;
            const int grabY = qBound(8, event->pos().y(), height() - 8);
            emit maximizeClicked();
            const int restoredW = win->width();
            dragPos_ = QPoint(qRound(restoredW * ratio), grabY);
        }
        if (win) {
            win->move(event->globalPos() - dragPos_);
        }
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void TitleBar::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        draggingTitleBar_ = false;
    }
    QWidget::mouseReleaseEvent(event);
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && !isInteractiveArea(event->pos())) {
        hideSearchPopup();
        emit maximizeClicked();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

bool TitleBar::isInteractiveArea(const QPoint &position) const
{
    QWidget *child = childAt(position);
    while (child && child != this) {
        if (qobject_cast<QAbstractButton *>(child)
            || qobject_cast<QLineEdit *>(child)) {
            return true;
        }
        child = child->parentWidget();
    }
    return false;
}
