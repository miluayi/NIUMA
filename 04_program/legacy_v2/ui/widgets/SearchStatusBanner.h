#pragma once

#include <QAction>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <functional>

// 子页面表格顶部搜索态提示条：仅在存在生效搜索关键词时显示，
// 让用户一眼看到当前检索状态并一键退出搜索、返回全部列表。
class SearchStatusBanner final : public QFrame {
public:
    explicit SearchStatusBanner(QWidget *parent = nullptr)
        : QFrame(parent)
    {
        setObjectName(QStringLiteral("searchStatusBanner"));
        setFixedHeight(38);
        setStyleSheet(QStringLiteral(
            "QFrame#searchStatusBanner {"
            "  background:#F0F6FF;"
            "  border:none;"
            "  border-top-left-radius:11px;"
            "  border-top-right-radius:11px;"
            "  border-bottom:1px solid #DBEAFE;"
            "}"));

        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(14, 0, 12, 0);
        layout->setSpacing(10);

        messageLabel_ = new QLabel(this);
        messageLabel_->setObjectName(QStringLiteral("searchBannerMessage"));
        messageLabel_->setProperty("appUiNoLabelReset", true);
        messageLabel_->setStyleSheet(QStringLiteral(
            "color:#1E40AF; font-size:13px; background:transparent; border:none; padding:0;"));
        layout->addWidget(messageLabel_, 1);

        exitBtn_ = new QPushButton(QStringLiteral("✕ 退出搜索，返回全部"), this);
        exitBtn_->setObjectName(QStringLiteral("searchBannerExitBtn"));
        exitBtn_->setCursor(Qt::PointingHandCursor);
        exitBtn_->setFocusPolicy(Qt::NoFocus);
        exitBtn_->setStyleSheet(QStringLiteral(
            "QPushButton#searchBannerExitBtn {"
            "  background:#FFFFFF;"
            "  color:#2463EB;"
            "  border:1px solid #BFDBFE;"
            "  border-radius:6px;"
            "  padding:3px 10px;"
            "  font-size:12px;"
            "}"
            "QPushButton#searchBannerExitBtn:hover {"
            "  background:#EFF6FF;"
            "  border-color:#93C5FD;"
            "}"));
        layout->addWidget(exitBtn_, 0);
        hide();
    }

    QPushButton *exitButton() const { return exitBtn_; }

    void updateState(const QString &keyword, int resultCount)
    {
        const QString trimmed = keyword.trimmed();
        if (trimmed.isEmpty()) {
            hide();
            return;
        }
        messageLabel_->setText(
            QStringLiteral("当前搜索：“%1”，共找到 %2 条结果")
                .arg(trimmed)
                .arg(resultCount));
        show();
    }

private:
    QLabel *messageLabel_ = nullptr;
    QPushButton *exitBtn_ = nullptr;
};

// 为子页面搜索框统一附加内置右侧红色清除按钮与 Esc 快捷键，
// 点击 ✕ 或按 Esc 时清空文本并立即触发回调以恢复未搜索状态。
class SearchEditClearHelper final : public QObject {
public:
    static QAction *install(QLineEdit *edit,
                            const QString &actionObjectName,
                            std::function<void()> onExitSearch,
                            std::function<bool()> hasActiveSearch = nullptr)
    {
        if (!edit) return nullptr;
        auto *helper = new SearchEditClearHelper(edit, std::move(onExitSearch), std::move(hasActiveSearch));
        QAction *clearAction = edit->addAction(
            QIcon(QStringLiteral(":/icons/clear-red.svg")),
            QLineEdit::TrailingPosition);
        clearAction->setObjectName(actionObjectName);
        clearAction->setToolTip(QStringLiteral("清除搜索并返回全部结果 (Esc)"));
        clearAction->setVisible(false);
        helper->clearAction_ = clearAction;
        edit->installEventFilter(helper);

        QObject::connect(clearAction, &QAction::triggered, helper, [helper]() {
            helper->triggerClear();
        });
        QObject::connect(edit, &QLineEdit::textChanged, helper, [helper](const QString &) {
            helper->syncVisibility();
        });
        return clearAction;
    }

    static void refreshVisibility(QLineEdit *edit)
    {
        if (!edit) return;
        for (QObject *child : edit->children()) {
            if (auto *helper = dynamic_cast<SearchEditClearHelper *>(child)) {
                helper->syncVisibility();
            }
        }
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == edit_ && event->type() == QEvent::KeyPress) {
            auto *key = static_cast<QKeyEvent *>(event);
            if (key->key() == Qt::Key_Escape) {
                const bool active = hasActiveSearch_ ? hasActiveSearch_() : false;
                if (!edit_->text().isEmpty() || active) {
                    triggerClear();
                    return true;
                }
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    SearchEditClearHelper(QLineEdit *edit,
                          std::function<void()> onExitSearch,
                          std::function<bool()> hasActiveSearch)
        : QObject(edit)
        , edit_(edit)
        , onExitSearch_(std::move(onExitSearch))
        , hasActiveSearch_(std::move(hasActiveSearch))
    {
    }

    void syncVisibility()
    {
        if (!clearAction_ || !edit_) return;
        const bool active = hasActiveSearch_ ? hasActiveSearch_() : false;
        clearAction_->setVisible(!edit_->text().isEmpty() || active);
    }

    void triggerClear()
    {
        if (!edit_) return;
        const bool active = hasActiveSearch_ ? hasActiveSearch_() : false;
        if (!edit_->text().isEmpty()) {
            edit_->clear();
        }
        if (active && onExitSearch_) {
            onExitSearch_();
        }
        syncVisibility();
    }

    QLineEdit *edit_ = nullptr;
    QAction *clearAction_ = nullptr;
    std::function<void()> onExitSearch_;
    std::function<bool()> hasActiveSearch_;
};
