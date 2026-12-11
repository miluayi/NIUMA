#pragma once

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QLocale>
#include <QMimeData>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>
#include <functional>

#include "widgets/StyledMessageBox.h"

// 详情页通用附件列表与拖拽补传组件（供 TaskDetailView 与 ReferenceDetailDialog 复用）：
// - 递归展示子目录（01_原始资料 / 02_工作底稿 / 03_反馈成果）中的真实文件，隐藏 .niuma-* 元数据文件
// - 双击文件直接调用系统关联程序打开
// - 支持直接拖入文件或点击“＋ 添加文件”归档到对应目录（保留源文件、重名自动顺延）
class DetailAttachmentPanel final : public QFrame {
public:
    explicit DetailAttachmentPanel(const QString &sectionTitle, QWidget *parent = nullptr)
        : QFrame(parent)
    {
        setObjectName(QStringLiteral("detailAttachmentPanel"));
        setAcceptDrops(true);
        setStyleSheet(QStringLiteral(
            "QFrame#detailAttachmentPanel { background:#FFFFFF; border:none; border-radius:12px; }"));

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(8);

        // 标题行：左侧标题 + 右侧（可选子目录选择 + 添加文件按钮）
        auto *headerRow = new QHBoxLayout();
        headerRow->setContentsMargins(0, 0, 0, 0);
        headerRow->setSpacing(8);

        titleLabel_ = new QLabel(sectionTitle, this);
        titleLabel_->setStyleSheet(QStringLiteral("font-size:14px; color:#111827; border:none;"));
        headerRow->addWidget(titleLabel_);

        countHintLabel_ = new QLabel(this);
        countHintLabel_->setObjectName(QStringLiteral("attachmentCountHint"));
        countHintLabel_->setProperty("appUiNoLabelReset", true);
        countHintLabel_->setStyleSheet(QStringLiteral(
            "font-size:12px; color:#64748B; background:transparent; border:none; padding:0;"));
        headerRow->addWidget(countHintLabel_);
        headerRow->addStretch();

        subdirCombo_ = new QComboBox(this);
        subdirCombo_->setObjectName(QStringLiteral("attachmentTargetSubdirCombo"));
        subdirCombo_->setFixedWidth(136);
        subdirCombo_->addItem(QStringLiteral("01_原始资料"));
        subdirCombo_->addItem(QStringLiteral("02_工作底稿"));
        subdirCombo_->addItem(QStringLiteral("03_反馈成果"));
        subdirCombo_->setToolTip(QStringLiteral("选择新添加文件的归入子目录"));
        subdirCombo_->hide();
        headerRow->addWidget(subdirCombo_);

        addBtn_ = new QPushButton(QStringLiteral("＋ 添加文件"), this);
        addBtn_->setObjectName(QStringLiteral("detailAddFileBtn"));
        addBtn_->setCursor(Qt::PointingHandCursor);
        addBtn_->setFocusPolicy(Qt::NoFocus);
        addBtn_->setStyleSheet(QStringLiteral(
            "QPushButton#detailAddFileBtn {"
            "  background:#EFF6FF; color:#2463EB; border:1px solid #BFDBFE;"
            "  border-radius:6px; padding:5px 12px; font-size:13px;"
            "}"
            "QPushButton#detailAddFileBtn:hover { background:#DBEAFE; border-color:#93C5FD; }"
            "QPushButton#detailAddFileBtn:disabled { background:#F1F5F9; color:#94A3B8; border-color:#E2E8F0; }"));
        connect(addBtn_, &QPushButton::clicked, this, [this]() { onChooseFiles(); });
        headerRow->addWidget(addBtn_);

        layout->addLayout(headerRow);

        // 附件内容框（支持拖入高亮）
        dropContainer_ = new QFrame(this);
        dropContainer_->setObjectName(QStringLiteral("attachmentDropContainer"));
        applyNormalContainerStyle();
        auto *dropLayout = new QVBoxLayout(dropContainer_);
        dropLayout->setContentsMargins(6, 6, 6, 6);
        dropLayout->setSpacing(4);

        statusLabel_ = new QLabel(dropContainer_);
        statusLabel_->setObjectName(QStringLiteral("attachmentStatusLabel"));
        statusLabel_->setWordWrap(true);
        statusLabel_->setProperty("appUiNoLabelReset", true);
        statusLabel_->setStyleSheet(QStringLiteral(
            "color:#64748B; font-size:13px; padding:10px 8px; background:transparent; border:none;"));
        dropLayout->addWidget(statusLabel_);

        fileList_ = new QListWidget(dropContainer_);
        fileList_->setObjectName(QStringLiteral("detailAttachmentList"));
        fileList_->setFrameShape(QFrame::NoFrame);
        fileList_->setSelectionMode(QAbstractItemView::SingleSelection);
        fileList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        fileList_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        fileList_->setIconSize(QSize(16, 16));
        fileList_->setStyleSheet(QStringLiteral(
            "QListWidget#detailAttachmentList { background:transparent; border:none; outline:none; font-size:13px; color:#111827; }"
            "QListWidget#detailAttachmentList::item { padding:6px 8px; border-radius:6px; }"
            "QListWidget#detailAttachmentList::item:hover { background:#EFF6FF; }"
            "QListWidget#detailAttachmentList::item:selected { background:#E0EAFF; color:#1D4ED8; }"));
        connect(fileList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
            if (!item) return;
            const QString filePath = item->data(Qt::UserRole).toString();
            if (!filePath.isEmpty() && QFileInfo::exists(filePath)) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
            }
        });
        dropLayout->addWidget(fileList_);

        hintFooter_ = new QLabel(QStringLiteral("提示：双击文件可直接打开，也可拖拽文件到此处快速归档"), dropContainer_);
        hintFooter_->setProperty("appUiNoLabelReset", true);
        hintFooter_->setStyleSheet(QStringLiteral(
            "color:#94A3B8; font-size:12px; padding:2px 8px 4px 8px; background:transparent; border:none;"));
        dropLayout->addWidget(hintFooter_);

        layout->addWidget(dropContainer_);
    }

    std::function<void(const QStringList &)> onFilesAdded;

    void setFolder(const QString &folderPath, bool hasSubdirs)
    {
        folderPath_ = folderPath;
        hasSubdirs_ = hasSubdirs;
        subdirCombo_->setVisible(hasSubdirs && !folderPath.isEmpty() && QDir(folderPath).exists());
        reloadFiles();
    }

    QListWidget *fileListWidget() const { return fileList_; }
    QPushButton *addFileButton() const { return addBtn_; }

    void reloadFiles()
    {
        fileList_->clear();

        if (folderPath_.trimmed().isEmpty()) {
            addBtn_->setEnabled(false);
            subdirCombo_->hide();
            fileList_->hide();
            hintFooter_->hide();
            countHintLabel_->clear();
            statusLabel_->setText(QStringLiteral("（暂无关联附件目录）"));
            statusLabel_->setStyleSheet(QStringLiteral(
                "color:#64748B; font-size:13px; padding:10px 8px; background:transparent; border:none;"));
            statusLabel_->show();
            return;
        }

        const QDir rootDir(folderPath_);
        if (!rootDir.exists()) {
            addBtn_->setEnabled(false);
            subdirCombo_->hide();
            fileList_->hide();
            hintFooter_->hide();
            countHintLabel_->clear();
            statusLabel_->setText(QStringLiteral("⚠ 附件文件夹不存在，可能未随软件迁移\n路径：%1").arg(folderPath_));
            statusLabel_->setStyleSheet(QStringLiteral(
                "color:#DC2626; font-size:13px; padding:10px 8px; background:#FEF2F2; border-radius:6px; border:none;"));
            statusLabel_->show();
            return;
        }

        addBtn_->setEnabled(true);
        const QStringList knownSubdirs = {
            QStringLiteral("01_原始资料"),
            QStringLiteral("02_工作底稿"),
            QStringLiteral("03_反馈成果")
        };
        bool detectedSubdirs = hasSubdirs_;
        if (!detectedSubdirs) {
            for (const QString &sub : knownSubdirs) {
                if (QDir(rootDir.filePath(sub)).exists()) {
                    detectedSubdirs = true;
                    break;
                }
            }
        }
        subdirCombo_->setVisible(detectedSubdirs);

        QFileIconProvider iconProvider;
        const QLocale locale;
        int fileCount = 0;

        auto appendFilesInDir = [&](const QString &dirPath, const QString &groupPrefix) {
            const QDir d(dirPath);
            if (!d.exists()) return;
            QDirIterator it(dirPath, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            QFileInfoList infos;
            while (it.hasNext()) {
                it.next();
                const QFileInfo fi = it.fileInfo();
                if (fi.fileName().startsWith(QStringLiteral(".niuma-"), Qt::CaseInsensitive)) {
                    continue;
                }
                infos.append(fi);
            }
            std::sort(infos.begin(), infos.end(), [](const QFileInfo &a, const QFileInfo &b) {
                return a.fileName().compare(b.fileName(), Qt::CaseInsensitive) < 0;
            });
            for (const QFileInfo &fi : infos) {
                const QString rel = d.relativeFilePath(fi.absoluteFilePath());
                const QString label = groupPrefix.isEmpty()
                    ? QStringLiteral("%1  （%2）").arg(rel, locale.formattedDataSize(fi.size(), 1))
                    : QStringLiteral("[%1]  %2  （%3）").arg(groupPrefix, rel, locale.formattedDataSize(fi.size(), 1));
                auto *item = new QListWidgetItem(iconProvider.icon(fi), label, fileList_);
                item->setData(Qt::UserRole, fi.absoluteFilePath());
                item->setToolTip(QStringLiteral("双击打开：%1").arg(fi.absoluteFilePath()));
                ++fileCount;
            }
        };

        if (detectedSubdirs) {
            for (const QString &sub : knownSubdirs) {
                appendFilesInDir(rootDir.filePath(sub), sub);
            }
            // 也列出根目录或自定义子目录中的其他文件
            const QFileInfoList topEntries = rootDir.entryInfoList(
                QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name);
            for (const QFileInfo &fi : topEntries) {
                if (fi.fileName().startsWith(QStringLiteral(".niuma-"), Qt::CaseInsensitive)) continue;
                if (fi.isDir()) {
                    if (!knownSubdirs.contains(fi.fileName())) {
                        appendFilesInDir(fi.absoluteFilePath(), fi.fileName());
                    }
                } else {
                    const QString label = QStringLiteral("%1  （%2）")
                        .arg(fi.fileName(), locale.formattedDataSize(fi.size(), 1));
                    auto *item = new QListWidgetItem(iconProvider.icon(fi), label, fileList_);
                    item->setData(Qt::UserRole, fi.absoluteFilePath());
                    item->setToolTip(QStringLiteral("双击打开：%1").arg(fi.absoluteFilePath()));
                    ++fileCount;
                }
            }
        } else {
            appendFilesInDir(folderPath_, QString());
        }

        if (fileCount == 0) {
            countHintLabel_->setText(QStringLiteral("(0 个文件)"));
            fileList_->hide();
            hintFooter_->hide();
            statusLabel_->setText(QStringLiteral("暂无附件，可拖拽文件到此处或点击右上角「＋ 添加文件」快速归档"));
            statusLabel_->setStyleSheet(QStringLiteral(
                "color:#64748B; font-size:13px; padding:12px 8px; background:transparent; border:none;"));
            statusLabel_->show();
        } else {
            countHintLabel_->setText(QStringLiteral("(%1 个文件)").arg(fileCount));
            statusLabel_->hide();
            const int rowHeight = 32;
            const int targetHeight = qBound(42, fileCount * rowHeight + 8, 196);
            fileList_->setFixedHeight(targetHeight);
            fileList_->show();
            hintFooter_->show();
        }
    }

    bool importLocalFiles(const QStringList &sourcePaths)
    {
        if (folderPath_.trimmed().isEmpty() || !QDir(folderPath_).exists() || sourcePaths.isEmpty()) {
            return false;
        }
        QString targetDir = folderPath_;
        if (subdirCombo_->isVisible()) {
            targetDir = QDir(folderPath_).filePath(subdirCombo_->currentText());
            QDir().mkpath(targetDir);
        }

        QStringList addedNames;
        QStringList failedNames;
        for (const QString &srcPath : sourcePaths) {
            const QFileInfo srcInfo(srcPath);
            if (!srcInfo.exists() || !srcInfo.isFile()) continue;
            const QString baseName = srcInfo.completeBaseName();
            const QString suffix = srcInfo.suffix();
            QString destName = srcInfo.fileName();
            QString destPath = QDir(targetDir).filePath(destName);
            int seq = 1;
            while (QFileInfo::exists(destPath)) {
                destName = suffix.isEmpty()
                    ? QStringLiteral("%1(%2)").arg(baseName).arg(seq++)
                    : QStringLiteral("%1(%2).%3").arg(baseName).arg(seq++).arg(suffix);
                destPath = QDir(targetDir).filePath(destName);
            }
            if (QFile::copy(srcPath, destPath)) {
                addedNames.append(destName);
            } else {
                failedNames.append(srcInfo.fileName());
            }
        }

        reloadFiles();
        if (!addedNames.isEmpty() && onFilesAdded) {
            onFilesAdded(addedNames);
        }
        if (!failedNames.isEmpty()) {
            StyledMessageBox::warning(
                this, QStringLiteral("部分文件复制失败"),
                QStringLiteral("以下文件未能添加到目录：\n%1").arg(failedNames.join(QStringLiteral("\n"))));
        }
        return !addedNames.isEmpty();
    }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (!folderPath_.isEmpty() && QDir(folderPath_).exists()
            && event->mimeData() && event->mimeData()->hasUrls()) {
            for (const QUrl &url : event->mimeData()->urls()) {
                if (url.isLocalFile() && QFileInfo(url.toLocalFile()).isFile()) {
                    applyDragHoverStyle();
                    event->acceptProposedAction();
                    return;
                }
            }
        }
        QFrame::dragEnterEvent(event);
    }

    void dragLeaveEvent(QDragLeaveEvent *event) override
    {
        applyNormalContainerStyle();
        QFrame::dragLeaveEvent(event);
    }

    void dropEvent(QDropEvent *event) override
    {
        applyNormalContainerStyle();
        if (!event->mimeData() || !event->mimeData()->hasUrls()) {
            return;
        }
        QStringList paths;
        for (const QUrl &url : event->mimeData()->urls()) {
            if (url.isLocalFile()) {
                const QString local = url.toLocalFile();
                if (QFileInfo(local).isFile()) paths.append(local);
            }
        }
        if (!paths.isEmpty()) {
            importLocalFiles(paths);
            event->acceptProposedAction();
        }
    }

private:
    void applyNormalContainerStyle()
    {
        dropContainer_->setStyleSheet(QStringLiteral(
            "QFrame#attachmentDropContainer {"
            "  background:#F8FAFC; border:1px solid #E2E8F0; border-radius:8px;"
            "}"));
    }

    void applyDragHoverStyle()
    {
        dropContainer_->setStyleSheet(QStringLiteral(
            "QFrame#attachmentDropContainer {"
            "  background:#EFF6FF; border:1px dashed #2463EB; border-radius:8px;"
            "}"));
    }

    void onChooseFiles()
    {
        const QStringList files = QFileDialog::getOpenFileNames(
            this, QStringLiteral("选择要归档的附件文件"));
        if (!files.isEmpty()) {
            importLocalFiles(files);
        }
    }

    QString folderPath_;
    bool hasSubdirs_ = false;
    QLabel *titleLabel_ = nullptr;
    QLabel *countHintLabel_ = nullptr;
    QComboBox *subdirCombo_ = nullptr;
    QPushButton *addBtn_ = nullptr;
    QFrame *dropContainer_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QListWidget *fileList_ = nullptr;
    QLabel *hintFooter_ = nullptr;
};
