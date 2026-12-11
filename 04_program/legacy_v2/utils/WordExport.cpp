/**
 * @file WordExport.cpp
 * @brief 年度 / 季度 / 半年度工作总结 Word 导出实现（HTML 格式 .doc）
 *
 * 依赖：utils/WordExport.h、database/AchievementDao、database/TaskDao、
 *       database/DatabaseManager、models/Achievement、models/Task、
 *       models/ExportConfig、utils/Logger
 * 文档：task.md（年度导出）、PRD 13.2
 */

#include "WordExport.h"

#include <QDate>
#include <QFile>
#include <QMap>
#include <QSqlDatabase>
#include <QVector>
#include <algorithm>

#include "database/AchievementDao.h"
#include "database/DatabaseManager.h"
#include "database/TaskDao.h"
#include "models/Achievement.h"
#include "models/TaskFilter.h"
#include "utils/Logger.h"

namespace {

QString escapeHtmlStr(const QString &text)
{
    QString s = text;
    s.replace('&', QStringLiteral("&amp;"));
    s.replace('<', QStringLiteral("&lt;"));
    s.replace('>', QStringLiteral("&gt;"));
    s.replace('"', QStringLiteral("&quot;"));
    s.replace('\'', QStringLiteral("&#39;"));
    return s;
}

QString escapeMultilineHtml(const QString &text)
{
    QString escaped = escapeHtmlStr(text.trimmed());
    escaped.replace(QStringLiteral("\r\n"), QStringLiteral("<br/>"));
    escaped.replace('\n', QStringLiteral("<br/>"));
    return escaped;
}

QString chineseNumber(int index)
{
    static const QStringList kNums = {
        QStringLiteral("一"), QStringLiteral("二"), QStringLiteral("三"),
        QStringLiteral("四"), QStringLiteral("五"), QStringLiteral("六"),
        QStringLiteral("七"), QStringLiteral("八"), QStringLiteral("九"),
        QStringLiteral("十")
    };
    if (index >= 1 && index <= kNums.size()) {
        return kNums.at(index - 1);
    }
    return QString::number(index);
}

void sortTasksBy(QList<Task> &tasks, const QString &sortBy)
{
    if (sortBy == QStringLiteral("category")) {
        std::sort(tasks.begin(), tasks.end(), [](const Task &a, const Task &b) {
            if (a.category != b.category) {
                return a.category < b.category;
            }
            return a.createTime < b.createTime;
        });
    } else if (sortBy == QStringLiteral("source")) {
        std::sort(tasks.begin(), tasks.end(), [](const Task &a, const Task &b) {
            if (a.source != b.source) {
                return a.source < b.source;
            }
            return a.createTime < b.createTime;
        });
    } else {
        std::sort(tasks.begin(), tasks.end(), [](const Task &a, const Task &b) {
            return a.createTime < b.createTime;
        });
    }
}

QString buildTaskTableHtml(const QList<Task> &tasks, const ExportConfig &config)
{
    QString html;
    html += QStringLiteral("<table>");
    html += QStringLiteral("<thead><tr>");
    html += QStringLiteral("<th>编号</th>");
    html += QStringLiteral("<th>任务名称</th>");
    html += QStringLiteral("<th>分类</th>");
    html += QStringLiteral("<th>来源</th>");
    html += QStringLiteral("<th>状态</th>");
    html += QStringLiteral("<th>创建时间</th>");
    html += QStringLiteral("</tr></thead><tbody>");
    for (const Task &t : tasks) {
        const QString createTime = t.createTime.toString(config.dateFormat);
        html += QStringLiteral("<tr>");
        html += QStringLiteral("<td>") + escapeHtmlStr(t.taskNo) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + escapeHtmlStr(t.title) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + escapeHtmlStr(t.category) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + escapeHtmlStr(t.source) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + escapeHtmlStr(t.status) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + escapeHtmlStr(createTime) + QStringLiteral("</td>");
        html += QStringLiteral("</tr>");
    }
    html += QStringLiteral("</tbody></table>");
    return html;
}

QList<Task> loadActiveTasksForRange(TaskDao &taskDao, const QDate &start, const QDate &end)
{
    QList<Task> rawTasks;
    if (start.isValid() && end.isValid()) {
        rawTasks = taskDao.findByDateRange(start, end);
    } else {
        TaskFilter allFilter;
        allFilter.pageSize = 0;
        rawTasks = taskDao.findByFilter(allFilter);
    }
    QList<Task> active;
    active.reserve(rawTasks.size());
    for (const Task &t : rawTasks) {
        if (!t.isDeleted()) {
            active.append(t);
        }
    }
    return active;
}

QList<Achievement> loadAchievementsForRange(AchievementDao &dao, const QDate &start, const QDate &end)
{
    QList<Achievement> list = dao.findByDateRange(start, end);
    // 导出报告按时间正序排列，更适合工作总结阅读
    std::sort(list.begin(), list.end(), [](const Achievement &a, const Achievement &b) {
        return a.createTime < b.createTime;
    });
    return list;
}

QString formatPercent(int part, int whole)
{
    if (whole <= 0) return QStringLiteral("0.0%");
    return QStringLiteral("%1%").arg(QString::number(part * 100.0 / whole, 'f', 1));
}

} // namespace

// ============================================================================
// 周期辅助接口
// ============================================================================

QPair<QDate, QDate> WordExport::periodDateRange(int year, ReportPeriod period)
{
    if (year <= 0) {
        return qMakePair(QDate(), QDate());
    }
    switch (period) {
    case ReportPeriod::Q1:
        return qMakePair(QDate(year, 1, 1), QDate(year, 3, 31));
    case ReportPeriod::Q2:
        return qMakePair(QDate(year, 4, 1), QDate(year, 6, 30));
    case ReportPeriod::Q3:
        return qMakePair(QDate(year, 7, 1), QDate(year, 9, 30));
    case ReportPeriod::Q4:
        return qMakePair(QDate(year, 10, 1), QDate(year, 12, 31));
    case ReportPeriod::FirstHalf:
        return qMakePair(QDate(year, 1, 1), QDate(year, 6, 30));
    case ReportPeriod::SecondHalf:
        return qMakePair(QDate(year, 7, 1), QDate(year, 12, 31));
    case ReportPeriod::FullYear:
    default:
        return qMakePair(QDate(year, 1, 1), QDate(year, 12, 31));
    }
}

QString WordExport::periodDisplayName(int year, ReportPeriod period)
{
    if (year <= 0) {
        return QStringLiteral("全部年度");
    }
    switch (period) {
    case ReportPeriod::Q1:
        return QStringLiteral("%1 年第一季度").arg(year);
    case ReportPeriod::Q2:
        return QStringLiteral("%1 年第二季度").arg(year);
    case ReportPeriod::Q3:
        return QStringLiteral("%1 年第三季度").arg(year);
    case ReportPeriod::Q4:
        return QStringLiteral("%1 年第四季度").arg(year);
    case ReportPeriod::FirstHalf:
        return QStringLiteral("%1 年上半年").arg(year);
    case ReportPeriod::SecondHalf:
        return QStringLiteral("%1 年下半年").arg(year);
    case ReportPeriod::FullYear:
    default:
        return QStringLiteral("%1 年度").arg(year);
    }
}

QString WordExport::periodFileTag(int year, ReportPeriod period)
{
    if (year <= 0) {
        return QStringLiteral("全部年度");
    }
    switch (period) {
    case ReportPeriod::Q1:
        return QStringLiteral("%1_Q1").arg(year);
    case ReportPeriod::Q2:
        return QStringLiteral("%1_Q2").arg(year);
    case ReportPeriod::Q3:
        return QStringLiteral("%1_Q3").arg(year);
    case ReportPeriod::Q4:
        return QStringLiteral("%1_Q4").arg(year);
    case ReportPeriod::FirstHalf:
        return QStringLiteral("%1_上半年").arg(year);
    case ReportPeriod::SecondHalf:
        return QStringLiteral("%1_下半年").arg(year);
    case ReportPeriod::FullYear:
    default:
        return QString::number(year);
    }
}

// ============================================================================
// 公开接口
// ============================================================================

WordExport::ExportResult WordExport::exportAnnualReport(const ExportConfig &config,
                                                        const QString &outputPath,
                                                        int year)
{
    return exportReport(config, outputPath, year, ReportPeriod::FullYear);
}

WordExport::ExportResult WordExport::exportReport(const ExportConfig &config,
                                                  const QString &outputPath,
                                                  int year,
                                                  ReportPeriod period)
{
    ExportResult result;

    QSqlDatabase db = DatabaseManager::instance().database();
    TaskDao taskDao(db);
    AchievementDao achievementDao(db);
    const auto range = periodDateRange(year, period);

    const QList<Task> tasks = loadActiveTasksForRange(taskDao, range.first, range.second);
    const QList<Achievement> achievements = loadAchievementsForRange(achievementDao, range.first, range.second);

    // 统计实际导出的成果条数
    int exportedAchievements = 0;
    for (const Achievement &a : achievements) {
        if (!a.isAnnual) continue;
        if (config.includeAchievements || (config.includeKeyAchievements && a.isKeyAchievement)) {
            ++exportedAchievements;
        }
    }

    QString body;
    int sectionNo = 1;
    body += buildTitlePage(config, year, period);
    body += buildKeyWorkSection(tasks, config, sectionNo++);
    body += buildSpecialWorkSection(tasks, config, sectionNo++);
    if (config.includeAchievements || config.includeKeyAchievements) {
        body += buildAchievementSection(achievements, tasks, config, sectionNo++);
    }
    if (config.includeCategoryStats) {
        body += buildCategoryStatsSection(tasks, sectionNo++);
    }
    if (config.includeSourceStats) {
        body += buildSourceStatsSection(tasks, sectionNo++);
    }
    const QString html = wrapHtmlBody(body);

    QFile file(outputPath);
    if (!file.open(QIODevice::WriteOnly)) {
        result.errorMessage = QStringLiteral("无法打开输出文件进行写入: %1").arg(outputPath);
        Logger::instance().error(QStringLiteral("WordExport: ") + result.errorMessage);
        return result;
    }
    file.write("\xEF\xBB\xBF");  // UTF-8 BOM
    file.write(html.toUtf8());
    file.close();

    result.success = true;
    result.outputPath = outputPath;
    result.itemCount = tasks.size() + exportedAchievements;
    return result;
}

// ============================================================================
// 私有辅助方法
// ============================================================================

QString WordExport::escapeHtml(const QString &text)
{
    return escapeHtmlStr(text);
}

QString WordExport::formatAmount(qint64 cents, const QString &unit)
{
    if (unit == QStringLiteral("wanyuan")) {
        const double wan = cents / 1000000.0;
        return QStringLiteral("%1 万元").arg(QString::number(wan, 'f', 4));
    }
    const double yuan = cents / 100.0;
    return QStringLiteral("%1 元").arg(QString::number(yuan, 'f', 2));
}

QString WordExport::buildTitlePage(const ExportConfig &config, int year, ReportPeriod period)
{
    const QString today = QDate::currentDate().toString(config.dateFormat);
    QString html;
    html += QStringLiteral("<div class='title-page'>");
    html += QStringLiteral("<h1>") + escapeHtml(config.reportTitle) + QStringLiteral("</h1>");
    html += QStringLiteral("<div class='title-year'>")
            + escapeHtml(periodDisplayName(year, period)) + QStringLiteral("</div>");
    html += QStringLiteral("<div class='title-date'>") + escapeHtml(today)
            + QStringLiteral("</div>");
    html += QStringLiteral("</div>");
    html += QStringLiteral("<div style='page-break-after:always'></div>");
    return html;
}

QString WordExport::buildKeyWorkSection(const QList<Task> &tasks,
                                        const ExportConfig &config,
                                        int sectionNo)
{
    QList<Task> keyTasks;
    for (const Task &t : tasks) {
        if (t.isKeyTask && !t.isDeleted()) {
            keyTasks.append(t);
        }
    }
    sortTasksBy(keyTasks, config.sortBy);

    QString html;
    html += QStringLiteral("<h2>") + chineseNumber(sectionNo)
            + QStringLiteral("、重点工作开展情况</h2>");
    if (keyTasks.isEmpty()) {
        html += QStringLiteral("<p>无重点工作记录。</p>");
        return html;
    }
    html += buildTaskTableHtml(keyTasks, config);
    return html;
}

QString WordExport::buildSpecialWorkSection(const QList<Task> &tasks,
                                            const ExportConfig &config,
                                            int sectionNo)
{
    QList<Task> specialTasks;
    for (const Task &t : tasks) {
        if (!t.isKeyTask && !t.isDeleted()) {
            specialTasks.append(t);
        }
    }

    QString html;
    html += QStringLiteral("<h2>") + chineseNumber(sectionNo)
            + QStringLiteral("、专项工作情况</h2>");
    if (specialTasks.isEmpty()) {
        html += QStringLiteral("<p>无专项工作记录。</p>");
        return html;
    }

    QVector<QString> tagOrder;
    QMap<QString, QList<Task>> tagGroups;
    for (const Task &t : specialTasks) {
        const QString tag = t.tag.trimmed().isEmpty() ? QStringLiteral("未分类") : t.tag;
        if (!tagGroups.contains(tag)) {
            tagOrder.append(tag);
        }
        tagGroups[tag].append(t);
    }

    int index = 1;
    for (const QString &tag : tagOrder) {
        QList<Task> group = tagGroups.value(tag);
        sortTasksBy(group, config.sortBy);
        html += QStringLiteral("<h3>") + QString::number(index)
                + QStringLiteral(". ") + escapeHtml(tag) + QStringLiteral("</h3>");
        html += buildTaskTableHtml(group, config);
        ++index;
    }
    return html;
}

QString WordExport::buildCategoryStatsSection(const QList<Task> &tasks, int sectionNo)
{
    QString html;
    html += QStringLiteral("<h2>") + chineseNumber(sectionNo)
            + QStringLiteral("、工作分类统计</h2>");
    if (tasks.isEmpty()) {
        html += QStringLiteral("<p>无分类统计数据。</p>");
        return html;
    }

    struct StatBucket {
        int total = 0;
        int completed = 0;
    };
    QMap<QString, StatBucket> buckets;
    for (const Task &t : tasks) {
        const QString key = t.category.trimmed().isEmpty() ? QStringLiteral("其他") : t.category;
        buckets[key].total += 1;
        if (t.isCompleted()) buckets[key].completed += 1;
    }

    QStringList order = {
        QStringLiteral("催"), QStringLiteral("查"),
        QStringLiteral("报"), QStringLiteral("办")
    };
    for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
        if (!order.contains(it.key())) order.append(it.key());
    }

    html += QStringLiteral("<table><thead><tr>");
    html += QStringLiteral("<th>工作分类</th><th>任务数量</th><th>已完成</th><th>完成率</th><th>占比</th>");
    html += QStringLiteral("</tr></thead><tbody>");

    int grandTotal = 0;
    int grandCompleted = 0;
    for (const QString &cat : order) {
        const StatBucket bucket = buckets.value(cat);
        if (bucket.total == 0 && !QStringList({QStringLiteral("催"), QStringLiteral("查"),
                                               QStringLiteral("报"), QStringLiteral("办")}).contains(cat)) {
            continue;
        }
        grandTotal += bucket.total;
        grandCompleted += bucket.completed;
        html += QStringLiteral("<tr>");
        html += QStringLiteral("<td>") + escapeHtml(cat) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + QString::number(bucket.total) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + QString::number(bucket.completed) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + formatPercent(bucket.completed, bucket.total) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + formatPercent(bucket.total, tasks.size()) + QStringLiteral("</td>");
        html += QStringLiteral("</tr>");
    }

    html += QStringLiteral("<tr class='summary-row'>");
    html += QStringLiteral("<td>合计</td>");
    html += QStringLiteral("<td>") + QString::number(grandTotal) + QStringLiteral("</td>");
    html += QStringLiteral("<td>") + QString::number(grandCompleted) + QStringLiteral("</td>");
    html += QStringLiteral("<td>") + formatPercent(grandCompleted, grandTotal) + QStringLiteral("</td>");
    html += QStringLiteral("<td>100.0%</td>");
    html += QStringLiteral("</tr></tbody></table>");
    return html;
}

QString WordExport::buildSourceStatsSection(const QList<Task> &tasks, int sectionNo)
{
    QString html;
    html += QStringLiteral("<h2>") + chineseNumber(sectionNo)
            + QStringLiteral("、工作来源统计</h2>");
    if (tasks.isEmpty()) {
        html += QStringLiteral("<p>无来源统计数据。</p>");
        return html;
    }

    struct SourceRow {
        QString source;
        int total = 0;
        int completed = 0;
    };
    QMap<QString, SourceRow> map;
    for (const Task &t : tasks) {
        const QString src = t.source.trimmed().isEmpty() ? QStringLiteral("未填写来源") : t.source.trimmed();
        auto &row = map[src];
        row.source = src;
        row.total += 1;
        if (t.isCompleted()) row.completed += 1;
    }
    QList<SourceRow> rows = map.values();
    std::sort(rows.begin(), rows.end(), [](const SourceRow &a, const SourceRow &b) {
        if (a.total != b.total) return a.total > b.total;
        return a.source < b.source;
    });

    html += QStringLiteral("<table><thead><tr>");
    html += QStringLiteral("<th>任务来源</th><th>任务数量</th><th>已完成</th><th>完成率</th><th>占比</th>");
    html += QStringLiteral("</tr></thead><tbody>");

    int grandTotal = 0;
    int grandCompleted = 0;
    for (const SourceRow &r : rows) {
        grandTotal += r.total;
        grandCompleted += r.completed;
        html += QStringLiteral("<tr>");
        html += QStringLiteral("<td>") + escapeHtml(r.source) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + QString::number(r.total) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + QString::number(r.completed) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + formatPercent(r.completed, r.total) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + formatPercent(r.total, tasks.size()) + QStringLiteral("</td>");
        html += QStringLiteral("</tr>");
    }

    html += QStringLiteral("<tr class='summary-row'>");
    html += QStringLiteral("<td>合计</td>");
    html += QStringLiteral("<td>") + QString::number(grandTotal) + QStringLiteral("</td>");
    html += QStringLiteral("<td>") + QString::number(grandCompleted) + QStringLiteral("</td>");
    html += QStringLiteral("<td>") + formatPercent(grandCompleted, grandTotal) + QStringLiteral("</td>");
    html += QStringLiteral("<td>100.0%</td>");
    html += QStringLiteral("</tr></tbody></table>");
    return html;
}

QString WordExport::buildAchievementSection(const QList<Achievement> &achievements,
                                            const QList<Task> &tasks,
                                            const ExportConfig &config,
                                            int sectionNo)
{
    // 构造 taskId -> title 映射，跨年任务通过 TaskDao 补全标题
    QMap<int, QString> taskTitleMap;
    for (const Task &t : tasks) {
        taskTitleMap.insert(t.id, t.title);
    }
    TaskDao taskDao(DatabaseManager::instance().database());

    QList<Achievement> annual;
    QList<Achievement> keyAnnual;
    for (const Achievement &a : achievements) {
        if (!a.isAnnual) continue;
        if (!taskTitleMap.contains(a.taskId) && a.taskId > 0) {
            if (const auto linked = taskDao.findById(a.taskId)) {
                taskTitleMap.insert(a.taskId, linked->title);
            }
        }
        annual.append(a);
        if (a.isKeyAchievement) {
            keyAnnual.append(a);
        }
    }

    QString html;
    html += QStringLiteral("<h2>") + chineseNumber(sectionNo)
            + QStringLiteral("、主要工作成效</h2>");

    if (annual.isEmpty()) {
        html += QStringLiteral("<p>无纳入总结的工作成效记录。</p>");
        return html;
    }

    // 重点成果摘要子节（受 config.includeKeyAchievements 控制）
    if (config.includeKeyAchievements) {
        html += QStringLiteral("<h3>重点工作成效摘要</h3>");
        if (keyAnnual.isEmpty()) {
            html += QStringLiteral("<p>本周期暂无标记为重点的工作成效。</p>");
        } else {
            html += QStringLiteral("<ul>");
            for (const Achievement &a : keyAnnual) {
                QString line = QStringLiteral("<li><strong>") + escapeHtml(a.workContent)
                               + QStringLiteral("</strong>");
                if (!a.workObject.trimmed().isEmpty()) {
                    line += QStringLiteral("（对象：") + escapeHtml(a.workObject.trimmed())
                            + QStringLiteral("）");
                }
                if (a.resultCount > 0 || a.resultAmount > 0) {
                    QStringList metrics;
                    if (a.resultCount > 0) metrics << QStringLiteral("数量 %1").arg(a.resultCount);
                    if (a.resultAmount > 0) metrics << QStringLiteral("金额 %1").arg(formatAmount(a.resultAmount, config.amountUnit));
                    line += QStringLiteral("：") + escapeHtml(metrics.join(QStringLiteral("，")));
                }
                if (!a.description.trimmed().isEmpty()) {
                    line += QStringLiteral("。说明：") + escapeMultilineHtml(a.description);
                }
                line += QStringLiteral("</li>");
                html += line;
            }
            html += QStringLiteral("</ul>");
        }
    }

    if (!config.includeAchievements) {
        return html;
    }

    html += QStringLiteral("<h3>工作成效明细表</h3>");
    html += QStringLiteral("<table>");
    html += QStringLiteral("<thead><tr>");
    html += QStringLiteral("<th>工作内容</th>");
    html += QStringLiteral("<th>工作对象</th>");
    html += QStringLiteral("<th>成果数量</th>");
    html += QStringLiteral("<th>成果金额</th>");
    html += QStringLiteral("<th>成果说明</th>");
    html += QStringLiteral("<th>重点</th>");
    html += QStringLiteral("<th>关联任务</th>");
    html += QStringLiteral("</tr></thead><tbody>");

    qint64 totalAmount = 0;
    int totalCount = 0;
    for (const Achievement &a : annual) {
        totalAmount += a.resultAmount;
        totalCount += a.resultCount;
        const QString isKey = a.isKeyAchievement ? QStringLiteral("是") : QStringLiteral("否");
        const QString taskTitle = taskTitleMap.value(a.taskId);
        html += QStringLiteral("<tr>");
        html += QStringLiteral("<td>") + escapeHtml(a.workContent) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + escapeHtml(a.workObject) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + QString::number(a.resultCount) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + formatAmount(a.resultAmount, config.amountUnit) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + escapeMultilineHtml(a.description) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + isKey + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + escapeHtml(taskTitle) + QStringLiteral("</td>");
        html += QStringLiteral("</tr>");
    }

    if (config.includeAmountSummary) {
        html += QStringLiteral("<tr class='summary-row'>");
        html += QStringLiteral("<td>合计</td>");
        html += QStringLiteral("<td></td>");
        html += QStringLiteral("<td>") + QString::number(totalCount) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + formatAmount(totalAmount, config.amountUnit) + QStringLiteral("</td>");
        html += QStringLiteral("<td></td>");
        html += QStringLiteral("<td></td>");
        html += QStringLiteral("<td></td>");
        html += QStringLiteral("</tr>");
    }
    html += QStringLiteral("</tbody></table>");
    return html;
}

QString WordExport::wrapHtmlBody(const QString &bodyContent)
{
    QString html;
    html += QStringLiteral(
        "<html xmlns:o='urn:schemas-microsoft-com:office:office' "
        "xmlns:w='urn:schemas-microsoft-com:office:word' "
        "xmlns='http://www.w3.org/TR/REC-html40'>");
    html += QStringLiteral("<head>");
    html += QStringLiteral("<meta http-equiv='Content-Type' content='text/html; charset=utf-8'>");
    html += QStringLiteral("<meta name='ProgId' content='Word.Document'>");
    html += QStringLiteral("<meta name='Generator' content='NIUMA'>");
    html += QStringLiteral("<style>");
    html += QStringLiteral("body { font-family: '宋体', SimSun, serif; font-size: 12pt; line-height: 1.6; }");
    html += QStringLiteral("h1 { text-align: center; font-size: 24pt; }");
    html += QStringLiteral("h2 { font-size: 16pt; margin-top: 18pt; }");
    html += QStringLiteral("h3 { font-size: 14pt; margin-top: 12pt; }");
    html += QStringLiteral("ul { margin: 6pt 0 10pt 18pt; }");
    html += QStringLiteral("li { margin-bottom: 4pt; }");
    html += QStringLiteral("table { border-collapse: collapse; width: 100%; margin: 6pt 0; }");
    html += QStringLiteral("td, th { border: 1px solid #000; padding: 4pt 6pt; font-size: 11pt; }");
    html += QStringLiteral("th { background: #e8e8e8; }");
    html += QStringLiteral(".title-page { text-align: center; margin-top: 160pt; }");
    html += QStringLiteral(".title-year { font-size: 20pt; margin-top: 16pt; }");
    html += QStringLiteral(".title-date { font-size: 12pt; margin-top: 32pt; }");
    html += QStringLiteral(".summary-row { font-weight: bold; background: #f2f2f2; }");
    html += QStringLiteral("</style>");
    html += QStringLiteral("</head>");
    html += QStringLiteral("<body>");
    html += bodyContent;
    html += QStringLiteral("</body>");
    html += QStringLiteral("</html>");
    return html;
}
