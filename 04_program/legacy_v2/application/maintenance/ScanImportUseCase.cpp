#include "application/maintenance/ScanImportUseCase.h"

#include "database/DatabaseManager.h"
#include "database/ReferenceMaterialDao.h"
#include "database/TaskDao.h"
#include "service/FileService.h"
#include "service/ScanMatchService.h"
#include "utils/Logger.h"

ScanImportData ScanImportUseCase::scan() const
{
    const QString workDir = FileService().getWorkDir();
    if (workDir.isEmpty()) {
        return {};
    }
    return {true, ScanMatchService().scanForImport(workDir)};
}

ScanImportSummary ScanImportUseCase::importSelected(
    const QList<ScanImportItem> &selectedItems, int totalItemCount) const
{
    const QString workDir = FileService().getWorkDir();
    ScanMatchService service;
    ScanImportSummary summary;
    for (const ScanImportItem &item : selectedItems) {
        const TaskResult result = service.importScanItem(item, workDir);
        if (result.ok) {
            ++summary.successCount;
        } else if (item.isDuplicate) {
            ++summary.skipCount;
        } else {
            ++summary.failCount;
            Logger::instance().warn(QStringLiteral("ScanImportDialog: 导入失败: %1 - %2")
                                        .arg(item.folderName, result.error));
        }
    }
    summary.skipCount += totalItemCount - selectedItems.size();
    return summary;
}

std::optional<Task> ScanImportUseCase::findExistingTask(int taskId) const
{
    if (taskId <= 0) return std::nullopt;
    return TaskDao(DatabaseManager::instance().database()).findById(taskId);
}

std::optional<ReferenceMaterial> ScanImportUseCase::findExistingReference(int refId) const
{
    if (refId <= 0) return std::nullopt;
    return ReferenceMaterialDao(DatabaseManager::instance().database()).findById(refId);
}

TaskResult ScanImportUseCase::resolveTaskConflict(
    const ScanImportItem &item, bool merge, const QMap<QString, QString> &choices) const
{
    return ScanMatchService().resolveConflict(item, merge, choices);
}

TaskResult ScanImportUseCase::resolveReferenceConflict(
    const ScanImportItem &item, bool merge, const QMap<QString, QString> &choices) const
{
    return ScanMatchService().resolveReferenceConflict(item, merge, choices);
}
