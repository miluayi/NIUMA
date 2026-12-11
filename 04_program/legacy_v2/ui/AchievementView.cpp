/**
 * @file AchievementView.cpp
 * @brief 年度成果页面实现（年度/季度/半年度统计、筛选、表格与导出）
 */

#include "AchievementView.h"
#include "widgets/CopyableTableView.h"
#include "widgets/ListFilterControls.h"
#include "widgets/RoundedCardBorder.h"
#include "widgets/SearchStatusBanner.h"
#include "widgets/YearPicker.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTableView>
#include <QVBoxLayout>
#include <QVariant>

#include "AchievementDialog.h"
#include "ColorPalette.h"
#include "Radius.h"
#include "Spacing.h"
#include "application/achievement/AchievementUseCase.h"
#include "ui/widgets/PaginationWidget.h"
#include "utils/AmountUtil.h"
#include "utils/Logger.h"

namespace {

constexpr int kTaskIdRole = Qt::UserRole + 1;

class AchievementTagDelegate : public QStyledItemDelegate {
public:
    explicit AchievementTagDelegate(QObject *parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    static int columnWidth()
    {
        return 2 * badgeWidth(QFontMetrics(badgeFont())) + kTagGap + 2 * Spacing::MD;
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        opt.text.clear();
        QStyle *style = opt.widget ? opt.widget->style() : nullptr;
        if (style) {
            style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);
        }

        const QStringList tags = index.data(Qt::UserRole).toStringList();
        if (tags.isEmpty()) {
            return;
        }

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const int tagHeight = 22;
        const int borderRadius = 4;

        const QFont tagFont = badgeFont();
        painter->setFont(tagFont);
        const int tagWidth = badgeWidth(QFontMetrics(tagFont));
        const int groupWidth = tags.size() * tagWidth + (tags.size() - 1) * kTagGap;
        const QPointF center = QRectF(option.rect).center();
        const qreal y = center.y() - tagHeight / 2.0;
        qreal x = center.x() - groupWidth / 2.0;

        for (const QString &tag : tags) {
            QString text;
            QColor bgColor;
            QColor textColor;

            if (tag == QStringLiteral("key")) {
                text = QStringLiteral("重点");
                bgColor = QColor(0xFF, 0xF7, 0xED);     // #FFF7ED
                textColor = QColor(0xC2, 0x41, 0x0C);   // #C2410C
            } else if (tag == QStringLiteral("annual")) {
                text = QStringLiteral("年度");
                bgColor = QColor(0xEF, 0xF6, 0xFF);     // #EFF6FF
                textColor = QColor(0x1D, 0x4E, 0xD8);   // #1D4ED8
            } else {
                continue;
            }

            const QRectF tagRect(x, y, tagWidth, tagHeight);
            painter->setPen(Qt::NoPen);
            painter->setBrush(bgColor);
            painter->drawRoundedRect(tagRect, borderRadius, borderRadius);

            painter->setPen(textColor);
            painter->drawText(tagRect, Qt::AlignCenter, text);

            x += tagWidth + kTagGap;
        }

        painter->restore();
    }

private:
    static constexpr int kTagGap = 6;

    static QFont badgeFont()
    {
        QFont font(QStringLiteral("Segoe UI"));
        font.setPixelSize(14);
        font.setStyleName(QStringLiteral("Normal"));
        return font;
    }

    static int badgeWidth(const QFontMetrics &metrics)
    {
        return qMax(metrics.horizontalAdvance(QStringLiteral("重点")),
                    metrics.horizontalAdvance(QStringLiteral("年度"))) + 2 * Spacing::SM;
    }
};

}  // namespace

// ============================================================================
// 构造
// ============================================================================

AchievementView::AchievementView(QWidget *parent)
    : QWidget(parent)
    , yearCombo_(nullptr)
    , periodCombo_(nullptr)
    , exportBtn_(nullptr)
    , searchEdit_(nullptr)
    , keyOnlyCheck_(nullptr)
    , searchBtn_(nullptr)
    , resetBtn_(nullptr)
    , statTotalLabel_(nullptr)
    , statAmountLabel_(nullptr)
    , statKeyLabel_(nullptr)
    , statRateLabel_(nullptr)
    , searchBanner_(nullptr)
    , tableView_(nullptr)
    , model_(nullptr)
    , emptyContainer_(nullptr)
    , emptyLabel_(nullptr)
    , emptyClearBtn_(nullptr)
    , pagination_(nullptr)
    , currentYear_(QDate::currentDate().year())
    , currentPeriod_(WordExport::ReportPeriod::FullYear)
    , currentPage_(1)
{
    setupUI();
    loadYearOptions();
    loadData();
}

// ============================================================================
// UI 构建
// ============================================================================

void AchievementView::setupUI()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(Spacing::XXL, Spacing::XL, Spacing::XXL, Spacing::XL);
    mainLayout->setSpacing(Spacing::MD);

    setupHeader(mainLayout);
    setupFilterBar(mainLayout);
    setupStatsCard(mainLayout);
    setupTable(mainLayout);
}

void AchievementView::setupHeader(QVBoxLayout *mainLayout)
{
    QHBoxLayout *headerLayout = new QHBoxLayout();
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(Spacing::SM);

    QVBoxLayout *titleLayout = new QVBoxLayout();
    titleLayout->setSpacing(Spacing::XS);

    QLabel *titleLabel = new QLabel(QStringLiteral("年度成果"), this);
    QFont titleFont(QStringLiteral("Segoe UI"), 22, QFont::Normal);
    titleLabel->setFont(titleFont);
    titleLabel->setStyleSheet("color:#111827;");
    titleLayout->addWidget(titleLabel);

    QLabel *subtitleLabel = new QLabel(
        QStringLiteral("工作成果持续沉淀 · 支持按季度 / 半年度 / 年度汇总导出"),
        this);
    QFont subtitleFont(QStringLiteral("Segoe UI"), 14);
    subtitleLabel->setFont(subtitleFont);
    subtitleLabel->setStyleSheet("color:#475569;");
    titleLayout->addWidget(subtitleLabel);

    headerLayout->addLayout(titleLayout);
    headerLayout->addStretch();

    // 年度网格选择器
    yearCombo_ = new YearPicker(this);
    yearCombo_->setObjectName("achievementYearCombo");
    yearCombo_->setFixedWidth(148);
    headerLayout->addWidget(yearCombo_);

    // 时段选择下拉（全年 / 季度 / 半年度）
    periodCombo_ = new QComboBox(this);
    periodCombo_->setObjectName("achievementPeriodCombo");
    periodCombo_->setFixedWidth(132);
    periodCombo_->setStyleSheet(
        "QComboBox {"
        "  padding:8px 12px;"
        "  border:1px solid #DCE3EF;"
        "  border-radius:8px;"
        "  font-size:14px;"
        "  background:#FFFFFF;"
        "  color:#111827;"
        "}"
        "QComboBox::drop-down { border:none; width:24px; }"
        "QComboBox:disabled { background:#F8FAFC; color:#94A3B8; }");
    periodCombo_->addItem(QStringLiteral("全年"), static_cast<int>(WordExport::ReportPeriod::FullYear));
    periodCombo_->addItem(QStringLiteral("第一季度"), static_cast<int>(WordExport::ReportPeriod::Q1));
    periodCombo_->addItem(QStringLiteral("第二季度"), static_cast<int>(WordExport::ReportPeriod::Q2));
    periodCombo_->addItem(QStringLiteral("第三季度"), static_cast<int>(WordExport::ReportPeriod::Q3));
    periodCombo_->addItem(QStringLiteral("第四季度"), static_cast<int>(WordExport::ReportPeriod::Q4));
    periodCombo_->addItem(QStringLiteral("上半年"), static_cast<int>(WordExport::ReportPeriod::FirstHalf));
    periodCombo_->addItem(QStringLiteral("下半年"), static_cast<int>(WordExport::ReportPeriod::SecondHalf));
    connect(periodCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &AchievementView::onPeriodChanged);
    headerLayout->addWidget(periodCombo_);

    // "导出总结" 按钮（primary）
    exportBtn_ = new QPushButton(QStringLiteral("导出总结"), this);
    exportBtn_->setObjectName("achievementExportBtn");
    exportBtn_->setCursor(Qt::PointingHandCursor);
    exportBtn_->setStyleSheet(
        "QPushButton#achievementExportBtn {"
        "  background:#2463EB;"
        "  color:#FFFFFF;"
        "  border:1px solid #2463EB;"
        "  border-radius:8px;"
        "  padding:9px 18px;"
        "  font-size:15px;"
        "}"
        "QPushButton#achievementExportBtn:hover {"
        "  background:#1D4ED8;"
        "}");
    connect(exportBtn_, &QPushButton::clicked, this, &AchievementView::onExportClicked);
    headerLayout->addWidget(exportBtn_);

    mainLayout->addLayout(headerLayout);
}

void AchievementView::setupFilterBar(QVBoxLayout *mainLayout)
{
    QHBoxLayout *filterRow = new QHBoxLayout();
    filterRow->setContentsMargins(0, 0, 0, 0);
    filterRow->setSpacing(Spacing::SM);

    searchEdit_ = new QLineEdit(this);
    searchEdit_->setObjectName("achievementSearchEdit");
    searchEdit_->setPlaceholderText(QStringLiteral("搜索工作内容、工作对象、成果说明或编号..."));
    searchEdit_->setMinimumWidth(220);
    searchEdit_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    searchEdit_->setStyleSheet(
        "QLineEdit {"
        "  padding:8px 12px;"
        "  border:1px solid #E2E8F0;"
        "  border-radius:8px;"
        "  font-size:14px;"
        "  background:#FFFFFF;"
        "  color:#111827;"
        "}"
        "QLineEdit:focus {"
        "  border:2px solid #2463EB;"
        "  padding:7px 11px;"
        "}");
    SearchEditClearHelper::install(
        searchEdit_,
        QStringLiteral("achievementSearchClearAction"),
        [this]() { onClearSearch(); },
        [this]() { return !activeKeyword_.isEmpty(); });
    connect(searchEdit_, &QLineEdit::returnPressed, this, &AchievementView::onSearchClicked);
    filterRow->addWidget(searchEdit_, 1);

    keyOnlyCheck_ = new QCheckBox(QStringLiteral("仅看重点成果"), this);
    keyOnlyCheck_->setObjectName("achievementKeyOnlyCheck");
    keyOnlyCheck_->setCursor(Qt::PointingHandCursor);
    connect(keyOnlyCheck_, &QCheckBox::toggled, this, [this]() {
        currentPage_ = 1;
        applyFiltersAndDisplay();
    });
    filterRow->addWidget(keyOnlyCheck_);

    searchBtn_ = new QPushButton(QStringLiteral("搜索"), this);
    searchBtn_->setObjectName("achievementSearchButton");
    searchBtn_->setCursor(Qt::PointingHandCursor);
    searchBtn_->setStyleSheet(
        "QPushButton {"
        "  background:#2463EB;"
        "  color:#FFFFFF;"
        "  border:1px solid #2463EB;"
        "  border-radius:8px;"
        "  padding:8px 16px;"
        "  font-size:14px;"
        "}"
        "QPushButton:hover { background:#1D4ED8; }");
    connect(searchBtn_, &QPushButton::clicked, this, &AchievementView::onSearchClicked);
    filterRow->addWidget(searchBtn_);

    resetBtn_ = new QPushButton(QStringLiteral("重置"), this);
    resetBtn_->setObjectName("achievementResetButton");
    resetBtn_->setCursor(Qt::PointingHandCursor);
    resetBtn_->setStyleSheet(
        "QPushButton {"
        "  background:#FFFFFF;"
        "  color:#475569;"
        "  border:1px solid #E2E8F0;"
        "  border-radius:8px;"
        "  padding:8px 16px;"
        "  font-size:14px;"
        "}"
        "QPushButton:hover { background:#F5F7FA; border-color:#CBD5E1; }");
    connect(resetBtn_, &QPushButton::clicked, this, &AchievementView::onResetClicked);
    filterRow->addWidget(resetBtn_);

    mainLayout->addLayout(filterRow);
}

void AchievementView::setupStatsCard(QVBoxLayout *mainLayout)
{
    QFrame *statsCard = new QFrame(this);
    statsCard->setObjectName("achievementStatsCard");
    statsCard->setStyleSheet(
        "QFrame#achievementStatsCard {"
        "  background:#FFFFFF;"
        "  border:none;"
        "  border-radius:12px;"
        "}");
    QHBoxLayout *statsLayout = new QHBoxLayout(statsCard);
    statsLayout->setContentsMargins(Spacing::XL, Spacing::LG, Spacing::XL, Spacing::LG);
    statsLayout->setSpacing(0);

    auto createStatItem = [statsCard](QLabel *&valueLabel, const QString &labelText,
                                      const QString &objectName) {
        QVBoxLayout *itemLayout = new QVBoxLayout();
        itemLayout->setSpacing(Spacing::XS);
        itemLayout->setAlignment(Qt::AlignCenter);

        QLabel *valueLbl = new QLabel(QStringLiteral("0"), statsCard);
        valueLbl->setObjectName(objectName);
        valueLbl->setAlignment(Qt::AlignCenter);
        valueLbl->setStyleSheet("color:#111827; font-size:28px; border:none;");
        valueLabel = valueLbl;

        QLabel *labelLbl = new QLabel(labelText, statsCard);
        labelLbl->setAlignment(Qt::AlignCenter);
        labelLbl->setStyleSheet("color:#475569; font-size:13px; border:none;");

        itemLayout->addWidget(valueLbl);
        itemLayout->addWidget(labelLbl);
        return itemLayout;
    };

    statsLayout->addLayout(createStatItem(statTotalLabel_,
                                          QStringLiteral("成果总数"),
                                          QStringLiteral("achievementTotalStat")));

    QFrame *sep1 = new QFrame(statsCard);
    sep1->setFrameShape(QFrame::VLine);
    sep1->setStyleSheet("color:#E2E8F0; background:#E2E8F0; max-width:1px;");
    statsLayout->addWidget(sep1);

    statsLayout->addLayout(createStatItem(statAmountLabel_,
                                          QStringLiteral("累计金额"),
                                          QStringLiteral("achievementAmountStat")));

    QFrame *sep2 = new QFrame(statsCard);
    sep2->setFrameShape(QFrame::VLine);
    sep2->setStyleSheet("color:#E2E8F0; background:#E2E8F0; max-width:1px;");
    statsLayout->addWidget(sep2);

    statsLayout->addLayout(createStatItem(statKeyLabel_,
                                          QStringLiteral("重点成果"),
                                          QStringLiteral("achievementKeyStat")));

    QFrame *sep3 = new QFrame(statsCard);
    sep3->setFrameShape(QFrame::VLine);
    sep3->setStyleSheet("color:#E2E8F0; background:#E2E8F0; max-width:1px;");
    statsLayout->addWidget(sep3);

    statsLayout->addLayout(createStatItem(statRateLabel_,
                                          QStringLiteral("成果率"),
                                          QStringLiteral("achievementRateStat")));

    mainLayout->addWidget(statsCard);
}

void AchievementView::setupTable(QVBoxLayout *mainLayout)
{
    QFrame *cardFrame = new QFrame(this);
    cardFrame->setObjectName("achievementListCard");
    cardFrame->setStyleSheet(
        "QFrame#achievementListCard {"
        "  background:#FFFFFF;"
        "  border:none;"
        "  border-radius:12px;"
        "}");

    QVBoxLayout *cardLayout = new QVBoxLayout(cardFrame);
    cardLayout->setContentsMargins(1, 1, 1, 1);
    cardLayout->setSpacing(0);

    // 搜索态顶部提示条
    searchBanner_ = new SearchStatusBanner(cardFrame);
    connect(searchBanner_->exitButton(), &QPushButton::clicked,
            this, &AchievementView::onClearSearch);
    cardLayout->addWidget(searchBanner_);

    // CopyableTableView（支持原位蓝色拖选复制）
    tableView_ = new CopyableTableView(cardFrame);
    tableView_->setObjectName("achievementTable");
    tableView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    tableView_->setSelectionMode(QAbstractItemView::SingleSelection);
    tableView_->setShowGrid(false);
    tableView_->setAlternatingRowColors(false);
    tableView_->setStyleSheet(
        "QTableView {"
        "  border:none;"
        "  font-size:14px;"
        "  selection-background-color:#EAF1FF;"
        "  selection-color:#172033;"
        "  background:#FFFFFF;"
        "  outline:none;"
        "}"
        "QTableView::item {"
        "  padding:7px;"
        "  border-bottom:1px solid #DCE3EF;"
        "  background:#FFFFFF;"
        "}"
        "QTableView::item:selected {"
        "  background:#EAF1FF;"
        "}"
        "QHeaderView::section {"
        "  background:#F5F8FC;"
        "  color:#475569;"
        "  font-size:14px;"
        "  padding:10px 7px;"
        "  border:none;"
        "  border-right:1px solid #DCE3EF;"
        "}"
        "QHeaderView {"
        "  background:#F5F8FC;"
        "}");

    model_ = new QStandardItemModel(this);
    model_->setColumnCount(ColumnCount);
    model_->setHorizontalHeaderLabels(QStringList()
                                      << QStringLiteral("编号")
                                      << QStringLiteral("工作内容")
                                      << QStringLiteral("工作对象")
                                      << QStringLiteral("成果数量")
                                      << QStringLiteral("成果金额")
                                      << QStringLiteral("完成时间")
                                      << QStringLiteral("标记")
                                      << QStringLiteral("操作"));
    tableView_->setModel(model_);
    connect(tableView_, &QTableView::clicked, this, [this](const QModelIndex &index) {
        if (index.column() == ColActions) return;
        const int taskId = index.sibling(index.row(), ColTaskNo).data(kTaskIdRole).toInt();
        if (taskId > 0) emit taskClicked(taskId);
    });

    tableView_->setItemDelegateForColumn(ColTag, new AchievementTagDelegate(this));

    QHeaderView *header = tableView_->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setSectionResizeMode(ColTag, QHeaderView::Fixed);
    header->setSectionResizeMode(ColActions, QHeaderView::Fixed);
    header->setStretchLastSection(false);
    header->setMinimumSectionSize(60);
    header->setHighlightSections(false);
    header->setDefaultAlignment(Qt::AlignCenter);
    connect(header, &QHeaderView::sectionResized, this, [this](int logicalIndex, int, int) {
        if (!adjustingColumns_ && logicalIndex == ColWorkContent) {
            userResizedContent_ = true;
        }
    });

    tableView_->verticalHeader()->setVisible(false);
    tableView_->verticalHeader()->setDefaultSectionSize(48);

    setColumnWidths();
    cardLayout->addWidget(tableView_, 1);

    // 空状态容器
    emptyContainer_ = new QWidget(cardFrame);
    emptyContainer_->setObjectName("achievementEmptyContainer");
    auto *emptyLayout = new QVBoxLayout(emptyContainer_);
    emptyLayout->setContentsMargins(24, 48, 24, 48);
    emptyLayout->setSpacing(12);
    emptyLayout->setAlignment(Qt::AlignCenter);

    emptyLabel_ = new QLabel(QStringLiteral("暂无工作成果记录，完成任务时登记的成果会自动汇总到这里"), emptyContainer_);
    emptyLabel_->setObjectName("achievementEmptyState");
    emptyLabel_->setAlignment(Qt::AlignCenter);
    emptyLabel_->setStyleSheet("color:#64748B; font-size:14px; border:none;");
    emptyLayout->addWidget(emptyLabel_);

    emptyClearBtn_ = new QPushButton(QStringLiteral("清除搜索词，返回全部结果"), emptyContainer_);
    emptyClearBtn_->setObjectName("achievementEmptyClearBtn");
    emptyClearBtn_->setCursor(Qt::PointingHandCursor);
    emptyClearBtn_->setStyleSheet(
        "QPushButton {"
        "  background:#EFF6FF;"
        "  color:#2463EB;"
        "  border:1px solid #BFDBFE;"
        "  border-radius:8px;"
        "  padding:6px 14px;"
        "  font-size:13px;"
        "}"
        "QPushButton:hover { background:#DBEAFE; }");
    connect(emptyClearBtn_, &QPushButton::clicked, this, &AchievementView::onClearSearch);
    emptyLayout->addWidget(emptyClearBtn_, 0, Qt::AlignCenter);
    emptyClearBtn_->hide();
    emptyContainer_->hide();
    cardLayout->addWidget(emptyContainer_);

    // 分页控件
    pagination_ = new PaginationWidget(cardFrame);
    pagination_->setPageSize(50);
    connect(pagination_, &PaginationWidget::pageChanged, this, &AchievementView::onPageChanged);
    cardLayout->addWidget(pagination_);

    mainLayout->addWidget(cardFrame, 1);
    new RoundedCardBorder(cardFrame);
}

void AchievementView::setColumnWidths()
{
    if (!tableView_) {
        return;
    }
    adjustingColumns_ = true;
    tableView_->setColumnWidth(ColTaskNo, 130);
    tableView_->setColumnWidth(ColWorkContent, 280);
    tableView_->setColumnWidth(ColWorkObject, 170);
    tableView_->setColumnWidth(ColResultCount, 90);
    tableView_->setColumnWidth(ColResultAmount, 110);
    tableView_->setColumnWidth(ColCreateTime, 110);
    tableView_->setColumnWidth(ColTag, AchievementTagDelegate::columnWidth());
    tableView_->setColumnWidth(ColActions, 128);
    adjustingColumns_ = false;
    stretchContentColumn();
}

void AchievementView::stretchContentColumn()
{
    if (!tableView_ || userResizedContent_) return;
    const int viewportWidth = tableView_->viewport()->width();
    if (viewportWidth <= 0) return;
    int otherWidth = 0;
    for (int col = 0; col < ColumnCount; ++col) {
        if (col != ColWorkContent) otherWidth += tableView_->columnWidth(col);
    }
    const int targetWidth = qMax(260, viewportWidth - otherWidth);
    if (tableView_->columnWidth(ColWorkContent) != targetWidth) {
        adjustingColumns_ = true;
        tableView_->setColumnWidth(ColWorkContent, targetWidth);
        adjustingColumns_ = false;
    }
}

void AchievementView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    stretchContentColumn();
}

void AchievementView::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    stretchContentColumn();
}

// ============================================================================
// 年份下拉加载
// ============================================================================

void AchievementView::loadYearOptions()
{
    ListFilterControls::reloadYears(yearCombo_, AchievementUseCase().distinctYears());
    const int idx = yearCombo_->findData(currentYear_);
    if (idx >= 0) {
        const QSignalBlocker blocker(yearCombo_);
        yearCombo_->setCurrentIndex(idx);
    }
    connect(yearCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &AchievementView::onYearChanged);
}

// ============================================================================
// 数据加载与筛选
// ============================================================================

void AchievementView::loadData()
{
    const AchievementUseCase useCase;
    ListFilterControls::reloadYears(yearCombo_, useCase.distinctYears());
    const int yearIdx = yearCombo_->findData(currentYear_);
    if (yearIdx >= 0) {
        const QSignalBlocker blocker(yearCombo_);
        yearCombo_->setCurrentIndex(yearIdx);
    }

    const WordExport::ReportPeriod effectivePeriod =
        currentYear_ > 0 ? currentPeriod_ : WordExport::ReportPeriod::FullYear;
    if (periodCombo_) {
        periodCombo_->setEnabled(currentYear_ > 0);
        if (currentYear_ <= 0) {
            const QSignalBlocker blocker(periodCombo_);
            periodCombo_->setCurrentIndex(0);
        }
    }

    periodAchievements_ = useCase.listByPeriod(currentYear_, effectivePeriod);
    const AchievementYearStats stats = useCase.statsForPeriod(currentYear_, effectivePeriod);
    periodCompletedTasks_ = stats.completedTasks;

    applyFiltersAndDisplay();
}

void AchievementView::applyFiltersAndDisplay()
{
    const QString keyword = activeKeyword_.trimmed();
    const bool keyOnly = keyOnlyCheck_ && keyOnlyCheck_->isChecked();

    filteredAchievements_.clear();
    qint64 sumAmount = 0;
    int keyCount = 0;

    for (const AchievementListItem &item : periodAchievements_) {
        const Achievement &ach = item.achievement;
        if (keyOnly && !ach.isKeyAchievement) {
            continue;
        }
        if (!keyword.isEmpty()) {
            const bool matched = ach.workContent.contains(keyword, Qt::CaseInsensitive)
                || ach.workObject.contains(keyword, Qt::CaseInsensitive)
                || ach.description.contains(keyword, Qt::CaseInsensitive)
                || item.taskNo.contains(keyword, Qt::CaseInsensitive);
            if (!matched) continue;
        }
        filteredAchievements_.append(item);
        sumAmount += ach.resultAmount;
        if (ach.isKeyAchievement) ++keyCount;
    }

    updateStats(filteredAchievements_.size(), sumAmount, keyCount, periodCompletedTasks_);

    if (searchBanner_) {
        searchBanner_->updateState(activeKeyword_, filteredAchievements_.size());
    }
    SearchEditClearHelper::refreshVisibility(searchEdit_);

    pagination_->setTotal(filteredAchievements_.size());
    pagination_->setPage(currentPage_);
    currentPage_ = pagination_->currentPage();
    pagination_->updateDisplay();

    fillTablePage();
    updateEmptyState(filteredAchievements_.size());
}

void AchievementView::updateEmptyState(int total)
{
    if (!emptyContainer_ || !emptyLabel_) return;
    if (total == 0) {
        const bool hasFilter = !activeKeyword_.isEmpty()
            || (keyOnlyCheck_ && keyOnlyCheck_->isChecked());
        emptyLabel_->setText(hasFilter
            ? QStringLiteral("没有符合当前筛选条件的成果")
            : QStringLiteral("暂无工作成果记录，完成任务时登记的成果会自动汇总到这里"));
        if (emptyClearBtn_) {
            emptyClearBtn_->setVisible(!activeKeyword_.isEmpty());
        }
        tableView_->hide();
        pagination_->hide();
        emptyContainer_->show();
    } else {
        emptyContainer_->hide();
        tableView_->show();
        pagination_->show();
        stretchContentColumn();
    }
}

void AchievementView::fillTablePage()
{
    model_->removeRows(0, model_->rowCount());

    const int pageSize = 50;
    const int from = (currentPage_ - 1) * pageSize;
    int to = from + pageSize;
    if (to > filteredAchievements_.size()) {
        to = filteredAchievements_.size();
    }

    for (int i = from; i < to; ++i) {
        const AchievementListItem &item = filteredAchievements_.at(i);
        const Achievement &ach = item.achievement;

        QList<QStandardItem*> row;
        row.reserve(ColumnCount);

        // 编号
        auto *noItem = new QStandardItem(item.taskNo);
        noItem->setData(ach.taskId, kTaskIdRole);
        noItem->setEditable(false);
        noItem->setTextAlignment(Qt::AlignCenter);
        noItem->setData(QColor(0x47, 0x55, 0x69), Qt::ForegroundRole);  // #475569
        QFont monoFont(QStringLiteral("Segoe UI"));
        monoFont.setPixelSize(14);
        monoFont.setStyleHint(QFont::Monospace);
        noItem->setFont(monoFont);
        row.append(noItem);

        // 工作内容（左对齐更利于长句阅读）
        auto *contentItem = new QStandardItem(ach.workContent);
        contentItem->setEditable(false);
        contentItem->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        row.append(contentItem);

        // 工作对象（左对齐）
        auto *objectItem = new QStandardItem(ach.workObject);
        objectItem->setEditable(false);
        objectItem->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        row.append(objectItem);

        // 成果数量
        auto *countItem = new QStandardItem(
            ach.resultCount > 0
                ? QStringLiteral("%1 份").arg(ach.resultCount)
                : QStringLiteral("0 份"));
        countItem->setEditable(false);
        countItem->setTextAlignment(Qt::AlignCenter);
        row.append(countItem);

        // 成果金额
        QString amountText;
        if (ach.resultAmount > 0) {
            amountText = QStringLiteral("¥") + AmountUtil::centsToYuan(ach.resultAmount);
        } else {
            amountText = QStringLiteral("—");
        }
        auto *amountItem = new QStandardItem(amountText);
        amountItem->setEditable(false);
        amountItem->setTextAlignment(Qt::AlignCenter);
        row.append(amountItem);

        // 完成时间
        QString dateText;
        if (ach.createTime.isValid()) {
            dateText = ach.createTime.toString("yyyy-MM-dd");
        }
        auto *dateItem = new QStandardItem(dateText);
        dateItem->setEditable(false);
        dateItem->setTextAlignment(Qt::AlignCenter);
        row.append(dateItem);

        // 标记
        auto *tagItem = new QStandardItem();
        tagItem->setEditable(false);
        QStringList tags;
        if (ach.isKeyAchievement) {
            tags << QStringLiteral("key");
        }
        if (ach.isAnnual) {
            tags << QStringLiteral("annual");
        }
        tagItem->setData(tags, Qt::UserRole);
        row.append(tagItem);

        auto *actionsItem = new QStandardItem;
        actionsItem->setEditable(false);
        row.append(actionsItem);
        model_->appendRow(row);
        setRowActions(model_->rowCount() - 1, item);
    }
}

void AchievementView::setRowActions(int row, const AchievementListItem &item)
{
    auto *actions = new QWidget(tableView_);
    auto *layout = new QHBoxLayout(actions);
    layout->setContentsMargins(6, 0, 6, 0);
    layout->setSpacing(Spacing::SM);
    auto *edit = new QPushButton(QStringLiteral("编辑"), actions);
    auto *remove = new QPushButton(QStringLiteral("删除"), actions);
    edit->setObjectName("achievementRowEdit");
    remove->setObjectName("achievementRowDelete");
    const QString buttonStyle = QStringLiteral(
        "QPushButton { background: #FFFFFF; color: %1; border: 1px solid %1; "
        "border-radius: 4px; padding: 4px 10px; font-size: 12px; }"
        "QPushButton:hover { background: %2; }");
    edit->setStyleSheet(buttonStyle.arg(QStringLiteral("#2463EB"), QStringLiteral("#EFF6FF")));
    remove->setStyleSheet(buttonStyle.arg(QStringLiteral("#DC2626"), QStringLiteral("#FEF2F2")));
    edit->setCursor(Qt::PointingHandCursor);
    remove->setCursor(Qt::PointingHandCursor);
    layout->addStretch();
    layout->addWidget(edit);
    layout->addWidget(remove);
    layout->addStretch();
    tableView_->setIndexWidget(model_->index(row, ColActions), actions);

    connect(edit, &QPushButton::clicked, this, [this, item]() {
        const Achievement &achievement = item.achievement;
        AchievementDialog dialog(achievement.taskId, item.taskCategory,
                                 achievement.workContent, this, achievement);
        if (dialog.exec() == QDialog::Accepted) loadData();
    });
    connect(remove, &QPushButton::clicked, this, [this, id = item.achievement.id]() {
        if (AchievementDialog::confirmDelete(id, this)) loadData();
    });
}

void AchievementView::updateStats(int totalCount, qint64 totalAmount, int keyCount, int completedCount)
{
    statTotalLabel_->setText(QString::number(totalCount));
    statAmountLabel_->setText(QStringLiteral("¥") + AmountUtil::centsToYuan(totalAmount));
    statKeyLabel_->setText(QString::number(keyCount));

    QString rateText;
    if (completedCount > 0) {
        const double rate = qMin(100.0, static_cast<double>(totalCount) / completedCount * 100.0);
        rateText = QStringLiteral("%1%").arg(QString::number(rate, 'f', 0));
    } else {
        rateText = QStringLiteral("0%");
    }
    statRateLabel_->setText(rateText);
}

// ============================================================================
// 刷新与槽函数
// ============================================================================

void AchievementView::refresh()
{
    loadData();
}

void AchievementView::onYearChanged(int index)
{
    if (index < 0) return;
    const QVariant data = yearCombo_->itemData(index);
    bool ok = false;
    const int year = data.toInt(&ok);
    if (!ok) return;
    currentYear_ = year;
    if (currentYear_ <= 0) {
        currentPeriod_ = WordExport::ReportPeriod::FullYear;
    }
    currentPage_ = 1;
    loadData();
}

void AchievementView::onPeriodChanged(int index)
{
    if (index < 0 || !periodCombo_) return;
    const auto period = static_cast<WordExport::ReportPeriod>(periodCombo_->itemData(index).toInt());
    if (period == currentPeriod_) return;
    currentPeriod_ = period;
    currentPage_ = 1;
    loadData();
}

void AchievementView::onSearchClicked()
{
    activeKeyword_ = searchEdit_ ? searchEdit_->text().trimmed() : QString();
    currentPage_ = 1;
    applyFiltersAndDisplay();
}

void AchievementView::onClearSearch()
{
    if (searchEdit_ && !searchEdit_->text().isEmpty()) {
        searchEdit_->clear();
    }
    if (!activeKeyword_.isEmpty()) {
        activeKeyword_.clear();
        currentPage_ = 1;
        applyFiltersAndDisplay();
    } else {
        SearchEditClearHelper::refreshVisibility(searchEdit_);
    }
}

void AchievementView::onResetClicked()
{
    if (searchEdit_) searchEdit_->clear();
    activeKeyword_.clear();
    if (keyOnlyCheck_) {
        const QSignalBlocker blocker(keyOnlyCheck_);
        keyOnlyCheck_->setChecked(false);
    }
    currentYear_ = QDate::currentDate().year();
    currentPeriod_ = WordExport::ReportPeriod::FullYear;
    if (periodCombo_) {
        const QSignalBlocker blocker(periodCombo_);
        periodCombo_->setCurrentIndex(0);
    }
    currentPage_ = 1;
    loadData();
}

void AchievementView::onExportClicked()
{
    const auto effectivePeriod = currentYear_ > 0
        ? currentPeriod_
        : WordExport::ReportPeriod::FullYear;
    emit exportRequested(currentYear_, static_cast<int>(effectivePeriod));
}

void AchievementView::onPageChanged(int page)
{
    currentPage_ = page;
    fillTablePage();
}
