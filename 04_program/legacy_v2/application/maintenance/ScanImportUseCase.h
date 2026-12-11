#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <optional>

#include "models/ReferenceMaterial.h"
#include "models/ScanImportItem.h"
#include "models/Task.h"
#include "service/TaskService.h"

struct ScanImportData {
    bool workDirConfigured = false;
    QList<ScanImportItem> items;
};

struct ScanImportSummary {
    int successCount = 0;
    int skipCount = 0;
    int failCount = 0;
};

class ScanImportUseCase {
public:
    ScanImportData scan() const;
    ScanImportSummary importSelected(const QList<ScanImportItem> &selectedItems,
                                     int totalItemCount) const;
    std::optional<Task> findExistingTask(int taskId) const;
    std::optional<ReferenceMaterial> findExistingReference(int refId) const;
    TaskResult resolveTaskConflict(const ScanImportItem &item,
                                   bool merge,
                                   const QMap<QString, QString> &choices) const;
    TaskResult resolveReferenceConflict(const ScanImportItem &item,
                                        bool merge,
                                        const QMap<QString, QString> &choices) const;
};
