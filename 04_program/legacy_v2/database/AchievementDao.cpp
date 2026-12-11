/**
 * @file AchievementDao.cpp
 * @brief 成果数据访问层实现：achievement 表的 CRUD、按年份查询、统计
 *
 * 依赖：QtSql、models/Achievement、utils/Logger
 * 文档：TD 2.3（achievement 表）、TD 3.x（AchievementDao 接口）、coding.md 第五章（数据库访问规范）
 *
 * 关键约束：
 *  - 全部 SQL 使用参数化查询（QSqlQuery::prepare + addBindValue），禁止字符串拼接
 *  - is_annual 和 is_key_achievement 存储为 INTEGER（0/1），读取时转为 bool
 *  - result_amount 为 qint64（分），禁止 float/REAL
 *  - create_time 存储为统一格式字符串 "yyyy-MM-dd HH:mm:ss"
 *  - 按年份查询使用 SUBSTR(create_time, 1, 4) = ? 匹配年份前缀
 */

#include "AchievementDao.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include "utils/DateUtil.h"
#include "utils/Logger.h"

// ============================================================================
// 构造
// ============================================================================

AchievementDao::AchievementDao(QSqlDatabase db)
    : db_(db)
{
}

// ============================================================================
// 单条查询
// ============================================================================

std::optional<Achievement> AchievementDao::findById(int id)
{
    QSqlQuery query(db_);
    query.prepare("SELECT * FROM achievement WHERE id = ?");
    query.addBindValue(id);
    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::findById 失败: %1").arg(query.lastError().text()));
        return std::nullopt;
    }
    if (query.next()) {
        return achievementFromQuery(query);
    }
    return std::nullopt;
}

std::optional<Achievement> AchievementDao::findByTaskId(int taskId, bool *ok)
{
    QSqlQuery query(db_);
    query.prepare("SELECT * FROM achievement WHERE task_id = ?");
    query.addBindValue(taskId);
    const bool queried = query.exec();
    if (ok) *ok = queried;
    if (!queried) {
        Logger::instance().error(QStringLiteral("AchievementDao::findByTaskId 失败: %1").arg(query.lastError().text()));
        return std::nullopt;
    }
    if (query.next()) {
        return achievementFromQuery(query);
    }
    return std::nullopt;
}

// ============================================================================
// 列表查询
// ============================================================================

QList<Achievement> AchievementDao::findByYear(int year)
{
    if (year <= 0) {
        return findAll();
    }
    return findByDateRange(QDate(year, 1, 1), QDate(year, 12, 31));
}

QList<Achievement> AchievementDao::findByDateRange(const QDate &start, const QDate &end)
{
    QList<Achievement> result;
    QSqlQuery query(db_);
    if (start.isValid() && end.isValid()) {
        query.prepare(
            "SELECT a.* FROM achievement a "
            "JOIN task t ON a.task_id = t.id "
            "WHERE t.status != ? "
            "AND SUBSTR(a.create_time, 1, 10) >= ? AND SUBSTR(a.create_time, 1, 10) <= ? "
            "ORDER BY a.create_time DESC");
        query.addBindValue(QStringLiteral("已删除"));
        query.addBindValue(start.toString(QStringLiteral("yyyy-MM-dd")));
        query.addBindValue(end.toString(QStringLiteral("yyyy-MM-dd")));
    } else {
        query.prepare(
            "SELECT a.* FROM achievement a "
            "JOIN task t ON a.task_id = t.id "
            "WHERE t.status != ? "
            "ORDER BY a.create_time DESC");
        query.addBindValue(QStringLiteral("已删除"));
    }
    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::findByDateRange 失败: %1").arg(query.lastError().text()));
        return result;
    }
    while (query.next()) {
        result.append(achievementFromQuery(query));
    }
    return result;
}

QList<Achievement> AchievementDao::findAll()
{
    return findByDateRange(QDate(), QDate());
}

QList<int> AchievementDao::getDistinctYears()
{
    QList<int> result;
    QSqlQuery query(db_);
    query.prepare(
        "SELECT DISTINCT CAST(SUBSTR(a.create_time, 1, 4) AS INTEGER) AS y "
        "FROM achievement a "
        "JOIN task t ON a.task_id = t.id "
        "WHERE t.status != ? "
        "ORDER BY y DESC");
    query.addBindValue(QStringLiteral("已删除"));
    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::getDistinctYears 失败: %1").arg(query.lastError().text()));
        return result;
    }
    while (query.next()) {
        const int year = query.value(0).toInt();
        if (year > 0) result.append(year);
    }
    return result;
}

int AchievementDao::countByYear(int year)
{
    if (year <= 0) {
        return countByDateRange(QDate(), QDate());
    }
    return countByDateRange(QDate(year, 1, 1), QDate(year, 12, 31));
}

int AchievementDao::countByDateRange(const QDate &start, const QDate &end)
{
    QSqlQuery query(db_);
    if (start.isValid() && end.isValid()) {
        query.prepare(
            "SELECT COUNT(*) FROM achievement a "
            "JOIN task t ON a.task_id = t.id "
            "WHERE t.status != ? "
            "AND SUBSTR(a.create_time, 1, 10) >= ? AND SUBSTR(a.create_time, 1, 10) <= ?");
        query.addBindValue(QStringLiteral("已删除"));
        query.addBindValue(start.toString(QStringLiteral("yyyy-MM-dd")));
        query.addBindValue(end.toString(QStringLiteral("yyyy-MM-dd")));
    } else {
        query.prepare(
            "SELECT COUNT(*) FROM achievement a "
            "JOIN task t ON a.task_id = t.id "
            "WHERE t.status != ?");
        query.addBindValue(QStringLiteral("已删除"));
    }
    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::countByDateRange 失败: %1").arg(query.lastError().text()));
        return 0;
    }
    if (query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

// ============================================================================
// 插入 / 更新 / 删除
// ============================================================================

int AchievementDao::insert(const Achievement &achievement)
{
    QSqlQuery query(db_);
    query.prepare(
        "INSERT INTO achievement ("
        "  task_id, work_content, work_object, result_count, result_amount, "
        "  description, is_annual, is_key_achievement, create_time"
        ") VALUES ("
        "  ?, ?, ?, ?, ?, ?, ?, ?, ?"
        ")");
    query.addBindValue(achievement.taskId);
    query.addBindValue(achievement.workContent);
    query.addBindValue(achievement.workObject);
    query.addBindValue(achievement.resultCount);
    query.addBindValue(achievement.resultAmount);  // qint64 分
    query.addBindValue(achievement.description);
    query.addBindValue(achievement.isAnnual ? 1 : 0);
    query.addBindValue(achievement.isKeyAchievement ? 1 : 0);
    // create_time 统一格式 "yyyy-MM-dd HH:mm:ss"
    query.addBindValue(achievement.createTime.isValid()
        ? DateUtil::formatDateTime(achievement.createTime) : DateUtil::currentDateTimeStr());

    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::insert 失败: %1").arg(query.lastError().text()));
        return -1;
    }
    QVariant lastId = query.lastInsertId();
    if (lastId.isValid()) {
        return lastId.toInt();
    }
    return -1;
}

bool AchievementDao::restoreForTask(int taskId, const Achievement &snapshot)
{
    bool queried = false;
    const auto existing = findByTaskId(taskId, &queried);
    if (!queried) return false;
    if (existing) return true;

    Achievement restored = snapshot;
    restored.id = 0;
    restored.taskId = taskId;
    return insert(restored) > 0;
}

bool AchievementDao::update(const Achievement &achievement)
{
    QSqlQuery query(db_);
    query.prepare(
        "UPDATE achievement SET "
        "  task_id = ?, work_content = ?, work_object = ?, result_count = ?, "
        "  result_amount = ?, description = ?, is_annual = ?, is_key_achievement = ? "
        "WHERE id = ?");
    query.addBindValue(achievement.taskId);
    query.addBindValue(achievement.workContent);
    query.addBindValue(achievement.workObject);
    query.addBindValue(achievement.resultCount);
    query.addBindValue(achievement.resultAmount);  // qint64 分
    query.addBindValue(achievement.description);
    query.addBindValue(achievement.isAnnual ? 1 : 0);
    query.addBindValue(achievement.isKeyAchievement ? 1 : 0);
    query.addBindValue(achievement.id);

    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::update 失败: %1").arg(query.lastError().text()));
        return false;
    }
    return query.numRowsAffected() > 0;
}

bool AchievementDao::deleteByTaskId(int taskId)
{
    // 物理删除（外键 ON DELETE CASCADE 会随 task 删除自动清理，此方法提供显式删除入口）
    QSqlQuery query(db_);
    query.prepare("DELETE FROM achievement WHERE task_id = ?");
    query.addBindValue(taskId);
    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::deleteByTaskId 失败: %1").arg(query.lastError().text()));
        return false;
    }
    return query.numRowsAffected() > 0;
}

bool AchievementDao::deleteById(int id)
{
    // 物理删除
    QSqlQuery query(db_);
    query.prepare("DELETE FROM achievement WHERE id = ?");
    query.addBindValue(id);
    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::deleteById 失败: %1").arg(query.lastError().text()));
        return false;
    }
    return query.numRowsAffected() > 0;
}

// ============================================================================
// 统计
// ============================================================================

qint64 AchievementDao::sumAmountByYear(int year)
{
    if (year <= 0) {
        return sumAmountByDateRange(QDate(), QDate());
    }
    return sumAmountByDateRange(QDate(year, 1, 1), QDate(year, 12, 31));
}

qint64 AchievementDao::sumAmountByDateRange(const QDate &start, const QDate &end)
{
    QSqlQuery query(db_);
    if (start.isValid() && end.isValid()) {
        query.prepare(
            "SELECT COALESCE(SUM(a.result_amount), 0) FROM achievement a "
            "JOIN task t ON a.task_id = t.id "
            "WHERE t.status != ? "
            "AND SUBSTR(a.create_time, 1, 10) >= ? AND SUBSTR(a.create_time, 1, 10) <= ?");
        query.addBindValue(QStringLiteral("已删除"));
        query.addBindValue(start.toString(QStringLiteral("yyyy-MM-dd")));
        query.addBindValue(end.toString(QStringLiteral("yyyy-MM-dd")));
    } else {
        query.prepare(
            "SELECT COALESCE(SUM(a.result_amount), 0) FROM achievement a "
            "JOIN task t ON a.task_id = t.id "
            "WHERE t.status != ?");
        query.addBindValue(QStringLiteral("已删除"));
    }
    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::sumAmountByDateRange 失败: %1").arg(query.lastError().text()));
        return 0;
    }
    if (query.next()) {
        return query.value(0).toLongLong();
    }
    return 0;
}

int AchievementDao::countKeyAchievementByYear(int year)
{
    if (year <= 0) {
        return countKeyAchievementByDateRange(QDate(), QDate());
    }
    return countKeyAchievementByDateRange(QDate(year, 1, 1), QDate(year, 12, 31));
}

int AchievementDao::countKeyAchievementByDateRange(const QDate &start, const QDate &end)
{
    QSqlQuery query(db_);
    if (start.isValid() && end.isValid()) {
        query.prepare(
            "SELECT COUNT(*) FROM achievement a "
            "JOIN task t ON a.task_id = t.id "
            "WHERE t.status != ? AND a.is_key_achievement = 1 "
            "AND SUBSTR(a.create_time, 1, 10) >= ? AND SUBSTR(a.create_time, 1, 10) <= ?");
        query.addBindValue(QStringLiteral("已删除"));
        query.addBindValue(start.toString(QStringLiteral("yyyy-MM-dd")));
        query.addBindValue(end.toString(QStringLiteral("yyyy-MM-dd")));
    } else {
        query.prepare(
            "SELECT COUNT(*) FROM achievement a "
            "JOIN task t ON a.task_id = t.id "
            "WHERE t.status != ? AND a.is_key_achievement = 1");
        query.addBindValue(QStringLiteral("已删除"));
    }
    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::countKeyAchievementByDateRange 失败: %1").arg(query.lastError().text()));
        return 0;
    }
    if (query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

QList<QPair<QString, int>> AchievementDao::categoryCountByYear(int year)
{
    QList<QPair<QString, int>> result;
    QSqlQuery query(db_);
    // JOIN task 表获取 category 字段，按分类分组计数（排除已删除）
    query.prepare(
        "SELECT t.category, COUNT(*) AS cnt "
        "FROM achievement a "
        "JOIN task t ON a.task_id = t.id "
        "WHERE t.status != ? AND SUBSTR(a.create_time, 1, 4) = ? "
        "GROUP BY t.category "
        "ORDER BY cnt DESC");
    query.addBindValue(QStringLiteral("已删除"));
    query.addBindValue(QString::number(year));
    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::categoryCountByYear 失败: %1").arg(query.lastError().text()));
        return result;
    }
    while (query.next()) {
        QString category = query.value(0).toString();
        int count = query.value(1).toInt();
        result.append(qMakePair(category, count));
    }
    return result;
}

QList<QPair<QString, int>> AchievementDao::sourceCountByYear(int year)
{
    QList<QPair<QString, int>> result;
    QSqlQuery query(db_);
    // JOIN task 表获取 source 字段，按来源分组计数（排除已删除）
    query.prepare(
        "SELECT t.source, COUNT(*) AS cnt "
        "FROM achievement a "
        "JOIN task t ON a.task_id = t.id "
        "WHERE t.status != ? AND SUBSTR(a.create_time, 1, 4) = ? "
        "GROUP BY t.source "
        "ORDER BY cnt DESC");
    query.addBindValue(QStringLiteral("已删除"));
    query.addBindValue(QString::number(year));
    if (!query.exec()) {
        Logger::instance().error(QStringLiteral("AchievementDao::sourceCountByYear 失败: %1").arg(query.lastError().text()));
        return result;
    }
    while (query.next()) {
        QString source = query.value(0).toString();
        int count = query.value(1).toInt();
        result.append(qMakePair(source, count));
    }
    return result;
}

// ============================================================================
// 私有辅助方法
// ============================================================================

Achievement AchievementDao::achievementFromQuery(QSqlQuery &query)
{
    Achievement achievement;
    achievement.id = query.value("id").toInt();
    achievement.taskId = query.value("task_id").toInt();
    achievement.workContent = query.value("work_content").toString();
    achievement.workObject = query.value("work_object").toString();
    achievement.resultCount = query.value("result_count").toInt();
    // result_amount 为 qint64（分），使用 toLongLong 避免精度丢失
    achievement.resultAmount = query.value("result_amount").toLongLong();
    achievement.description = query.value("description").toString();
    // 布尔字段存储为 INTEGER 0/1
    achievement.isAnnual = query.value("is_annual").toInt() != 0;
    achievement.isKeyAchievement = query.value("is_key_achievement").toInt() != 0;
    // 时间字段格式 "yyyy-MM-dd HH:mm:ss"
    QString createTimeStr = query.value("create_time").toString();
    if (!createTimeStr.isEmpty()) {
        achievement.createTime = DateUtil::parseDateTime(createTimeStr);
    }
    return achievement;
}
