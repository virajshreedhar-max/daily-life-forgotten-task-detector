#define _POSIX_C_SOURCE 200809L

#include "reports.h"
#include "forgotten.h"
#include "priority.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Quote a CSV field when it contains a separator, quote or newline. */
static void csv_field(FILE *f, const char *s)
{
    int quote = 0;
    for (const char *p = s; *p; p++) {
        if (*p == ',' || *p == '"' || *p == '\n' || *p == '\r') { quote = 1; break; }
    }
    if (!quote) { fputs(s, f); return; }
    fputc('"', f);
    for (const char *p = s; *p; p++) {
        if (*p == '"') fputc('"', f);
        fputc(*p, f);
    }
    fputc('"', f);
}

DayPoint *reports_series(History *hist, int days, int *count)
{
    if (!count || days <= 0) return NULL;
    DayPoint *pts = (DayPoint *)calloc((size_t)days, sizeof(DayPoint));
    if (!pts) { *count = 0; return NULL; }
    char today[DATE_LEN];
    date_today(today);
    for (int i = 0; i < days; i++) {
        DayPoint *p = &pts[i];
        date_add_days(today, i - (days - 1), p->date);
        int dow = date_day_of_week(p->date);
        util_copy(p->label, sizeof p->label, date_day_short(dow));
    }
    for (int i = 0; hist && i < hist->count; i++) {
        const HistoryEvent *e = &hist->items[i];
        for (int d = 0; d < days; d++) {
            if (strcmp(pts[d].date, e->date) != 0) continue;
            switch (e->event) {
                case EV_COMPLETED: pts[d].completed++; break;
                case EV_MISSED: pts[d].missed++; break;
                case EV_CREATED: pts[d].created++; break;
                case EV_RESCHEDULED: pts[d].rescheduled++; break;
                default: break;
            }
            break;
        }
    }
    *count = days;
    return pts;
}

DayPoint *reports_weekly_series(History *hist, int weeks, int *count)
{
    if (!count || weeks <= 0) return NULL;
    DayPoint *pts = (DayPoint *)calloc((size_t)weeks, sizeof(DayPoint));
    if (!pts) { *count = 0; return NULL; }
    char today[DATE_LEN];
    date_today(today);
    for (int i = 0; i < weeks; i++) {
        int offset = -7 * (weeks - i) + 1;
        DayPoint *p = &pts[i];
        date_add_days(today, offset, p->date);
        int day = (p->date[8] - '0') * 10 + (p->date[9] - '0');
        int mon = (p->date[5] - '0') * 10 + (p->date[6] - '0');
        snprintf(p->label, sizeof p->label, "%02d %s", day, date_month_name(mon));
    }
    for (int i = 0; hist && i < hist->count; i++) {
        const HistoryEvent *e = &hist->items[i];
        for (int w = 0; w < weeks; w++) {
            char from[DATE_LEN], to[DATE_LEN];
            date_add_days(pts[w].date, 0, from);
            date_add_days(pts[w].date, 6, to);
            if (strcmp(e->date, from) < 0 || strcmp(e->date, to) > 0) continue;
            switch (e->event) {
                case EV_COMPLETED: pts[w].completed++; break;
                case EV_MISSED: pts[w].missed++; break;
                case EV_CREATED: pts[w].created++; break;
                case EV_RESCHEDULED: pts[w].rescheduled++; break;
                default: break;
            }
            break;
        }
    }
    *count = weeks;
    return pts;
}

void reports_summary(Task *head, ReportSummary *out)
{
    if (!out) return;
    memset(out, 0, sizeof *out);
    long sum_priority = 0;
    for (Task *t = head; t; t = t->next) {
        out->total++;
        sum_priority += t->priority;
        out->total_misses += t->times_missed;
        switch (t->status) {
            case ST_COMPLETED: out->completed++; break;
            case ST_MISSED: out->missed++; break;
            case ST_RESCHEDULED: out->rescheduled++; break;
            default: out->pending++; break;
        }
        if (t->status != ST_COMPLETED && priority_days_left(t) < 0) out->overdue++;
        if (t->priority >= 60) out->high_priority++;
    }
    out->completion_rate = out->total > 0 ? (out->completed * 100) / out->total : 0;
    out->avg_priority = out->total > 0 ? (double)sum_priority / out->total : 0.0;
}

char *reports_csv_tasks(Task *head, size_t *len)
{
    char *buf = NULL;
    size_t sz = 0;
    FILE *f = open_memstream(&buf, &sz);
    if (!f) return NULL;
    fputs("ID,Title,Category,Importance,Status,Due Date,Due Time,Duration (min),"
          "Times Missed,Times Completed,Priority,Priority Class,Created,Last Action,Reminder\n", f);
    for (Task *t = head; t; t = t->next) {
        fprintf(f, "%d,", t->id);
        csv_field(f, t->title);
        fputc(',', f);
        csv_field(f, task_category_name(t->category));
        fputc(',', f);
        csv_field(f, task_importance_name(t->importance));
        fputc(',', f);
        csv_field(f, task_status_name(t->status));
        fputc(',', f);
        fputs(t->due_date, f);
        fputc(',', f);
        fputs(t->due_time, f);
        fprintf(f, ",%d,%d,%d,%d,", t->duration_min, t->times_missed, t->times_completed, t->priority);
        csv_field(f, priority_class(t->priority));
        fputc(',', f);
        fputs(t->created_on, f);
        fputc(',', f);
        fputs(t->last_action_on[0] ? t->last_action_on : "-", f);
        fputc(',', f);
        csv_field(f, task_reminder_name(t->reminder));
        fputc('\n', f);
    }
    fclose(f);
    if (len) *len = sz;
    return buf;
}

char *reports_csv_history(History *hist, size_t *len)
{
    char *buf = NULL;
    size_t sz = 0;
    FILE *f = open_memstream(&buf, &sz);
    if (!f) return NULL;
    fputs("Task ID,Task Title,Event,Date,Time,Priority At Event\n", f);
    for (int i = 0; hist && i < hist->count; i++) {
        const HistoryEvent *e = &hist->items[i];
        fprintf(f, "%d,", e->task_id);
        csv_field(f, e->title);
        fputc(',', f);
        csv_field(f, task_event_name(e->event));
        fprintf(f, ",%s,%s,%d\n", e->date, e->time, e->priority);
    }
    fclose(f);
    if (len) *len = sz;
    return buf;
}

char *reports_csv_missed(Task *head, size_t *len)
{
    char *buf = NULL;
    size_t sz = 0;
    FILE *f = open_memstream(&buf, &sz);
    if (!f) return NULL;
    fputs("Task,Category,Importance,Times Missed,Last Missed,Priority,Recommended Action\n", f);
    for (Task *t = head; t; t = t->next) {
        if (t->times_missed <= 0) continue;
        csv_field(f, t->title);
        fputc(',', f);
        csv_field(f, task_category_name(t->category));
        fputc(',', f);
        csv_field(f, task_importance_name(t->importance));
        fprintf(f, ",%d,%s,%d,", t->times_missed,
                t->last_missed_on[0] ? t->last_missed_on : "-", t->priority);
        char rec[REC_LEN];
        if (!forgotten_recommendation_for(t, rec, sizeof rec))
            util_copy(rec, sizeof rec, "Repeat miss recorded.");
        csv_field(f, rec);
        fputc('\n', f);
    }
    fclose(f);
    if (len) *len = sz;
    return buf;
}
