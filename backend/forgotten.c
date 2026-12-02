#include "forgotten.h"
#include "priority.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * ------------------------------------------------------------------
 * Forgotten-task analysis engine
 * ------------------------------------------------------------------
 * Every time a user marks a task as missed the counter on the record is
 * incremented and a MISSED event is appended to history.dat.  The functions
 * below read those two sources to answer three questions:
 *
 *   1. Which individual tasks are forgotten repeatedly?   forgot_enough()
 *   2. Which categories absorb the most forgetfulness?    category_stats()
 *   3. What should the user do next?                      recommendations()
 * ------------------------------------------------------------------
 */

int forgotten_recommendation_for(const Task *t, char *out, size_t outsz)
{
    if (!t || !out || outsz == 0) return 0;
    out[0] = '\0';
    const char *cat = task_category_name(t->category);

    if (t->times_missed >= 4) {
        snprintf(out, outsz,
                 "Missed %d times. Break this into a smaller step and set a reminder two days before the due date.",
                 t->times_missed);
        return 1;
    }
    if (t->times_missed == 3) {
        snprintf(out, outsz,
                 "You have missed this task three times. Consider scheduling an earlier reminder or moving it to a quieter day.");
        return 1;
    }
    if (t->times_missed == 2) {
        snprintf(out, outsz,
                 "This %s task has slipped twice. Try pairing it with an existing daily routine.",
                 cat);
        return 1;
    }
    if (t->times_missed == 1) {
        if (t->importance >= IMP_HIGH) {
            snprintf(out, outsz,
                     "One miss on a %s-priority task. Confirm the reminder is set before the due time.",
                     task_importance_name(t->importance));
            return 1;
        }
        snprintf(out, outsz, "Missed once. A reminder one day before would keep this on track.");
        return 1;
    }
    if (t->status == ST_PENDING && priority_days_left(t) < 0) {
        snprintf(out, outsz, "Overdue and not yet completed. Reschedule it to a realistic date today.");
        return 1;
    }
    if (t->status == ST_PENDING && t->importance >= IMP_HIGH && priority_days_left(t) <= 2) {
        snprintf(out, outsz, "High importance and due within two days. Reserve time for it now.");
        return 1;
    }
    util_copy(out, outsz, "On track. Keep the current reminder setting.");
    return 0;
}

/*
 * Insertion into a fixed-size array ordered by (times_missed, priority) so the
 * most-forgotten task is always at index 0.  Simple and allocation free.
 */
static void insert_item(ForgottenItem *out, int *count, int max, ForgottenItem item)
{
    int pos = *count;
    for (int i = 0; i < *count; i++) {
        if (item.task->times_missed > out[i].task->times_missed ||
            (item.task->times_missed == out[i].task->times_missed &&
             item.task->priority > out[i].task->priority)) {
            pos = i;
            break;
        }
    }
    if (pos >= max) return;
    int last = (*count < max) ? *count : max - 1;
    for (int i = last; i > pos; i--) out[i] = out[i - 1];
    out[pos] = item;
    if (*count < max) (*count)++;
}

int forgotten_collect(Task *head, ForgottenItem *out, int max, int min_misses)
{
    int count = 0;
    if (!out || max <= 0) return 0;
    for (Task *t = head; t; t = t->next) {
        if (t->times_missed < min_misses) continue;
        ForgottenItem item;
        memset(&item, 0, sizeof item);
        item.task = t;
        forgotten_recommendation_for(t, item.recommendation, sizeof item.recommendation);
        insert_item(out, &count, max, item);
    }
    return count;
}

void forgotten_category_stats(Task *head, CategoryStats out[MAX_CATEGORIES])
{
    if (!out) return;
    for (int i = 0; i < MAX_CATEGORIES; i++) {
        memset(&out[i], 0, sizeof(CategoryStats));
        out[i].category = i;
    }
    for (Task *t = head; t; t = t->next) {
        int c = t->category;
        if (c < 0 || c >= MAX_CATEGORIES) c = CAT_OTHER;
        out[c].task_count++;
        out[c].missed_total += t->times_missed;
        if (t->times_missed >= 2) out[c].repeated_tasks++;
        if (t->status == ST_PENDING || t->status == ST_RESCHEDULED) out[c].pending++;
    }
}

const CategoryStats *forgotten_worst_category(const CategoryStats *stats)
{
    const CategoryStats *best = NULL;
    for (int i = 0; i < MAX_CATEGORIES; i++) {
        if (stats[i].missed_total <= 0) continue;
        if (!best || stats[i].missed_total > best->missed_total)
            best = &stats[i];
    }
    return best;
}

void forgotten_trend(History *hist, TrendPoint *out, int weeks)
{
    if (!out || weeks <= 0) return;
    char today[DATE_LEN];
    date_today(today);
    for (int w = 0; w < weeks; w++) {
        /* week 0 = current week (last 7 days), counting backwards */
        int start_offset = -7 * (w + 1) + 1;
        char from[DATE_LEN], to[DATE_LEN];
        date_add_days(today, start_offset, from);
        date_add_days(today, start_offset + 6, to);
        int missed = 0;
        for (int i = 0; hist && i < hist->count; i++) {
            if (hist->items[i].event != EV_MISSED) continue;
            if (strcmp(hist->items[i].date, from) >= 0 && strcmp(hist->items[i].date, to) <= 0)
                missed++;
        }
        /* filled from oldest to newest below */
        out[weeks - 1 - w].missed = missed;
        snprintf(out[weeks - 1 - w].label, sizeof out[0].label, "%s %d",
                 w == 0 ? "This week" : "Week of", 0);
    }
    /* Friendly labels: date range start for each bucket. */
    for (int i = 0; i < weeks; i++) {
        int offset = -7 * (weeks - i);
        char start[DATE_LEN];
        date_add_days(today, offset + 1, start);
        snprintf(out[i].label, sizeof out[0].label, "%02d %s",
                 (start[8] - '0') * 10 + (start[9] - '0'),
                 date_month_name((start[5] - '0') * 10 + (start[6] - '0')));
    }
}

int forgotten_insights(Task *head, History *hist, char out[][REC_LEN], int max)
{
    int n = 0;
    if (!out || max <= 0) return 0;

    CategoryStats stats[MAX_CATEGORIES];
    forgotten_category_stats(head, stats);
    const CategoryStats *worst = forgotten_worst_category(stats);

    /* Rule 1: repeated misses on a single task. */
    ForgottenItem items[8];
    int items_n = forgotten_collect(head, items, 8, 3);
    if (items_n > 0) {
        snprintf(out[n++], REC_LEN,
                 "\"%s\" has been missed %d times. It is the most repeated miss in your list.",
                 items[0].task->title, items[0].task->times_missed);
    }

    /* Rule 2: worst category. */
    if (worst && n < max) {
        snprintf(out[n++], REC_LEN,
                 "Your %s tasks have the highest missed frequency (%d misses across %d tasks).",
                 task_category_name(worst->category), worst->missed_total, worst->task_count);
    }

    /* Rule 3: overdue load. */
    int overdue = 0, critical = 0;
    for (Task *t = head; t; t = t->next) {
        if (t->status == ST_COMPLETED) continue;
        if (priority_days_left(t) < 0) overdue++;
        if (t->priority >= 80) critical++;
    }
    if (overdue > 0 && n < max) {
        Task *best = NULL;
        for (Task *t = head; t; t = t->next) {
            if (t->status == ST_COMPLETED) continue;
            if (priority_days_left(t) >= 0) continue;
            if (!best || t->priority > best->priority) best = t;
        }
        if (best)
            snprintf(out[n++], REC_LEN,
                     "You have %d overdue %s. Complete the most important one first: \"%s\".",
                     overdue, overdue == 1 ? "task" : "tasks", best->title);
        else
            snprintf(out[n++], REC_LEN,
                     "You have %d overdue %s. Reschedule the oldest ones to realistic dates.",
                     overdue, overdue == 1 ? "task" : "tasks");
    }
    if (critical > 0 && n < max)
        snprintf(out[n++], REC_LEN,
                 "%d %s currently score in the Critical band (80-100). Triage those before adding new work.",
                 critical, critical == 1 ? "task" : "tasks");

    /* Rule 4: positivity when this week is quieter than last week. */
    if (hist && n < max) {
        char today[DATE_LEN];
        date_today(today);
        char from_this[DATE_LEN], from_last[DATE_LEN], to_last[DATE_LEN];
        date_add_days(today, -6, from_this);
        date_add_days(today, -13, from_last);
        date_add_days(today, -7, to_last);
        int this_week = 0, last_week = 0;
        for (int i = 0; i < hist->count; i++) {
            const HistoryEvent *e = &hist->items[i];
            if (e->event != EV_MISSED) continue;
            if (strcmp(e->date, from_this) >= 0) this_week++;
            else if (strcmp(e->date, from_last) >= 0 && strcmp(e->date, to_last) <= 0) last_week++;
        }
        if (this_week < last_week && last_week > 0)
            snprintf(out[n++], REC_LEN,
                     "Your missed-task count fell from %d to %d compared with last week. Keep the same routine.",
                     last_week, this_week);
        else if (this_week > last_week && this_week > 0 && n < max)
            snprintf(out[n++], REC_LEN,
                     "Missed tasks rose from %d to %d this week. Review the forgotten patterns list before planning tomorrow.",
                     last_week, this_week);
    }

    /* Rule 5: category that is completely clean, as reinforcement. */
    if (n < max) {
        for (int i = 0; i < MAX_CATEGORIES; i++) {
            if (stats[i].task_count > 0 && stats[i].missed_total == 0) {
                snprintf(out[n++], REC_LEN,
                         "No misses recorded for %s tasks. This category is under control.",
                         task_category_name(i));
                break;
            }
        }
    }

    if (n == 0 && max > 0)
        util_copy(out[n++], REC_LEN, "No missed tasks recorded yet. Add tasks and mark genuine misses to build a pattern.");

    return n;
}
