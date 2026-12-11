/**
 * @file TitleBar.h
 * @brief 自定义标题栏组件
 *
 * 高度 52px（主题下 70px），包含 NIUMA 标识、导航、全局搜索（含内置放大镜按钮与
 * Top-5 相关性候选下拉框）、新建和窗口控制按钮。
 * 支持鼠标拖拽移动窗口（含最大化拖出平滑还原）、双击最大化/还原，以及后退/前进状态同步。
 */
#pragma once

#include <QList>
#include <QString>
#include <QWidget>

class QAction;
class QLabel;
class QLineEdit;
class QMouseEvent;
class QPushButton;
class QTimer;

class TitleBar : public QWidget {
    Q_OBJECT

public:
    struct SearchCandidate {
        int kind = 0;         // 0 = 任务, 1 = 参考资料
        int id = 0;
        QString code;
        QString title;
        QString category;     // 催/查/报/办 或 资料
        QString status;       // 进行中 / 已完成 / 他人办理
        QString matchHint;    // 命中上下文（如“命中附件：xxx.xlsx”）
        bool isKey = false;
    };

    explicit TitleBar(QWidget *parent = nullptr);
    ~TitleBar() override;

signals:
    void minimizeClicked();
    void maximizeClicked();
    void closeClicked();
    void navigateBackClicked();
    void navigateForwardClicked();
    void refreshClicked();
    void createTaskClicked();
    void searchSubmitted(const QString &text);
    void searchQueryChanged(const QString &keyword);
    void searchCandidateSelected(int kind, int id);

public:
    void setNavigationEnabled(bool canGoBack, bool canGoForward);
    void setMaximized(bool maximized);
    void setSearchCandidates(const QString &keyword,
                             const QList<SearchCandidate> &candidates,
                             int totalCount);
    void hideSearchPopup();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    class SearchPopup;

    QLabel *titleLabel_;
    QPushButton *btnMinimize_;
    QPushButton *btnMaximize_;
    QPushButton *btnClose_;
    QPushButton *btnBack_;
    QPushButton *btnForward_;
    QPushButton *btnRefresh_;
    QPushButton *btnCreate_;
    QLineEdit *searchEdit_;
    QAction *searchSubmitAction_ = nullptr;
    QTimer *searchDebounceTimer_ = nullptr;
    SearchPopup *searchPopup_ = nullptr;
    QPoint dragPos_;
    bool draggingTitleBar_ = false;
    bool appFilterInstalled_ = false;

    bool isInteractiveArea(const QPoint &position) const;
    void triggerSearchQuery();
    void activateCurrentCandidateOrSubmit();
};
