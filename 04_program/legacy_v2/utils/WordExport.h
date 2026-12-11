/**
 * @file WordExport.h
 * @brief 年度工作总结 Word 导出工具（静态方法集合）
 *
 * Qt 无原生 Word 支持，采用 HTML 格式写入 .doc 文件（Word 兼容）。
 * 文档结构：封面 + 重点工作 + 专项工作 + 主要工作成效。
 *
 * 依赖：Qt5 Core、QtSql、models/ExportConfig、models/Task、models/Achievement
 * 文档：task.md（年度导出）、PRD 13.2
 */
#pragma once
#include <QDate>
#include <QPair>
#include <QString>
#include <QList>
#include "../models/ExportConfig.h"

struct Achievement;
struct Task;

class WordExport {
public:
    enum class ReportPeriod {
        FullYear = 0,
        Q1 = 1,
        Q2 = 2,
        Q3 = 3,
        Q4 = 4,
        FirstHalf = 5,
        SecondHalf = 6
    };

    struct ExportResult {
        bool success = false;
        QString errorMessage;
        QString outputPath;
        int itemCount = 0;
    };

    static QPair<QDate, QDate> periodDateRange(int year, ReportPeriod period);
    static QString periodDisplayName(int year, ReportPeriod period);
    static QString periodFileTag(int year, ReportPeriod period);

    static ExportResult exportAnnualReport(const ExportConfig &config, const QString &outputPath, int year);
    static ExportResult exportReport(const ExportConfig &config, const QString &outputPath,
                                     int year, ReportPeriod period);

private:
    static QString escapeHtml(const QString &text);
    static QString formatAmount(qint64 cents, const QString &unit);
    static QString buildTitlePage(const ExportConfig &config, int year, ReportPeriod period);
    static QString buildKeyWorkSection(const QList<Task> &tasks, const ExportConfig &config, int sectionNo);
    static QString buildSpecialWorkSection(const QList<Task> &tasks, const ExportConfig &config, int sectionNo);
    static QString buildCategoryStatsSection(const QList<Task> &tasks, int sectionNo);
    static QString buildSourceStatsSection(const QList<Task> &tasks, int sectionNo);
    static QString buildAchievementSection(const QList<Achievement> &achievements,
                                           const QList<Task> &tasks,
                                           const ExportConfig &config,
                                           int sectionNo);
    static QString wrapHtmlBody(const QString &bodyContent);
};
