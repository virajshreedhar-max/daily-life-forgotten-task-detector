#ifndef REPORTS_H
#define REPORTS_H

#include <stddef.h>
#include "task.h"

typedef struct {
    char date[DATE_LEN];
    char label[16];     /* "Mon", "02 Dec", ... */
    int completed;
    int missed;
    int created;
    int rescheduled;
} DayPoint;

typedef struct {
    int total;
    int completed;
    int pending;
    int missed;
    int rescheduled;
    int overdue;
    int high_priority;
    int completion_rate;  /* 0..100 */
    double avg_priority;
    int total_misses;
} ReportSummary;

/* `days` points ending today, oldest first. Caller frees the array. */
DayPoint *reports_series(History *hist, int days, int *count);

/* Same series, but labelled by week for a monthly view (4 buckets of 7 days). */
DayPoint *reports_weekly_series(History *hist, int weeks, int *count);

void reports_summary(Task *head, ReportSummary *out);

/* CSV builders. Returned buffer is malloc'd; caller frees. */
char *reports_csv_tasks(Task *head, size_t *len);
char *reports_csv_history(History *hist, size_t *len);
char *reports_csv_missed(Task *head, size_t *len);

#endif /* REPORTS_H */
