#pragma once

#include <QList>
#include <QString>

struct GlobalSearchResult {
    enum class Kind { Task = 0, Reference = 1 };

    Kind kind = Kind::Task;
    int id = 0;
    QString code;       // task_no 或 ref_no
    QString title;      // 任务名称或资料名称
    QString category;   // 催/查/报/办 或 "资料"
    QString status;     // 任务状态（进行中/已完成/他人办理），资料为空
    QString matchHint;  // 命中上下文（如“命中附件：xxx.xlsx”或“来源：xxx”）
    bool isKey = false;
    int score = 0;
    QString sortTime;
};

struct GlobalSearchResponse {
    QList<GlobalSearchResult> topItems;
    int totalCount = 0;
    int taskCount = 0;
    int referenceCount = 0;
};

class GlobalSearchUseCase {
public:
    GlobalSearchResponse search(const QString &rawKeyword, int maxResults = 5) const;
};
