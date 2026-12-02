#include "task.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Enum <-> text mappings used by the API and the reports              */
/* ------------------------------------------------------------------ */

const char *task_importance_name(int v)
{
    switch (v) {
        case IMP_LOW: return "Low";
        case IMP_MEDIUM: return "Medium";
        case IMP_HIGH: return "High";
        case IMP_CRITICAL: return "Critical";
        default: return "Medium";
    }
}

const char *task_status_name(int v)
{
    switch (v) {
        case ST_PENDING: return "Pending";
        case ST_COMPLETED: return "Completed";
        case ST_MISSED: return "Missed";
        case ST_RESCHEDULED: return "Rescheduled";
        default: return "Pending";
    }
}

const char *task_category_name(int v)
{
    switch (v) {
        case CAT_PERSONAL: return "Personal";
        case CAT_EDUCATION: return "Education";
        case CAT_HEALTH: return "Health";
        case CAT_WORK: return "Work";
        case CAT_HOUSEHOLD: return "Household";
        case CAT_FINANCIAL: return "Financial";
        case CAT_OTHER: return "Other";
        default: return "Other";
    }
}

const char *task_reminder_name(int v)
{
    switch (v) {
        case REM_NONE: return "No reminder";
        case REM_1H: return "1 hour before";
        case REM_1D: return "1 day before";
        case REM_3D: return "3 days before";
        case REM_1W: return "1 week before";
        default: return "No reminder";
    }
}

const char *task_event_name(int v)
{
    switch (v) {
        case EV_CREATED: return "Created";
        case EV_COMPLETED: return "Completed";
        case EV_MISSED: return "Missed";
        case EV_RESCHEDULED: return "Rescheduled";
        case EV_EDITED: return "Edited";
        default: return "Event";
    }
}

int task_importance_from_name(const char *name, int fallback)
{
    if (util_ieq(name, "Low")) return IMP_LOW;
    if (util_ieq(name, "Medium")) return IMP_MEDIUM;
    if (util_ieq(name, "High")) return IMP_HIGH;
    if (util_ieq(name, "Critical")) return IMP_CRITICAL;
    return fallback;
}

int task_category_from_name(const char *name, int fallback)
{
    if (util_ieq(name, "Personal")) return CAT_PERSONAL;
    if (util_ieq(name, "Education")) return CAT_EDUCATION;
    if (util_ieq(name, "Health")) return CAT_HEALTH;
    if (util_ieq(name, "Work")) return CAT_WORK;
    if (util_ieq(name, "Household")) return CAT_HOUSEHOLD;
    if (util_ieq(name, "Financial")) return CAT_FINANCIAL;
    if (util_ieq(name, "Other")) return CAT_OTHER;
    return fallback;
}

int task_reminder_from_name(const char *name, int fallback)
{
    if (util_ieq(name, "None")) return REM_NONE;
    if (util_ieq(name, "1 hour before")) return REM_1H;
    if (util_ieq(name, "1 day before")) return REM_1D;
    if (util_ieq(name, "3 days before")) return REM_3D;
    if (util_ieq(name, "1 week before")) return REM_1W;
    return fallback;
}

int task_status_from_name(const char *name, int fallback)
{
    if (util_ieq(name, "Pending")) return ST_PENDING;
    if (util_ieq(name, "Completed")) return ST_COMPLETED;
    if (util_ieq(name, "Missed")) return ST_MISSED;
    if (util_ieq(name, "Rescheduled")) return ST_RESCHEDULED;
    return fallback;
}

/* ------------------------------------------------------------------ */
/* Linked list primitives                                             */
/* ------------------------------------------------------------------ */

Task *task_new(int id)
{
    Task *t = (Task *)calloc(1, sizeof(Task));
    if (!t) return NULL;       /* caller must check: memory failure */
    t->id = id;
    t->category = CAT_PERSONAL;
    t->importance = IMP_MEDIUM;
    t->reminder = REM_1D;
    t->status = ST_PENDING;
    t->duration_min = 15;
    date_today(t->created_on);
    util_copy(t->due_date, DATE_LEN, t->created_on);
    util_copy(t->due_time, TIME_LEN, "18:00");
    t->next = NULL;
    return t;
}

void task_free(Task *t)
{
    free(t);
}

void task_list_free(Task *head)
{
    while (head) {
        Task *next = head->next;
        free(head);
        head = next;
    }
}

Task *task_find(Task *head, int id)
{
    for (Task *t = head; t; t = t->next)
        if (t->id == id) return t;
    return NULL;
}

/* Binary search over an array of pointers sorted ascending by id. */
Task *task_binary_search(Task *sorted_ids[], int n, int id)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        if (sorted_ids[mid]->id == id) return sorted_ids[mid];
        if (sorted_ids[mid]->id < id) lo = mid + 1;
        else hi = mid - 1;
    }
    return NULL;
}

void task_append(Task **head, Task *node)
{
    if (!head || !node) return;
    node->next = NULL;
    if (!*head) { *head = node; return; }
    Task *p = *head;
    while (p->next) p = p->next;
    p->next = node;
}

int task_remove(Task **head, int id)
{
    if (!head) return 0;
    Task *prev = NULL, *cur = *head;
    while (cur) {
        if (cur->id == id) {
            if (prev) prev->next = cur->next;
            else *head = cur->next;
            free(cur);
            return 1;
        }
        prev = cur;
        cur = cur->next;
    }
    return 0;
}

int task_count(const Task *head)
{
    int n = 0;
    for (const Task *t = head; t; t = t->next) n++;
    return n;
}

int task_next_id(const Task *head)
{
    int max = 0;
    for (const Task *t = head; t; t = t->next)
        if (t->id > max) max = t->id;
    return max + 1;
}

Task *task_clone(const Task *src)
{
    if (!src) return NULL;
    Task *t = (Task *)malloc(sizeof(Task));
    if (!t) return NULL;
    memcpy(t, src, sizeof(Task));
    t->next = NULL;
    return t;
}

/* ------------------------------------------------------------------ */
/* Merge sort (stable) over an array of pointers.                      */
/*   Priority  : score desc, then due date asc, then id asc            */
/*   Due date  : earliest first (time breaks ties)                     */
/*   Title     : alphabetical (case-insensitive)                       */
/* ------------------------------------------------------------------ */

static int cmp_due(const Task *a, const Task *b)
{
    long da = date_to_days(a->due_date);
    long db = date_to_days(b->due_date);
    if (da != db) return da < db ? -1 : 1;
    int ta = time_to_minutes(a->due_time);
    int tb = time_to_minutes(b->due_time);
    if (ta != tb) return ta < tb ? -1 : 1;
    return a->id - b->id;
}

static int compare(const Task *a, const Task *b, SortKey key)
{
    switch (key) {
        case SORT_PRIORITY: {
            /* natural ascending order; the caller's `desc` flag reverses it */
            if (a->priority != b->priority) return a->priority < b->priority ? -1 : 1;
            return cmp_due(a, b);
        }
        case SORT_DUE: return cmp_due(a, b);
        case SORT_CREATED: {
            int c = date_diff(a->created_on, b->created_on);
            if (c) return c;
            return cmp_due(a, b);
        }
        case SORT_TITLE: {
            char la[TITLE_LEN], lb[TITLE_LEN];
            util_lower(la, sizeof la, a->title);
            util_lower(lb, sizeof lb, b->title);
            int c = strcmp(la, lb);
            return c ? c : a->id - b->id;
        }
        case SORT_IMPORTANCE:
            if (a->importance != b->importance) return a->importance < b->importance ? -1 : 1;
            return cmp_due(a, b);
        case SORT_MISSED:
            if (a->times_missed != b->times_missed) return a->times_missed < b->times_missed ? -1 : 1;
            return cmp_due(a, b);
        case SORT_ID:
        default: return a->id - b->id;
    }
}

static void merge_run(Task **arr, Task **tmp, int lo, int mid, int hi, SortKey key, int desc)
{
    int i = lo, j = mid + 1, k = lo;
    while (i <= mid && j <= hi) {
        int c = compare(arr[i], arr[j], key);
        if (desc) c = -c;
        if (c <= 0) tmp[k++] = arr[i++];
        else tmp[k++] = arr[j++];
    }
    while (i <= mid) tmp[k++] = arr[i++];
    while (j <= hi) tmp[k++] = arr[j++];
    for (int x = lo; x <= hi; x++) arr[x] = tmp[x];
}

static void merge_sort(Task **arr, Task **tmp, int lo, int hi, SortKey key, int desc)
{
    if (lo >= hi) return;
    int mid = lo + (hi - lo) / 2;
    merge_sort(arr, tmp, lo, mid, key, desc);
    merge_sort(arr, tmp, mid + 1, hi, key, desc);
    merge_run(arr, tmp, lo, mid, hi, key, desc);
}

void task_sort_array(Task **arr, int n, SortKey key, int descending)
{
    if (!arr || n < 2) return;
    Task **tmp = (Task **)malloc((size_t)n * sizeof(Task *));
    if (!tmp) return; /* sorting is best-effort if memory is exhausted */
    int desc = descending;
    /* Priority and missed-count default to descending; the callers pass the flag. */
    merge_sort(arr, tmp, 0, n - 1, key, desc);
    free(tmp);
}

/* ------------------------------------------------------------------ */
/* History                                                            */
/* ------------------------------------------------------------------ */

int history_add(History *h, int task_id, const char *title, int event,
                const char *date, const char *time, int priority)
{
    if (!h) return 0;
    if (h->count == h->cap) {
        int cap = h->cap ? h->cap * 2 : 32;
        HistoryEvent *items = (HistoryEvent *)realloc(h->items, (size_t)cap * sizeof(HistoryEvent));
        if (!items) return 0;  /* allocation failure: keep old buffer */
        h->items = items;
        h->cap = cap;
    }
    HistoryEvent *e = &h->items[h->count++];
    memset(e, 0, sizeof *e);
    e->task_id = task_id;
    util_copy(e->title, TITLE_LEN, title ? title : "");
    e->event = event;
    util_copy(e->date, DATE_LEN, date && date[0] ? date : "1970-01-01");
    util_copy(e->time, TIME_LEN, time && time[0] ? time : "00:00");
    e->priority = priority;
    return 1;
}

void history_free(History *h)
{
    if (!h) return;
    free(h->items);
    h->items = NULL;
    h->count = h->cap = 0;
}

int history_count_event(const History *h, int event)
{
    int n = 0;
    if (!h) return 0;
    for (int i = 0; i < h->count; i++)
        if (h->items[i].event == event) n++;
    return n;
}

int history_count_event_on(const History *h, int event, const char *date)
{
    int n = 0;
    if (!h || !date) return 0;
    for (int i = 0; i < h->count; i++)
        if (h->items[i].event == event && strcmp(h->items[i].date, date) == 0) n++;
    return n;
}

int history_count_event_since(const History *h, int event, const char *from_date)
{
    int n = 0;
    if (!h || !from_date) return 0;
    for (int i = 0; i < h->count; i++)
        if (h->items[i].event == event && strcmp(h->items[i].date, from_date) >= 0) n++;
    return n;
}
