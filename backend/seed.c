#include "seed.h"
#include "priority.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Sample dataset for demonstration and viva.                         */
/* ------------------------------------------------------------------ */

typedef struct {
    const char *title;
    const char *description;
    int category;
    int importance;
    int due_offset;      /* days from today, negative = past   */
    const char *due_time;
    int duration;
    int reminder;
    int status;
    int times_missed;
    int created_offset;  /* days before today the task appeared */
} SeedTask;

static const SeedTask SEED[] = {
    {"Pay electricity bill", "Settle the BESCOM bill before the late fee applies.",
     CAT_FINANCIAL, IMP_HIGH, -1, "18:00", 15, REM_3D, ST_MISSED, 4, 21},
    {"Pay hostel mess bill", "Monthly mess charges to be paid at the accounts office.",
     CAT_FINANCIAL, IMP_HIGH, -3, "17:00", 20, REM_3D, ST_MISSED, 3, 30},
    {"Pay WiFi bill", "Renew the broadband plan before the connection is suspended.",
     CAT_FINANCIAL, IMP_HIGH, -2, "20:00", 10, REM_1D, ST_MISSED, 4, 34},
    {"Submit DBMS assignment", "Normalisation exercises, questions 1 to 8.",
     CAT_EDUCATION, IMP_CRITICAL, 1, "23:59", 90, REM_1D, ST_PENDING, 3, 9},
    {"Take blood pressure medicine", "Tablet after breakfast, daily.",
     CAT_HEALTH, IMP_CRITICAL, 0, "08:00", 5, REM_NONE, ST_MISSED, 3, 40},
    {"Water the balcony plants", "Every alternate morning before college.",
     CAT_HOUSEHOLD, IMP_LOW, 0, "07:30", 10, REM_NONE, ST_PENDING, 2, 25},
    {"Call bank about debit card", "Follow up on the replacement card request.",
     CAT_FINANCIAL, IMP_MEDIUM, 2, "11:00", 15, REM_1D, ST_PENDING, 2, 18},
    {"Renew library books", "Two books due at the central library counter.",
     CAT_EDUCATION, IMP_MEDIUM, 3, "16:00", 20, REM_1D, ST_PENDING, 1, 20},
    {"Morning walk 30 minutes", "Campus loop, before the first class.",
     CAT_HEALTH, IMP_MEDIUM, 0, "06:30", 30, REM_NONE, ST_PENDING, 1, 27},
    {"Submit electricity meter reading", "Send the reading through the utility app.",
     CAT_FINANCIAL, IMP_HIGH, 4, "19:00", 10, REM_1D, ST_PENDING, 1, 15},
    {"Send internship application", "Attach resume and the second-year marksheet.",
     CAT_WORK, IMP_CRITICAL, 2, "23:00", 45, REM_1D, ST_PENDING, 0, 5},
    {"Prepare for project viva", "Revise linked lists, file handling and the priority formula.",
     CAT_EDUCATION, IMP_CRITICAL, 3, "18:00", 120, REM_1D, ST_PENDING, 2, 12},
    {"Backup laptop project files", "Copy the DLFTD sources to the external drive.",
     CAT_WORK, IMP_HIGH, 5, "21:00", 25, REM_1D, ST_PENDING, 1, 16},
    {"Revise operating systems notes", "Scheduling and deadlock chapters.",
     CAT_EDUCATION, IMP_HIGH, 6, "20:00", 60, REM_1D, ST_RESCHEDULED, 1, 22},
    {"Weekly grocery shopping", "Rice, dal, vegetables and cleaning supplies.",
     CAT_HOUSEHOLD, IMP_MEDIUM, 2, "10:00", 60, REM_1D, ST_PENDING, 0, 6},
    {"Clean study desk", "Clear papers and organise the shelf.",
     CAT_HOUSEHOLD, IMP_LOW, -2, "17:00", 20, REM_NONE, ST_COMPLETED, 0, 14},
    {"Team stand-up notes", "Share notes from the placement cell meeting.",
     CAT_WORK, IMP_MEDIUM, -1, "18:00", 15, REM_1H, ST_COMPLETED, 0, 8},
    {"Pay mobile recharge", "Annual prepaid pack renewal.",
     CAT_FINANCIAL, IMP_MEDIUM, -1, "12:00", 5, REM_1D, ST_COMPLETED, 1, 11},
    {"Read one chapter of DSA", "Graphs: BFS and DFS traversal.",
     CAT_EDUCATION, IMP_HIGH, 0, "22:00", 45, REM_NONE, ST_COMPLETED, 0, 7},
    {"Meditate 10 minutes", "Guided session before dinner.",
     CAT_PERSONAL, IMP_LOW, 0, "21:30", 10, REM_NONE, ST_COMPLETED, 0, 10},
};

static const int SEED_COUNT = (int)(sizeof SEED / sizeof SEED[0]);

int seed_demo_data(App *app)
{
    if (!app) return 0;

    task_list_free(app->tasks);
    app->tasks = NULL;
    history_free(&app->history);
    app->next_id = 1;

    char today[DATE_LEN];
    date_today(today);

    for (int i = 0; i < SEED_COUNT; i++) {
        const SeedTask *s = &SEED[i];
        Task *t = task_new(app->next_id++);
        if (!t) {
            fprintf(stderr, "[seed] out of memory\n");
            return 0;
        }
        util_copy(t->title, TITLE_LEN, s->title);
        util_copy(t->description, DESC_LEN, s->description);
        t->category = s->category;
        t->importance = s->importance;
        date_add_days(today, s->due_offset, t->due_date);
        util_copy(t->due_time, TIME_LEN, s->due_time);
        t->duration_min = s->duration;
        t->reminder = s->reminder;
        t->status = s->status;
        t->times_missed = s->times_missed;
        date_add_days(today, -s->created_offset, t->created_on);

        if (s->status == ST_COMPLETED) t->times_completed = 1;

        /* last miss happened recently for tasks that have been missed */
        if (s->times_missed > 0) {
            int offset = -(1 + (i % 9));
            date_add_days(today, offset, t->last_missed_on);
        }
        if (s->status == ST_COMPLETED)
            date_add_days(today, -(1 + (i % 3)), t->completed_on);
        else
            date_add_days(today, -(1 + (i % 5)), t->last_action_on);

        t->next = NULL;
        task_append(&app->tasks, t);
    }

    /* Score the tasks first so every history event stores a real priority. */
    app_recalculate(app);

    /* Creation events (logged after scoring, so the priority column is real). */
    for (Task *t = app->tasks; t; t = t->next)
        history_add(&app->history, t->id, t->title, EV_CREATED,
                    t->created_on, "09:00", t->priority);

    /* Second pass: replay the miss/complete events so history drives the charts. */
    for (Task *t = app->tasks; t; t = t->next) {
        for (int m = 0; m < t->times_missed; m++) {
            char d[DATE_LEN];
            int offset = -((m + 1) * 5 + (t->id % 4));
            date_add_days(today, offset, d);
            history_add(&app->history, t->id, t->title, EV_MISSED, d, "21:15", t->priority);
        }
        if (t->status == ST_COMPLETED) {
            history_add(&app->history, t->id, t->title, EV_COMPLETED,
                        t->completed_on, "17:40", t->priority);
        }
        if (t->status == ST_RESCHEDULED) {
            char d[DATE_LEN];
            date_add_days(today, -2, d);
            history_add(&app->history, t->id, t->title, EV_RESCHEDULED, d, "11:20", t->priority);
        }
    }

    Task *completed_ids[6];
    int ci = 0;
    for (Task *t = app->tasks; t && ci < 6; t = t->next)
        if (t->status == ST_COMPLETED) completed_ids[ci++] = t;

    /* Previous week's completions so period-on-period comparisons are meaningful. */
    for (int d = 7; d <= 13 && ci > 0; d += 2) {
        char day[DATE_LEN];
        date_add_days(today, -d, day);
        Task *t = completed_ids[d % ci];
        history_add(&app->history, t->id, t->title, EV_COMPLETED, day, "19:20", t->priority);
    }

    /* A few completed events spread over the last week to populate the chart. */
    int extra_completed[7] = {2, 1, 2, 1, 2, 1, 2};
    for (int d = 0; d < 7; d++) {
        char day[DATE_LEN];
        date_add_days(today, d - 6, day);
        for (int k = 0; k < extra_completed[d] && ci > 0; k++) {
            Task *t = completed_ids[(d * 2 + k) % ci];
            history_add(&app->history, t->id, t->title, EV_COMPLETED, day,
                        "19:05", t->priority);
        }
        if (d % 2 == 0) {
            char tname[64];
            snprintf(tname, sizeof tname, "Routine check %d", d);
            history_add(&app->history, 0, tname, EV_CREATED, day, "08:10", 0);
        }
    }

    app_recalculate(app);
    int ok = storage_save_all(app);
    printf("[seed] %d tasks and %d history events written to %s/\n",
           task_count(app->tasks), app->history.count, app->data_dir);
    return ok;
}
