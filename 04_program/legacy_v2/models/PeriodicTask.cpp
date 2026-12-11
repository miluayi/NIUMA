/**
 * @file PeriodicTask.cpp
 * @brief PeriodicTask 结构体方法实现：周期提醒日期计算
 */
#include "PeriodicTask.h"

#include <QDate>
#include <QtGlobal>

QDate PeriodicTask::calcNextReminderDate() const
{
    const QDate today = QDate::currentDate();
    const int step = qMax(1, periodValue);

    // 首次创建（lastRemindedDate 无效）：
    // - 指定了执行日 (targetDay > 0) 时，推算当前或下一个即将到来的目标日，避免一创建就误报今日到期
    // - 未指定执行日 (targetDay == 0) 时，返回今天（即立即可触发）
    if (!lastRemindedDate.isValid()) {
        if (periodType == QStringLiteral("weekly") && targetDay >= 1 && targetDay <= 7) {
            const int daysUntil = (targetDay - today.dayOfWeek() + 7) % 7;
            return today.addDays(daysUntil);
        }
        if (periodType == QStringLiteral("monthly") && targetDay >= 1 && targetDay <= 31) {
            const int thisDay = qMin(targetDay, today.daysInMonth());
            const QDate thisMonthDate(today.year(), today.month(), thisDay);
            if (thisMonthDate >= today) {
                return thisMonthDate;
            }
            const QDate nextMonth = today.addMonths(1);
            return QDate(nextMonth.year(), nextMonth.month(), qMin(targetDay, nextMonth.daysInMonth()));
        }
        if (periodType == QStringLiteral("yearly") && targetDay > 0) {
            const int month = targetDay / 100;
            const int day = targetDay % 100;
            if (month >= 1 && month <= 12 && day >= 1 && day <= 31) {
                const QDate thisYearBase(today.year(), month, 1);
                const QDate thisYearDate(today.year(), month, qMin(day, thisYearBase.daysInMonth()));
                if (thisYearDate >= today) {
                    return thisYearDate;
                }
                const QDate nextYearBase(today.year() + 1, month, 1);
                return QDate(today.year() + 1, month, qMin(day, nextYearBase.daysInMonth()));
            }
        }
        return today;
    }

    if (periodType == QStringLiteral("daily")) {
        return lastRemindedDate.addDays(step);
    }

    if (periodType == QStringLiteral("weekly")) {
        if (targetDay >= 1 && targetDay <= 7) {
            int daysUntilTarget = (targetDay - lastRemindedDate.dayOfWeek() + 7) % 7;
            if (daysUntilTarget == 0) {
                daysUntilTarget = 7;
            }
            return lastRemindedDate.addDays(daysUntilTarget + (step - 1) * 7);
        }
        return lastRemindedDate.addDays(step * 7);
    }

    if (periodType == QStringLiteral("monthly")) {
        const QDate baseDate = lastRemindedDate.addMonths(step);
        if (targetDay >= 1 && targetDay <= 31) {
            const int day = qMin(targetDay, baseDate.daysInMonth());
            return QDate(baseDate.year(), baseDate.month(), day);
        }
        return baseDate;
    }

    if (periodType == QStringLiteral("yearly")) {
        if (targetDay > 0) {
            const int month = targetDay / 100;
            int day = targetDay % 100;
            if (month >= 1 && month <= 12 && day >= 1 && day <= 31) {
                const QDate baseDate = lastRemindedDate.addYears(step);
                const QDate temp(baseDate.year(), month, 1);
                day = qMin(day, temp.daysInMonth());
                return QDate(baseDate.year(), month, day);
            }
        }
        return lastRemindedDate.addYears(step);
    }

    return today;
}
