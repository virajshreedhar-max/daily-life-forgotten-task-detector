#ifndef TASK_H
#define TASK_H

#include "util.h"

#define TITLE_LEN 128
#define DESC_LEN  512
#define REC_LEN   320

/* ----------------------------- enumerations ----------------------------- */

typedef enum {
    IMP_LOW = 0,
    IMP_MEDIUM = 1,
    IMP_HIGH = 2,
    IMP_CRITICAL = 3
} Importance;

typedef enum {
    ST_PENDING = 0,
    ST_COMPLETED = 1,
    ST_MISSED = 2,
    ST_RESCHEDULED = 3
} TaskStatus;

typedef enum {
    CAT_PERSONAL = 0,
    CAT_EDUCATION = 1,
    CAT_HEALTH = 2,
    CAT_WORK = 3,
    CAT_HOUSEHOLD = 4,
    CAT_FINANCIAL = 5,
    CAT_OTHER = 6
} Category;

typedef enum {
    REM_NONE = 0,
    REM_1H = 1,
    REM_1D = 2,
    REM_3D = 3,
    REM_1W = 4
} ReminderPref;

typedef enum {
    EV_CREATED = 0,
    EV_COMPLETED = 1,
    EV_MISSED = 2,
    EV_RESCHEDULED = 3,
    EV_EDITED = 4
} HistoryEventType;

typedef enum {
    SORT_PRIORITY = 0,
    SORT_DUE = 1,
    SORT_CREATED = 2,
    SORT_TITLE = 3,
    SORT_IMPORTANCE = 4,
    SORT_MISSED = 5,
    SORT_ID = 6
} SortKey;

/* ------------------------------- records -------------------------------- */

/* One task = one node of the singly linked list. */
typedef struct Task {
    int id;
    char title[TITLE_LEN];
    char description[DESC_LEN];
    int category;              /* Category   */
    char due_date[DATE_LEN];   /* YYYY-MM-DD */
    char due_time[TIME_LEN];   /* HH:MM      */
    int importance;            /* Importance */
    int duration_min;          /* estimated minutes */
    int reminder;              /* ReminderPref */
    int status;                /* TaskStatus */
    int times_missed;
    int times_completed;
    char created_on[DATE_LEN];
    char completed_on[DATE_LEN];
    char last_missed_on[DATE_LEN];
    char last_action_on[DATE_LEN];
    int priority;              /* cached score, recomputed by priority.c */
    struct Task *next;
} Task;

/* History is a dynamically grown array (demonstrates realloc). */
typedef struct {
    int task_id;
    char title[TITLE_LEN];
    int event;                 /* HistoryEventType */
    char date[DATE_LEN];
    char time[TIME_LEN];
    int priority;
} HistoryEvent;

typedef struct {
    HistoryEvent *items;
    int count;
    int cap;
} History;

typedef struct {
    char user_name[64];
    char user_role[64];
    int week_start;            /* 0 = Sunday, 1 = Monday */
    int default_reminder;      /* ReminderPref */
    int urgent_threshold;      /* priority score that counts as urgent */
    int show_completed;        /* include completed tasks in My Tasks list */
} Settings;

/* ------------------------------- functions ------------------------------ */

const char *task_importance_name(int v);
const char *task_status_name(int v);
const char *task_category_name(int v);
const char *task_reminder_name(int v);
const char *task_event_name(int v);

int task_importance_from_name(const char *name, int fallback);
int task_category_from_name(const char *name, int fallback);
int task_reminder_from_name(const char *name, int fallback);
int task_status_from_name(const char *name, int fallback);

Task *task_new(int id);
void task_free(Task *t);
void task_list_free(Task *head);
Task *task_find(Task *head, int id);          /* linear search by id */
Task *task_binary_search(Task *sorted_ids[], int n, int id); /* binary search demo */
void task_append(Task **head, Task *node);
int  task_remove(Task **head, int id);
int  task_count(const Task *head);
int  task_next_id(const Task *head);
Task *task_clone(const Task *src);

/* Merge sort over an array of Task pointers (stable, O(n log n)). */
void task_sort_array(Task **arr, int n, SortKey key, int descending);

/* History helpers. */
int  history_add(History *h, int task_id, const char *title, int event,
                 const char *date, const char *time, int priority);
void history_free(History *h);
int  history_count_event(const History *h, int event);
int  history_count_event_on(const History *h, int event, const char *date);
int  history_count_event_since(const History *h, int event, const char *from_date);

#endif /* TASK_H */
