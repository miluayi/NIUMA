#include "application/search/GlobalSearchUseCase.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>
#include <algorithm>

#include "database/DatabaseManager.h"

namespace {

constexpr qint64 kAttachmentScanBudgetMs = 120;

QString findMatchingAttachment(const QString &folderPath, const QString &keyword)
{
    if (folderPath.trimmed().isEmpty() || !QDir(folderPath).exists()) {
        return QString();
    }
    QDirIterator it(folderPath, QDir::Files | QDir::Hidden | QDir::NoSymLinks,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QString name = it.fileName();
        if (name.startsWith(QStringLiteral(".niuma-"), Qt::CaseInsensitive)) {
            continue;
        }
        if (name.contains(keyword, Qt::CaseInsensitive)) {
            return name;
        }
    }
    return QString();
}

int scoreTextMatch(const QString &code,
                   const QString &title,
                   const QString &source,
                   const QString &tag,
                   const QString &handler,
                   const QString &description,
                   const QString &keyword,
                   QString *outHint)
{
    int score = 0;
    QString hint;

    if (code.compare(keyword, Qt::CaseInsensitive) == 0) {
        score = 100;
    } else if (title.compare(keyword, Qt::CaseInsensitive) == 0) {
        score = 96;
    } else if (code.startsWith(keyword, Qt::CaseInsensitive)) {
        score = 95;
    } else if (code.contains(keyword, Qt::CaseInsensitive)) {
        score = 92;
    } else if (title.startsWith(keyword, Qt::CaseInsensitive)) {
        score = 85;
    } else if (title.contains(keyword, Qt::CaseInsensitive)) {
        score = 75;
    } else if (source.contains(keyword, Qt::CaseInsensitive)) {
        score = 55;
        hint = QStringLiteral("来源：%1").arg(source);
    } else if (tag.contains(keyword, Qt::CaseInsensitive)) {
        score = 54;
        hint = QStringLiteral("标签：%1").arg(tag);
    } else if (!handler.isEmpty() && handler.contains(keyword, Qt::CaseInsensitive)) {
        score = 50;
        hint = QStringLiteral("办理人：%1").arg(handler);
    } else if (description.contains(keyword, Qt::CaseInsensitive)) {
        score = 45;
        hint = QStringLiteral("说明内容命中");
    }

    if (outHint) *outHint = hint;
    return score;
}

} // namespace

GlobalSearchResponse GlobalSearchUseCase::search(const QString &rawKeyword, int maxResults) const
{
    GlobalSearchResponse response;
    const QString keyword = rawKeyword.trimmed();
    if (keyword.isEmpty() || maxResults <= 0) {
        return response;
    }

    QSqlDatabase db = DatabaseManager::instance().database();
    if (!db.isOpen()) {
        return response;
    }

    QList<GlobalSearchResult> matched;
    struct PendingAttachmentCheck {
        GlobalSearchResult::Kind kind;
        int id;
        QString code;
        QString title;
        QString category;
        QString status;
        bool isKey;
        QString sortTime;
        QString folderPath;
    };
    QList<PendingAttachmentCheck> attachmentCandidates;

    // 1. 检索全部年度任务（排除回收站已删除）
    {
        QSqlQuery q(db);
        q.prepare(
            "SELECT id, task_no, title, category, source, tag, handler, status, "
            "       is_key_task, description, folder_path, "
            "       COALESCE(NULLIF(update_time, ''), create_time) AS sort_time "
            "FROM task WHERE status != ? "
            "ORDER BY sort_time DESC");
        q.addBindValue(QStringLiteral("已删除"));
        if (q.exec()) {
            while (q.next()) {
                const int id = q.value(0).toInt();
                const QString code = q.value(1).toString();
                const QString title = q.value(2).toString();
                const QString category = q.value(3).toString();
                const QString source = q.value(4).toString();
                const QString tag = q.value(5).toString();
                const QString handler = q.value(6).toString();
                const QString status = q.value(7).toString();
                const bool isKey = q.value(8).toInt() != 0;
                const QString description = q.value(9).toString();
                const QString folderPath = q.value(10).toString();
                const QString sortTime = q.value(11).toString();

                QString hint;
                int score = scoreTextMatch(code, title, source, tag, handler, description, keyword, &hint);
                if (score > 0) {
                    if (status == QStringLiteral("进行中")) score += 4;
                    if (isKey) score += 3;
                    GlobalSearchResult item;
                    item.kind = GlobalSearchResult::Kind::Task;
                    item.id = id;
                    item.code = code;
                    item.title = title;
                    item.category = category;
                    item.status = status;
                    item.matchHint = hint;
                    item.isKey = isKey;
                    item.score = score;
                    item.sortTime = sortTime;
                    matched.append(item);
                } else if (!folderPath.trimmed().isEmpty()) {
                    attachmentCandidates.append({
                        GlobalSearchResult::Kind::Task, id, code, title, category,
                        status, isKey, sortTime, folderPath
                    });
                }
            }
        }
    }

    // 2. 检索全部年度参考资料
    {
        QSqlQuery q(db);
        q.prepare(
            "SELECT id, ref_no, name, source, tag, description, folder_path, "
            "       COALESCE(NULLIF(update_time, ''), create_time) AS sort_time "
            "FROM reference_material "
            "ORDER BY sort_time DESC");
        if (q.exec()) {
            while (q.next()) {
                const int id = q.value(0).toInt();
                const QString code = q.value(1).toString();
                const QString name = q.value(2).toString();
                const QString source = q.value(3).toString();
                const QString tag = q.value(4).toString();
                const QString description = q.value(5).toString();
                const QString folderPath = q.value(6).toString();
                const QString sortTime = q.value(7).toString();

                QString hint;
                const int score = scoreTextMatch(code, name, source, tag, QString(), description, keyword, &hint);
                if (score > 0) {
                    GlobalSearchResult item;
                    item.kind = GlobalSearchResult::Kind::Reference;
                    item.id = id;
                    item.code = code;
                    item.title = name;
                    item.category = QStringLiteral("资料");
                    item.matchHint = hint;
                    item.score = score;
                    item.sortTime = sortTime;
                    matched.append(item);
                } else if (!folderPath.trimmed().isEmpty()) {
                    attachmentCandidates.append({
                        GlobalSearchResult::Kind::Reference, id, code, name,
                        QStringLiteral("资料"), QString(), false, sortTime, folderPath
                    });
                }
            }
        }
    }

    // 3. 在时间预算内补查目录内附件文件名（包含 01_原始资料 等子目录）
    QElapsedTimer timer;
    timer.start();
    for (const auto &candidate : attachmentCandidates) {
        if (timer.elapsed() > kAttachmentScanBudgetMs) {
            break;
        }
        const QString fileName = findMatchingAttachment(candidate.folderPath, keyword);
        if (!fileName.isEmpty()) {
            int score = 65;
            if (candidate.status == QStringLiteral("进行中")) score += 4;
            if (candidate.isKey) score += 3;
            GlobalSearchResult item;
            item.kind = candidate.kind;
            item.id = candidate.id;
            item.code = candidate.code;
            item.title = candidate.title;
            item.category = candidate.category;
            item.status = candidate.status;
            item.matchHint = QStringLiteral("命中附件：%1").arg(fileName);
            item.isKey = candidate.isKey;
            item.score = score;
            item.sortTime = candidate.sortTime;
            matched.append(item);
        }
    }

    std::sort(matched.begin(), matched.end(), [](const GlobalSearchResult &a, const GlobalSearchResult &b) {
        if (a.score != b.score) return a.score > b.score;
        const bool aActive = a.status == QStringLiteral("进行中");
        const bool bActive = b.status == QStringLiteral("进行中");
        if (aActive != bActive) return aActive;
        if (a.sortTime != b.sortTime) return a.sortTime > b.sortTime;
        return a.code > b.code;
    });

    response.totalCount = matched.size();
    for (const GlobalSearchResult &item : matched) {
        if (item.kind == GlobalSearchResult::Kind::Task) ++response.taskCount;
        else ++response.referenceCount;
    }

    const int take = qMin(maxResults, matched.size());
    response.topItems.reserve(take);
    for (int i = 0; i < take; ++i) {
        response.topItems.append(matched.at(i));
    }
    return response;
}
