#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QSqlQuery>
#include <QTableView>
#include <QTextEdit>
#include <QTimer>
#include <QShortcut>

#include "AchievementDialog.h"
#include "AchievementView.h"
#include "MainWindow.h"
#include "application/achievement/AchievementUseCase.h"
#include "DatabaseManager.h"
#include "SettingsDao.h"
#include "TaskDetailView.h"
#include "database/AchievementDao.h"
#include "database/TaskDao.h"
#include "models/ExportConfig.h"
#include "models/Task.h"
#include "service/FileService.h"
#include "service/ScanMatchService.h"
#include "service/TaskInfoFile.h"
#include "service/TaskService.h"
#include "utils/PathUtil.h"
#include "utils/WordExport.h"
#include "widgets/StyledMessageBox.h"

namespace {

TaskResult createTask(const QString &title, bool isKeyTask = false)
{
    Task task;
    task.title = title;
    task.category = QStringLiteral("报");
    task.source = QStringLiteral("S08 来源");
    task.handler = QStringLiteral("本人");
    task.description = QStringLiteral("S08 任务说明");
    task.isKeyTask = isKeyTask;
    TaskService service;
    return service.createTask(task);
}

void saveTriggeredAchievement(const QString &capturePath = QString())
{
    QTimer::singleShot(0, [capturePath]() {
        auto *dialog = qobject_cast<AchievementDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        dialog->findChild<QLineEdit *>(QStringLiteral("achievementWorkContentEdit"))
            ->setText(QStringLiteral("S08 完成触发成果"));
        dialog->findChild<QLineEdit *>(QStringLiteral("achievementResultCountEdit"))->setText(QStringLiteral("2"));
        dialog->findChild<QLineEdit *>(QStringLiteral("achievementResultAmountEdit"))->setText(QStringLiteral("9.50"));
        dialog->findChild<QCheckBox *>(QStringLiteral("achievementAnnualCheck"))->setChecked(true);
        if (!capturePath.isEmpty()) dialog->grab().save(capturePath);
        QMetaObject::invokeMethod(dialog, "onSaveClicked", Qt::DirectConnection);
    });
}

bool editAchievement(QPushButton *button, const Achievement &expected,
                     const QString &newContent, const QString &newAmount,
                     const QString &capturePath)
{
    bool verified = false;
    QObject timerContext;
    QTimer::singleShot(0, &timerContext, [&]() {
        auto *dialog = qobject_cast<AchievementDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        auto *content = dialog->findChild<QLineEdit *>("achievementWorkContentEdit");
        auto *object = dialog->findChild<QLineEdit *>("achievementWorkObjectEdit");
        auto *count = dialog->findChild<QLineEdit *>("achievementResultCountEdit");
        auto *amount = dialog->findChild<QLineEdit *>("achievementResultAmountEdit");
        auto *description = dialog->findChild<QTextEdit *>("achievementDescriptionEdit");
        auto *annual = dialog->findChild<QCheckBox *>("achievementAnnualCheck");
        auto *key = dialog->findChild<QCheckBox *>("achievementKeyCheck");
        auto *save = dialog->findChild<QPushButton *>("btnPrimary");
        if (!content || !object || !count || !amount || !description || !annual || !key || !save
            || content->text() != expected.workContent || object->text() != expected.workObject
            || count->text().toInt() != expected.resultCount
            || amount->text() != QString::number(expected.amountInYuan(), 'f', 2)
            || description->toPlainText() != expected.description
            || annual->isChecked() != expected.isAnnual || key->isChecked() != expected.isKeyAchievement
            || save->text() != QStringLiteral("保存") || !dialog->grab().save(capturePath)) {
            dialog->reject();
            return;
        }
        content->setText(newContent);
        amount->setText(newAmount);
        verified = true;
        save->click();
    });
    button->click();
    return verified;
}

bool answerDelete(QPushButton *button, bool confirm)
{
    bool answered = false;
    QObject timerContext;
    QTimer::singleShot(0, &timerContext, [&]() {
        auto *dialog = qobject_cast<StyledMessageBox *>(QApplication::activeModalWidget());
        if (!dialog) return;
        const QString text = confirm ? QStringLiteral("确认删除") : QStringLiteral("取消");
        for (auto *choice : dialog->findChildren<QPushButton *>()) {
            if (choice->text() == text) {
                answered = true;
                choice->click();
                return;
            }
        }
        dialog->reject();
    });
    button->click();
    return answered;
}

bool centeredTags(QTableView *table, int row, int expectedCount)
{
    const QRect cell = table->visualRect(table->model()->index(row, 6));
    const QImage image = table->viewport()->grab(cell).toImage();
    int left = image.width();
    int right = -1;
    int count = 0;
    bool previous = false;
    for (int x = 0; x < image.width(); ++x) {
        bool badge = false;
        for (int y = 0; y < image.height(); ++y) {
            const QRgb pixel = image.pixel(x, y);
            if (pixel == qRgb(255, 247, 237) || pixel == qRgb(239, 246, 255)) {
                badge = true;
                break;
            }
        }
        if (badge) {
            if (!previous) ++count;
            left = qMin(left, x);
            right = x;
        }
        previous = badge;
    }
    const int rightInset = image.width() - 1 - right;
    return count == expectedCount && left >= 10 && rightInset >= 10
        && qAbs(left - rightInset) <= 1;
}

bool opensTaskDetail(QTableView *table, int row, const QString &expectedTitle)
{
    bool opened = false;
    QObject timerContext;
    QTimer::singleShot(0, &timerContext, [&]() {
        auto *dialog = qobject_cast<TaskDetailView *>(QApplication::activeModalWidget());
        if (!dialog) return;
        const auto *title = dialog->findChild<QLabel *>("appUiDetailTitle");
        opened = title && title->text() == expectedTitle;
        dialog->reject();
    });
    const QPoint point = table->visualRect(table->model()->index(row, 1)).center();
    QMouseEvent press(QEvent::MouseButtonPress, point, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, point, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(table->viewport(), &press);
    QApplication::sendEvent(table->viewport(), &release);
    return opened;
}

bool verifyAchievementRecovery(const Task &task, const QString &workDir)
{
    const auto db = DatabaseManager::instance().database();
    AchievementDao achievements(db);
    Achievement historical;
    historical.taskId = task.id;
    historical.workContent = QStringLiteral("迁移成果");
    historical.workObject = QStringLiteral("办理对象");
    historical.resultCount = 7;
    historical.resultAmount = 9007199254740993LL;
    historical.description = QStringLiteral("说明\n第二行");
    historical.isAnnual = true;
    historical.isKeyAchievement = true;
    historical.createTime = QDateTime(QDate(2021, 12, 31), QTime(23, 59, 0));
    const auto matches = [&](const std::optional<Achievement> &saved) {
        return saved && saved->workContent == historical.workContent
            && saved->workObject == historical.workObject && saved->resultCount == historical.resultCount
            && saved->resultAmount == historical.resultAmount && saved->description == historical.description
            && saved->isAnnual && saved->isKeyAchievement && saved->createTime == historical.createTime;
    };
    const QString path = TaskInfoFile::path(task.folderPath);
    const QString retained = path + QStringLiteral(".saved");
    if (!QFile::rename(path, retained) || !QDir().mkdir(path)) return false;
    const bool rejected = AchievementUseCase().create(historical) <= 0
        && !achievements.findByTaskId(task.id);
    if (!QDir().rmdir(path) || !QFile::rename(retained, path) || !rejected) return false;

    if (achievements.insert(historical) <= 0 || !TaskInfoFile::reconcileAchievement(task)) return false;
    const auto snapshot = TaskInfoFile::readSnapshot(task.folderPath);
    if (!snapshot || !matches(snapshot->achievement)) return false;

    TaskDao tasks(db);
    if (!tasks.deleteById(task.id)) return false;
    ScanMatchService scanner;
    for (const auto &item : scanner.scanForImport(workDir)) {
        if (item.taskNo != task.taskNo) continue;
        const auto result = scanner.importScanItem(item, workDir);
        if (!result.ok || result.taskId == task.id
            || !matches(achievements.findByTaskId(result.taskId))) return false;
        const auto recovered = tasks.findById(result.taskId);
        if (!recovered || !achievements.deleteByTaskId(result.taskId)
            || !TaskInfoFile::reconcileAchievement(*recovered)
            || !TaskInfoFile::reconcileAchievement(*recovered)) return false;
        const auto restored = achievements.findByTaskId(result.taskId);
        return matches(restored) && restored->taskId == result.taskId
            && achievements.countByYear(2021) == 1;
    }
    return false;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    const QString root = qEnvironmentVariable("NIUMA_TEST_ROOT");
    if (root.isEmpty()) return 1;
    qputenv("NIUMA_DATA_DIR", QDir(root).filePath("Data").toUtf8());
    if (!QDir().mkpath(root) || !DatabaseManager::instance().initialize(PathUtil::databasePath())) return 2;
    QSqlQuery query(DatabaseManager::instance().database());
    if (!query.exec("DELETE FROM achievement") || !query.exec("DELETE FROM task")) return 3;
    FileService fileService;
    const QString workRoot = QDir(root).filePath(QStringLiteral("work-root"));
    if (QDir(workRoot).exists() && !QDir(workRoot).removeRecursively()) return 27;
    if (!fileService.initializeWorkDir(workRoot).success) return 4;

    TaskResult directTask = createTask(QStringLiteral("S08 直接登记任务"));
    if (!directTask.ok) return 5;
    AchievementDialog skipped(directTask.taskId, QStringLiteral("报"), QStringLiteral("S08 直接登记任务"));
    skipped.show();
    app.processEvents();
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&skipped, &escape);
    if (skipped.result() != QDialog::Rejected || skipped.getAchievement().has_value()) return 6;

    AchievementDialog dialog(directTask.taskId, QStringLiteral("报"), QStringLiteral("S08 直接登记任务"));
    dialog.show();
    app.processEvents();
    auto *content = dialog.findChild<QLineEdit *>(QStringLiteral("achievementWorkContentEdit"));
    auto *amount = dialog.findChild<QLineEdit *>(QStringLiteral("achievementResultAmountEdit"));
    auto *description = dialog.findChild<QTextEdit *>(QStringLiteral("achievementDescriptionEdit"));
    auto *annual = dialog.findChild<QCheckBox *>(QStringLiteral("achievementAnnualCheck"));
    auto *key = dialog.findChild<QCheckBox *>(QStringLiteral("achievementKeyCheck"));
    auto *saveShortcut = dialog.findChild<QShortcut *>(QStringLiteral("shortcutSaveAchievement"));
    if (!content || !amount || !description || !annual || !key || dialog.minimumWidth() != 560
        || !saveShortcut || saveShortcut->key() != QKeySequence::Save
        || description->height() != 72 || !annual->isChecked()) return 7;
    content->setText(QStringLiteral("S08 成果内容"));
    dialog.findChild<QLineEdit *>("achievementWorkObjectEdit")->setText(QStringLiteral("S08 办理对象"));
    description->setPlainText(QStringLiteral("第一行说明\n第二行说明"));
    amount->setText(QStringLiteral("12.34"));
    dialog.findChild<QLineEdit *>(QStringLiteral("achievementResultCountEdit"))->setText(QStringLiteral("3"));
    annual->setChecked(true);
    if (key->isChecked()) return 42;
    if (!QMetaObject::invokeMethod(saveShortcut, "activated", Qt::DirectConnection)) return 8;
    AchievementDao achievementDao(DatabaseManager::instance().database());
    auto directAchievement = achievementDao.findByTaskId(directTask.taskId);
    if (!directAchievement.has_value() || directAchievement->resultAmount != 1234
        || !directAchievement->isAnnual || directAchievement->isKeyAchievement) return 9;
    TaskService taskService;
    if (!taskService.completeTask(directTask.taskId).ok) return 10;

    const QString triggerTitle = QStringLiteral("S08 完成触发任务");
    TaskResult triggerTask = createTask(triggerTitle, true);
    if (!triggerTask.ok) return 11;
    TaskDetailView skipKey(triggerTask.taskId);
    bool keyWasChecked = false;
    QTimer::singleShot(0, &skipKey, [&]() {
        auto *dialog = qobject_cast<AchievementDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        auto *check = dialog->findChild<QCheckBox *>("achievementKeyCheck");
        keyWasChecked = check && check->isChecked();
        dialog->reject();
    });
    if (!QMetaObject::invokeMethod(&skipKey, "onCompleteClicked", Qt::DirectConnection)
        || !keyWasChecked || achievementDao.findByTaskId(triggerTask.taskId)) return 43;
    const auto skippedTask = taskService.getTaskById(triggerTask.taskId);
    if (!skippedTask || !skippedTask->isCompleted() || !taskService.cancelComplete(triggerTask.taskId).ok) return 44;

    TaskDetailView detail(triggerTask.taskId);
    detail.show();
    saveTriggeredAchievement();
    if (!QMetaObject::invokeMethod(&detail, "onCompleteClicked", Qt::DirectConnection)) return 12;
    auto completedTask = taskService.getTaskById(triggerTask.taskId);
    auto triggeredAchievement = achievementDao.findByTaskId(triggerTask.taskId);
    if (!completedTask.has_value() || !completedTask->isCompleted() || !triggeredAchievement.has_value()
        || triggeredAchievement->resultAmount != 950 || !triggeredAchievement->isAnnual
        || !triggeredAchievement->isKeyAchievement) return 13;

    MainWindow window;
    window.resize(1440, 900);
    window.show();
    auto *sidebar = window.findChild<QListWidget *>("sidebar");
    auto *view = window.findChild<AchievementView *>();
    if (!sidebar || !view) return 45;
    sidebar->setCurrentRow(4);
    app.processEvents();
    auto *table = view->findChild<QTableView *>(QStringLiteral("achievementTable"));
    auto *total = view->findChild<QLabel *>(QStringLiteral("achievementTotalStat"));
    auto *amountStat = view->findChild<QLabel *>(QStringLiteral("achievementAmountStat"));
    auto *keyStat = view->findChild<QLabel *>(QStringLiteral("achievementKeyStat"));
    if (!table || !total || !amountStat || !keyStat || table->model()->rowCount() != 2
        || total->text() != QStringLiteral("2") || amountStat->text() != QStringLiteral("¥21.84")
        || keyStat->text() != QStringLiteral("1")) return 14;
    if (table->model()->index(0, 1).data(Qt::TextAlignmentRole).toInt() != (Qt::AlignLeft | Qt::AlignVCenter)
        || table->model()->index(0, 2).data(Qt::TextAlignmentRole).toInt() != (Qt::AlignLeft | Qt::AlignVCenter)) return 26;
    for (int row = 0; row < 2; ++row) {
        const bool direct = table->model()->index(row, 1).data().toString() == directAchievement->workContent;
        if (!centeredTags(table, row, direct ? 1 : 2)) return 46;
        if (!opensTaskDetail(table, row, direct ? QStringLiteral("S08 直接登记任务") : triggerTitle)) return 47;
    }

    ExportConfig config;
    config.reportTitle = QStringLiteral("S08 测试总结");
    if (!SettingsDao(DatabaseManager::instance().database()).setValue("export_config", config.toJson())) return 15;
    const QString outputPath = QDir(root).filePath("S08-summary.doc");
    WordExport::ExportResult exported = AchievementUseCase().exportAnnualReport(
        QDate::currentDate().year(), outputPath);
    if (!exported.success || !QFile::exists(outputPath) || exported.itemCount < 4) return 15;
    QFile output(outputPath);
    if (!output.open(QIODevice::ReadOnly)) return 16;
    const QByteArray document = output.readAll();
    if (!document.contains("S08") || !document.contains("\xE6\x88\x90\xE6\x9E\x9C")
        || !document.contains("\xE5\xB7\xA5\xE4\xBD\x9C\xE5\x88\x86\xE7\xB1\xBB\xE7\xBB\x9F\xE8\xAE\xA1")
        || !document.contains("\xE5\xB7\xA5\xE4\xBD\x9C\xE6\x9D\xA5\xE6\xBA\x90\xE7\xBB\x9F\xE8\xAE\xA1")
        || !document.contains("\xE9\x87\x8D\xE7\x82\xB9\xE5\xB7\xA5\xE4\xBD\x9C\xE6\x88\x90\xE6\x95\x88\xE6\x91\x98\xE8\xA6\x81")
        || !document.contains("\xE7\xAC\xAC\xE4\xB8\x80\xE8\xA1\x8C\xE8\xAF\xB4\xE6\x98\x8E")) return 17;
    WordExport::ExportResult failed = AchievementUseCase().exportAnnualReport(
        QDate::currentDate().year(), QDir(root).filePath("missing-parent/S08-summary.doc"));
    if (failed.success) return 18;

    TaskDetailView recorded(directTask.taskId);
    recorded.show();
    auto *section = recorded.findChild<QFrame *>("achievementSection");
    auto *scroll = recorded.findChild<QScrollArea *>("detailScroll");
    auto *modify = recorded.findChild<QPushButton *>("addAchievementBtn");
    auto *remove = recorded.findChild<QPushButton *>("deleteAchievementBtn");
    auto *headerEdit = recorded.findChild<QPushButton *>("headerEditBtn");
    auto *headerDelete = recorded.findChild<QPushButton *>("headerDeleteBtn");
    if (!section || !scroll || !modify || !remove || !headerEdit || !headerDelete) return 30;
    scroll->ensureWidgetVisible(section);
    app.processEvents();
    if (!modify->isVisible() || !remove->isVisible() || modify->text() != QStringLiteral("修改成果")
        || modify->y() != remove->y() || modify->geometry().right() >= remove->x()
        || remove->y() < 12 || remove->y() != section->width() - remove->geometry().right() - 1
        || modify->height() != headerEdit->height() || remove->height() != headerDelete->height()
        || modify->font().pixelSize() != headerEdit->font().pixelSize()
        || remove->styleSheet() != headerDelete->styleSheet()
        || !section->grab().save(QDir(root).filePath("achievement-detail-actions.png"))) return 31;
    const QString detailContent = QStringLiteral("详情修改成果");
    if (!editAchievement(modify, *directAchievement, detailContent, QStringLiteral("22.50"),
                         QDir(root).filePath("achievement-edit-detail.png"))) return 32;
    const auto detailEdited = achievementDao.findByTaskId(directTask.taskId);
    if (!detailEdited || detailEdited->id != directAchievement->id
        || detailEdited->createTime != directAchievement->createTime
        || detailEdited->workContent != detailContent || detailEdited->resultAmount != 2250) return 33;
    const auto completedDirect = taskService.getTaskById(directTask.taskId);
    if (!completedDirect) return 48;
    const auto editedSnapshot = TaskInfoFile::readSnapshot(completedDirect->folderPath);
    if (!editedSnapshot || !editedSnapshot->achievement
        || editedSnapshot->achievement->workContent != detailContent
        || editedSnapshot->achievement->resultAmount != 2250) return 49;
    recorded.close();

    view->refresh();
    app.processEvents();
    auto *model = table->model();
    if (model->columnCount() != 8 || model->headerData(7, Qt::Horizontal).toString() != QStringLiteral("操作")
        || total->text() != QStringLiteral("2") || amountStat->text() != QStringLiteral("¥32.00")) return 34;
    const auto rowAction = [table, model](const QString &text, const char *name) -> QPushButton * {
        for (int row = 0; row < model->rowCount(); ++row) {
            if (model->index(row, 1).data().toString() != text) continue;
            auto *actions = table->indexWidget(model->index(row, 7));
            return actions ? actions->findChild<QPushButton *>(name) : nullptr;
        }
        return nullptr;
    };
    auto *rowEdit = rowAction(detailContent, "achievementRowEdit");
    const QString annualContent = QStringLiteral("年度页面编辑成果");
    if (!rowEdit || !rowEdit->isVisible()
        || !view->grab().save(QDir(root).filePath("achievement-annual-actions.png"))
        || !editAchievement(rowEdit, *detailEdited, annualContent, QStringLiteral("30.05"),
                            QDir(root).filePath("achievement-edit-annual.png"))) return 35;
    const auto annualEdited = achievementDao.findByTaskId(directTask.taskId);
    if (!annualEdited || annualEdited->id != directAchievement->id
        || annualEdited->createTime != directAchievement->createTime || annualEdited->resultAmount != 3005
        || annualEdited->workContent != annualContent || amountStat->text() != QStringLiteral("¥39.55")) return 36;

    auto *rowDelete = rowAction(annualContent, "achievementRowDelete");
    if (!rowDelete || !answerDelete(rowDelete, false) || !achievementDao.findByTaskId(directTask.taskId)
        || !answerDelete(rowDelete, true) || achievementDao.findByTaskId(directTask.taskId)
        || table->model()->rowCount() != 1 || amountStat->text() != QStringLiteral("¥9.50")
        || keyStat->text() != QStringLiteral("1")) return 37;
    const auto unchangedTask = taskService.getTaskById(directTask.taskId);
    if (!unchangedTask || !unchangedTask->isCompleted()) return 38;
    const auto deletedSnapshot = TaskInfoFile::readSnapshot(unchangedTask->folderPath);
    if (!deletedSnapshot || deletedSnapshot->achievement) return 50;

    TaskDetailView otherDetail(triggerTask.taskId);
    otherDetail.show();
    auto *otherRemove = otherDetail.findChild<QPushButton *>("deleteAchievementBtn");
    auto *supplement = otherDetail.findChild<QPushButton *>("addAchievementBtn");
    auto *otherSection = otherDetail.findChild<QFrame *>("achievementSection");
    if (!otherRemove || !supplement || !otherSection || !answerDelete(otherRemove, true)
        || achievementDao.findByTaskId(triggerTask.taskId)) return 39;
    app.processEvents();
    if (otherRemove->isVisible() || !supplement->isVisible() || supplement->text() != QStringLiteral("补录成果")
        || supplement->height() != headerEdit->height()
        || !otherSection->grab().save(QDir(root).filePath("achievement-detail-supplement.png"))) return 40;
    const QString supplementCapture = QDir(root).filePath("achievement-supplement-default.png");
    saveTriggeredAchievement(supplementCapture);
    supplement->click();
    const auto supplemented = achievementDao.findByTaskId(triggerTask.taskId);
    if (!supplemented || !supplemented->isKeyAchievement || !QFile::exists(supplementCapture)
        || supplement->text() != QStringLiteral("修改成果") || !otherRemove->isVisible()) return 41;
    if (!verifyAchievementRecovery(*unchangedTask, fileService.getWorkDir())) return 51;

    // V3.2.7: 验证已删除任务的成果被自动排除 + 季度报表与 ExportConfig 开关生效
    {
        TaskResult ghostTask = createTask(QStringLiteral("S08 已删孤儿任务"));
        if (!ghostTask.ok || !taskService.completeTask(ghostTask.taskId).ok) return 52;
        Achievement ghostAch;
        ghostAch.taskId = ghostTask.taskId;
        ghostAch.workContent = QStringLiteral("已删任务孤儿成果");
        ghostAch.resultCount = 1;
        ghostAch.resultAmount = 50000;
        ghostAch.isAnnual = true;
        ghostAch.isKeyAchievement = true;
        ghostAch.createTime = QDateTime::currentDateTime();
        if (achievementDao.insert(ghostAch) <= 0) return 53;

        const int currentYear = QDate::currentDate().year();
        const int countBeforeDelete = achievementDao.countByYear(currentYear);
        const qint64 amountBeforeDelete = achievementDao.sumAmountByYear(currentYear);
        if (!taskService.deleteTask(ghostTask.taskId).ok) return 54;
        if (achievementDao.countByYear(currentYear) != countBeforeDelete - 1
            || achievementDao.sumAmountByYear(currentYear) != amountBeforeDelete - 50000) return 55;

        ExportConfig minimalConfig;
        minimalConfig.reportTitle = QStringLiteral("S08 极简季度总结");
        minimalConfig.includeCategoryStats = false;
        minimalConfig.includeSourceStats = false;
        minimalConfig.includeKeyAchievements = false;
        if (!SettingsDao(DatabaseManager::instance().database()).setValue("export_config", minimalConfig.toJson())) return 56;

        const int currentMonth = QDate::currentDate().month();
        const WordExport::ReportPeriod quarter = currentMonth <= 3 ? WordExport::ReportPeriod::Q1
            : (currentMonth <= 6 ? WordExport::ReportPeriod::Q2
               : (currentMonth <= 9 ? WordExport::ReportPeriod::Q3 : WordExport::ReportPeriod::Q4));
        const QString qPath = QDir(root).filePath(QStringLiteral("S08-quarter.doc"));
        const WordExport::ExportResult qRes = AchievementUseCase().exportReport(currentYear, quarter, qPath);
        if (!qRes.success || !QFile::exists(qPath)) return 57;
        QFile qFile(qPath);
        if (!qFile.open(QIODevice::ReadOnly)) return 58;
        const QByteArray qDoc = qFile.readAll();
        if (qDoc.contains("\xE5\xB7\xB2\xE5\x88\xA0\xE4\xBB\xBB\xE5\x8A\xA1\xE5\xAD\xA4\xE5\x84\xBF\xE6\x88\x90\xE6\x9E\x9C")
            || qDoc.contains("\xE5\xB7\xA5\xE4\xBD\x9C\xE5\x88\x86\xE7\xB1\xBB\xE7\xBB\x9F\xE8\xAE\xA1")
            || qDoc.contains("\xE5\xB7\xA5\xE4\xBD\x9C\xE6\x9D\xA5\xE6\xBA\x90\xE7\xBB\x9F\xE8\xAE\xA1")
            || qDoc.contains("\xE9\x87\x8D\xE7\x82\xB9\xE5\xB7\xA5\xE4\xBD\x9C\xE6\x88\x90\xE6\x95\x88\xE6\x91\x98\xE8\xA6\x81")) {
            return 59;
        }
    }

    DatabaseManager::instance().close();
    return 0;
}
