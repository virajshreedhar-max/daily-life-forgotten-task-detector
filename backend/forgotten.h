#ifndef FORGOTTEN_H
#define FORGOTTEN_H

#include "task.h"

#define MAX_CATEGORIES 7

typedef struct {
    Task *task;
    char recommendation[REC_LEN];
} ForgottenItem;

typedef struct {
    int category;
    int missed_total;    /* sum of times_missed           */
    int task_count;      /* tasks in this category        */
    int repeated_tasks;  /* tasks missed 2+ times         */
    int pending;         /* still pending right now       */
} CategoryStats;

typedef struct {
    char label[24];
    int missed;
} TrendPoint;

/* Collects tasks missed at least `min_misses` times, ordered by missed count
 * (desc) and then priority (desc). Returns how many were written. */
int forgotten_collect(Task *head, ForgottenItem *out, int max, int min_misses);

void forgotten_category_stats(Task *head, CategoryStats out[MAX_CATEGORIES]);

/* Rule-based advice for a single task. Returns 1 if advice was produced. */
int forgotten_recommendation_for(const Task *t, char *out, size_t outsz);

/* Whole-database recommendations. Returns the number of rules that fired. */
int forgotten_insights(Task *head, History *hist, char out[][REC_LEN], int max);

/* Missed tasks per week for the last `weeks` weeks (oldest first). */
void forgotten_trend(History *hist, TrendPoint *out, int weeks);

/* Category with the most missed occurrences, or NULL when no misses exist. */
const CategoryStats *forgotten_worst_category(const CategoryStats *stats);

#endif /* FORGOTTEN_H */
