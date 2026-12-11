/**
 * @file AchievementView.h
 * @brief 年度成果页面（支持年度/季度/半年度筛选、关键词检索与 Word 总结导出）
 */
#pragma once

#include <QList>
#include <QWidget>

#include "application/achievement/AchievementUseCase.h"
#include "utils/WordExport.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QResizeEvent;
class QShowEvent;
class QStandardItemModel;
class QTableView;
class QVBoxLayout;
class PaginationWidget;
class SearchStatusBanner;
class YearPicker;

class AchievementView : public QWidget {
    Q_OBJECT

public:
    explicit AchievementView(QWidget *parent = nullptr);

    void refresh();

signals:
    void exportRequested(int year, int period);
    void taskClicked(int taskId);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void onYearChanged(int index);
    void onPeriodChanged(int index);
    void onSearchClicked();
    void onClearSearch();
    void onResetClicked();
    void onExportClicked();
    void onPageChanged(int page);

private:
    YearPicker *yearCombo_;
    QComboBox *periodCombo_;
    QPushButton *exportBtn_;

    QLineEdit *searchEdit_;
    QCheckBox *keyOnlyCheck_;
    QPushButton *searchBtn_;
    QPushButton *resetBtn_;

    QLabel *statTotalLabel_;
    QLabel *statAmountLabel_;
    QLabel *statKeyLabel_;
    QLabel *statRateLabel_;

    SearchStatusBanner *searchBanner_;
    QTableView *tableView_;
    QStandardItemModel *model_;
    QWidget *emptyContainer_;
    QLabel *emptyLabel_;
    QPushButton *emptyClearBtn_;
    PaginationWidget *pagination_;

    int currentYear_;
    WordExport::ReportPeriod currentPeriod_;
    QString activeKeyword_;
    int currentPage_;
    bool userResizedContent_ = false;
    bool adjustingColumns_ = false;
    QList<AchievementListItem> periodAchievements_;
    QList<AchievementListItem> filteredAchievements_;
    int periodCompletedTasks_ = 0;

    enum Column {
        ColTaskNo = 0,     // 编号
        ColWorkContent,    // 工作内容
        ColWorkObject,     // 工作对象
        ColResultCount,    // 成果数量
        ColResultAmount,   // 成果金额
        ColCreateTime,     // 完成时间
        ColTag,            // 标记
        ColActions,        // 操作
        ColumnCount
    };

    void setupUI();
    void setupHeader(QVBoxLayout *mainLayout);
    void setupFilterBar(QVBoxLayout *mainLayout);
    void setupStatsCard(QVBoxLayout *mainLayout);
    void setupTable(QVBoxLayout *mainLayout);
    void loadYearOptions();
    void loadData();
    void applyFiltersAndDisplay();
    void fillTablePage();
    void updateEmptyState(int total);
    void setRowActions(int row, const AchievementListItem &item);
    void updateStats(int totalCount, qint64 totalAmount, int keyCount, int completedCount);
    void setColumnWidths();
    void stretchContentColumn();
};
