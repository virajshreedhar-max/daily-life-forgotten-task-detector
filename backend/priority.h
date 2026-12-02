#ifndef PRIORITY_H
#define PRIORITY_H

#include "task.h"

/*
 * Priority Score =
 *      Importance weight   x 40%
 *    + Missed frequency    x 30%
 *    + Urgency             x 20%
 *    + Age of the task     x 10%
 *
 * Every component is normalised to 0..100, so the final score is 0..100.
 */
typedef struct {
    int importance;  /* 25 / 50 / 75 / 100 */
    int missed;      /* 0..100              */
    int urgency;     /* 0..100              */
    int age;         /* 0..100              */
    int score;       /* weighted total      */
} PriorityParts;

int priority_importance_weight(int importance);
int priority_missed_weight(int times_missed);
int priority_urgency_weight(const char *due_date, const char *due_time, int status);
int priority_age_weight(const char *created_on, int status);

PriorityParts priority_compute(const Task *t);
int priority_score(const Task *t);
const char *priority_class(int score);     /* "Low" ... "Critical" */
int priority_class_id(int score);          /* 0..3                 */
void priority_recalculate(Task *head);

int priority_days_left(const Task *t);     /* due date - today     */

#endif /* PRIORITY_H */
