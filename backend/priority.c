#include "priority.h"

#include <stdlib.h>

/*
 * Importance is a straight lookup: Low 25, Medium 50, High 75, Critical 100.
 */
int priority_importance_weight(int importance)
{
    switch (importance) {
        case IMP_LOW: return 25;
        case IMP_MEDIUM: return 50;
        case IMP_HIGH: return 75;
        case IMP_CRITICAL: return 100;
        default: return 50;
    }
}

/*
 * Missed frequency grows in steps so that one slip has a modest effect while
 * chronic forgetting dominates:
 *   0 misses -> 0, 1 -> 40, 2 -> 60, 3 -> 75, 4 -> 85, 5+ -> 95..100
 * Formula: 100 - 60 / (misses + 0.5)  (capped at 100)
 */
int priority_missed_weight(int times_missed)
{
    if (times_missed <= 0) return 0;
    if (times_missed > 20) times_missed = 20;
    double w = 100.0 - 60.0 / ((double)times_missed + 0.5);
    int v = (int)(w + 0.5);
    if (v > 100) v = 100;
    if (v < 0) v = 0;
    return v;
}

/*
 * Urgency depends on how many days are left before the due date.
 *   overdue        -> 100 (already late, maximum pressure)
 *   due today      -> 96
 *   1..7 days      -> 96 - 8*days  (88 ... 40)
 *   8..30 days     -> 36 - (days-8) (36 ... 14)
 *   31+ days       -> 12
 * Completed tasks need no urgency.
 */
int priority_urgency_weight(const char *due_date, const char *due_time, int status)
{
    (void)due_time;
    if (status == ST_COMPLETED) return 0;
    char today[DATE_LEN];
    date_today(today);
    int days = date_diff(today, due_date);
    if (days < 0) return 100;
    if (days == 0) return 96;
    if (days <= 7) return 96 - 8 * days;
    if (days <= 30) return 36 - (days - 8);
    return 12;
}

/*
 * Age weight: how long a task has stayed unresolved. Ten points per day of
 * age while pending, saturating after ten days. Completed tasks contribute 0
 * because they are no longer a burden.
 */
int priority_age_weight(const char *created_on, int status)
{
    if (status == ST_COMPLETED) return 0;
    char today[DATE_LEN];
    date_today(today);
    int days = date_diff(created_on, today);
    if (days < 0) days = 0;
    if (days >= 10) return 100;
    return days * 10;
}

PriorityParts priority_compute(const Task *t)
{
    PriorityParts p;
    if (!t) {
        p.importance = p.missed = p.urgency = p.age = p.score = 0;
        return p;
    }
    p.importance = priority_importance_weight(t->importance);
    p.missed = priority_missed_weight(t->times_missed);
    p.urgency = priority_urgency_weight(t->due_date, t->due_time, t->status);
    p.age = priority_age_weight(t->created_on, t->status);

    /* Weighted sum: 40% + 30% + 20% + 10% = 100% */
    double score = 0.40 * p.importance + 0.30 * p.missed +
                   0.20 * p.urgency + 0.10 * p.age;
    int s = (int)(score + 0.5);
    if (s > 100) s = 100;
    if (s < 0) s = 0;
    p.score = s;
    return p;
}

int priority_score(const Task *t)
{
    return priority_compute(t).score;
}

const char *priority_class(int score)
{
    if (score >= 80) return "Critical";
    if (score >= 60) return "High";
    if (score >= 40) return "Medium";
    return "Low";
}

int priority_class_id(int score)
{
    if (score >= 80) return 3;
    if (score >= 60) return 2;
    if (score >= 40) return 1;
    return 0;
}

void priority_recalculate(Task *head)
{
    for (Task *t = head; t; t = t->next)
        t->priority = priority_score(t);
}

int priority_days_left(const Task *t)
{
    if (!t) return 0;
    char today[DATE_LEN];
    date_today(today);
    return date_diff(today, t->due_date);
}
