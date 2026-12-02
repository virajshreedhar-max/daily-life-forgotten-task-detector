#define _POSIX_C_SOURCE 200809L

#include "auth.h"
#include "forgotten.h"
#include "http.h"
#include "json.h"
#include "priority.h"
#include "reports.h"
#include "seed.h"
#include "storage.h"
#include "task.h"
#include "util.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/* Globals                                                             */
/* ------------------------------------------------------------------ */

static App g_app;
static char g_static_dir[256] = "frontend";
static char g_exe_dir[256] = ".";

/* ------------------------------------------------------------------ */
/* Small helpers                                                       */
/* ------------------------------------------------------------------ */

static void send_json(HttpResponse *res, int status, JsonWriter *w)
{
    const char *text = jw_body(w);
    size_t len = strlen(text);
    res->status = status;
    util_copy(res->content_type, sizeof res->content_type, "application/json; charset=utf-8");
    res->body = (char *)malloc(len + 1);
    if (!res->body) {
        res->status = 500;
        res->body_len = 0;
        jw_free(w);
        return;
    }
    memcpy(res->body, text, len + 1);
    res->body_len = len;
    jw_free(w);
}

static void send_error(HttpResponse *res, int status, const char *msg)
{
    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "error");
    jw_str(&w, msg);
    jw_obj_end(&w);
    send_json(res, status, &w);
}

static int qparam(const char *query, const char *key, char *out, size_t outsz)
{
    if (out && outsz) out[0] = '\0';
    if (!query || !query[0] || !out || outsz == 0) return 0;
    size_t klen = strlen(key);
    const char *p = query;
    while (*p) {
        const char *amp = strchr(p, '&');
        size_t seg = amp ? (size_t)(amp - p) : strlen(p);
        if (seg > klen && p[klen] == '=' && strncmp(p, key, klen) == 0) {
            char raw[1024];
            size_t n = seg - klen - 1;
            if (n >= sizeof raw) n = sizeof raw - 1;
            memcpy(raw, p + klen + 1, n);
            raw[n] = '\0';
            util_url_decode(raw, out, outsz);
            return 1;
        }
        if (!amp) break;
        p = amp + 1;
    }
    return 0;
}

static const char *session_token(const HttpRequest *req)
{
    return http_header(req, "X-Session-Token");
}

/* ------------------------------------------------------------------ */
/* Task serialisation                                                  */
/* ------------------------------------------------------------------ */

static void due_label(const Task *t, char *out, size_t outsz)
{
    int days = priority_days_left(t);
    if (t->status == ST_COMPLETED) {
        snprintf(out, outsz, "Completed %s", t->completed_on[0] ? t->completed_on : "");
        return;
    }
    if (days < 0) {
        snprintf(out, outsz, "Overdue by %d %s", -days, -days == 1 ? "day" : "days");
    } else if (days == 0) {
        snprintf(out, outsz, "Today at %s", t->due_time);
    } else if (days == 1) {
        snprintf(out, outsz, "Tomorrow at %s", t->due_time);
    } else {
        snprintf(out, outsz, "In %d days", days);
    }
}

/* Writes the key/value pairs of a task object (the caller owns the braces). */
static void write_task_fields(JsonWriter *w, const Task *t)
{
    PriorityParts p = priority_compute(t);
    char label[80];
    char rec[REC_LEN];
    due_label(t, label, sizeof label);
    forgotten_recommendation_for(t, rec, sizeof rec);

    jw_key(w, "id");             jw_int(w, t->id);
    jw_key(w, "title");          jw_str(w, t->title);
    jw_key(w, "description");    jw_str(w, t->description);
    jw_key(w, "category");       jw_str(w, task_category_name(t->category));
    jw_key(w, "categoryId");     jw_int(w, t->category);
    jw_key(w, "dueDate");        jw_str(w, t->due_date);
    jw_key(w, "dueTime");        jw_str(w, t->due_time);
    jw_key(w, "importance");     jw_str(w, task_importance_name(t->importance));
    jw_key(w, "importanceId");   jw_int(w, t->importance);
    jw_key(w, "duration");       jw_int(w, t->duration_min);
    jw_key(w, "reminder");       jw_str(w, task_reminder_name(t->reminder));
    jw_key(w, "reminderId");     jw_int(w, t->reminder);
    jw_key(w, "status");         jw_str(w, task_status_name(t->status));
    jw_key(w, "statusId");       jw_int(w, t->status);
    jw_key(w, "timesMissed");    jw_int(w, t->times_missed);
    jw_key(w, "timesCompleted"); jw_int(w, t->times_completed);
    jw_key(w, "createdOn");      jw_str(w, t->created_on);
    jw_key(w, "completedOn");    jw_str(w, t->completed_on);
    jw_key(w, "lastMissedOn");   jw_str(w, t->last_missed_on);
    jw_key(w, "priority");       jw_int(w, p.score);
    jw_key(w, "priorityClass");  jw_str(w, priority_class(p.score));
    jw_key(w, "daysLeft");       jw_int(w, priority_days_left(t));
    jw_key(w, "overdue");        jw_bool(w, t->status != ST_COMPLETED && priority_days_left(t) < 0);
    jw_key(w, "dueLabel");       jw_str(w, label);
    jw_key(w, "recommendation"); jw_str(w, rec);
    jw_key(w, "breakdown");
    jw_obj(w);
    jw_key(w, "importance"); jw_int(w, p.importance);
    jw_key(w, "missed");     jw_int(w, p.missed);
    jw_key(w, "urgency");    jw_int(w, p.urgency);
    jw_key(w, "age");        jw_int(w, p.age);
    jw_obj_end(w);
}

static void write_task(JsonWriter *w, const Task *t)
{
    jw_obj(w);
    write_task_fields(w, t);
    jw_obj_end(w);
}

/* ------------------------------------------------------------------ */
/* Task collection / filtering / sorting                               */
/* ------------------------------------------------------------------ */

static Task **collect_tasks(Task *head, int *count)
{
    int n = task_count(head);
    Task **arr = (Task **)malloc(sizeof(Task *) * (size_t)(n > 0 ? n : 1));
    if (!arr) { *count = 0; return NULL; }
    int i = 0;
    for (Task *t = head; t; t = t->next) arr[i++] = t;
    *count = i;
    return arr;
}

static SortKey sort_key_from(const char *s, int *descending)
{
    if (util_ieq(s, "due") || util_ieq(s, "dueDate")) { *descending = 0; return SORT_DUE; }
    if (util_ieq(s, "title")) { *descending = 0; return SORT_TITLE; }
    if (util_ieq(s, "created")) { *descending = 1; return SORT_CREATED; }
    if (util_ieq(s, "importance")) { *descending = 1; return SORT_IMPORTANCE; }
    if (util_ieq(s, "missed")) { *descending = 1; return SORT_MISSED; }
    if (util_ieq(s, "id")) { *descending = 0; return SORT_ID; }
    *descending = 1;
    return SORT_PRIORITY;
}

/* Task lookup: binary search over an id-sorted snapshot for larger lists,
 * linear search for tiny ones (a classic complexity trade-off). */
static Task *lookup_task(int id)
{
    if (task_count(g_app.tasks) < 8) return task_find(g_app.tasks, id);
    int n = 0;
    Task **arr = collect_tasks(g_app.tasks, &n);
    if (!arr) return task_find(g_app.tasks, id);
    task_sort_array(arr, n, SORT_ID, 0);
    Task *found = task_binary_search(arr, n, id);
    free(arr);
    return found;
}

static void write_task_array(JsonWriter *w, Task **arr, int n)
{
    jw_arr(w);
    for (int i = 0; i < n; i++) write_task(w, arr[i]);
    jw_arr_end(w);
}

/* ------------------------------------------------------------------ */
/* Auth endpoints                                                      */
/* ------------------------------------------------------------------ */

static void handle_login(const HttpRequest *req, HttpResponse *res)
{
    char username[64] = "", password[128] = "";
    if (!req->body || !json_get_string(req->body, "username", username, sizeof username) ||
        !json_get_string(req->body, "password", password, sizeof password)) {
        send_error(res, 400, "Username and password are required.");
        return;
    }
    util_trim(username);
    char token[65];
    if (!auth_login(username, password, token)) {
        send_error(res, 401, "Invalid username or password.");
        return;
    }
    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "ok");    jw_bool(&w, 1);
    jw_key(&w, "token"); jw_str(&w, token);
    jw_key(&w, "user");
    jw_obj(&w);
    jw_key(&w, "username"); jw_str(&w, username);
    jw_key(&w, "name");     jw_str(&w, g_app.settings.user_name);
    jw_key(&w, "role");     jw_str(&w, g_app.settings.user_role);
    jw_obj_end(&w);
    jw_obj_end(&w);
    send_json(res, 200, &w);
}

static void handle_session(const HttpRequest *req, HttpResponse *res)
{
    int valid = auth_validate(session_token(req));
    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "authenticated"); jw_bool(&w, valid);
    jw_key(&w, "user");
    jw_obj(&w);
    jw_key(&w, "name"); jw_str(&w, g_app.settings.user_name);
    jw_key(&w, "role"); jw_str(&w, g_app.settings.user_role);
    jw_key(&w, "username"); jw_str(&w, auth_has_account() ? DEFAULT_USER : "");
    jw_obj_end(&w);
    jw_obj_end(&w);
    send_json(res, 200, &w);
}

/* ------------------------------------------------------------------ */
/* Task endpoints                                                      */
/* ------------------------------------------------------------------ */

static void handle_tasks_list(const HttpRequest *req, HttpResponse *res)
{
    char status[32] = "", category[48] = "", q[256] = "", sort[24] = "", order[8] = "";
    qparam(req->query, "status", status, sizeof status);
    qparam(req->query, "category", category, sizeof category);
    qparam(req->query, "q", q, sizeof q);
    qparam(req->query, "sort", sort, sizeof sort);
    qparam(req->query, "order", order, sizeof order);

    int n = 0;
    Task **all = collect_tasks(g_app.tasks, &n);
    Task **keep = (Task **)malloc(sizeof(Task *) * (size_t)(n > 0 ? n : 1));
    int kept = 0;
    if (keep) {
        for (int i = 0; i < n; i++) {
            Task *t = all[i];
            if (status[0] && !util_ieq(status, "all") &&
                !util_ieq(status, task_status_name(t->status))) continue;
            if (category[0] && !util_ieq(category, "all") &&
                !util_ieq(category, task_category_name(t->category))) continue;
            if (q[0] && !util_icontains(t->title, q) && !util_icontains(t->description, q))
                continue;
            keep[kept++] = t;
        }
        int desc = 1;
        SortKey key = sort_key_from(sort[0] ? sort : "priority", &desc);
        if (order[0]) desc = util_ieq(order, "desc");
        task_sort_array(keep, kept, key, desc);
    }
    free(all);

    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "tasks");
    write_task_array(&w, keep, kept);
    jw_key(&w, "count"); jw_int(&w, kept);
    jw_key(&w, "total"); jw_int(&w, n);
    jw_obj_end(&w);
    free(keep);
    send_json(res, 200, &w);
}

static void handle_task_detail(const HttpRequest *req, HttpResponse *res, int id)
{
    (void)req;
    Task *t = lookup_task(id);
    if (!t) { send_error(res, 404, "Task not found."); return; }
    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "task");
    write_task(&w, t);
    jw_key(&w, "history");
    jw_arr(&w);
    for (int i = g_app.history.count - 1; i >= 0; i--) {
        const HistoryEvent *e = &g_app.history.items[i];
        if (e->task_id != id) continue;
        jw_obj(&w);
        jw_key(&w, "event");   jw_str(&w, task_event_name(e->event));
        jw_key(&w, "date");    jw_str(&w, e->date);
        jw_key(&w, "time");    jw_str(&w, e->time);
        jw_key(&w, "priority"); jw_int(&w, e->priority);
        jw_obj_end(&w);
    }
    jw_arr_end(&w);
    jw_obj_end(&w);
    send_json(res, 200, &w);
}

static void handle_task_create(const HttpRequest *req, HttpResponse *res)
{
    char title[TITLE_LEN] = "", desc[DESC_LEN] = "", category[48] = "", imp[24] = "";
    char due[DATE_LEN] = "", tm[TIME_LEN] = "", rem[40] = "";
    int duration = 15, reminder_id = -1;

    if (!req->body || !json_get_string(req->body, "title", title, sizeof title)) {
        send_error(res, 400, "A task title is required.");
        return;
    }
    util_trim(title);
    if (title[0] == '\0') { send_error(res, 400, "A task title is required."); return; }
    json_get_string(req->body, "description", desc, sizeof desc);
    json_get_string(req->body, "category", category, sizeof category);
    json_get_string(req->body, "importance", imp, sizeof imp);
    json_get_string(req->body, "reminder", rem, sizeof rem);
    if (json_get_int(req->body, "duration", &duration) == 0) duration = 15;

    if (!json_get_string(req->body, "dueDate", due, sizeof due) || !date_is_valid(due)) {
        send_error(res, 400, "Enter a valid due date in YYYY-MM-DD format.");
        return;
    }
    if (!json_get_string(req->body, "dueTime", tm, sizeof tm) || tm[0] == '\0')
        util_copy(tm, TIME_LEN, "18:00");
    if (!time_is_valid(tm)) { send_error(res, 400, "Enter a valid due time in HH:MM format."); return; }
    if (duration < 5 || duration > 600) duration = 15;
    if (strlen(desc) >= DESC_LEN - 1) desc[DESC_LEN - 1] = '\0';

    Task *t = task_new(g_app.next_id);
    if (!t) { send_error(res, 500, "Out of memory while creating the task."); return; }

    util_copy(t->title, TITLE_LEN, title);
    util_copy(t->description, DESC_LEN, desc);
    t->category = task_category_from_name(category[0] ? category : "Personal", CAT_PERSONAL);
    t->importance = task_importance_from_name(imp[0] ? imp : "Medium", IMP_MEDIUM);
    util_copy(t->due_date, DATE_LEN, due);
    util_copy(t->due_time, TIME_LEN, tm);
    t->duration_min = duration;
    t->reminder = reminder_id >= 0 ? reminder_id
                                   : task_reminder_from_name(rem, g_app.settings.default_reminder);
    t->status = ST_PENDING;
    date_today(t->created_on);
    util_copy(t->due_time, TIME_LEN, tm);
    g_app.next_id++;

    task_append(&g_app.tasks, t);
    app_recalculate(&g_app);
    history_add(&g_app.history, t->id, t->title, EV_CREATED, t->created_on, t->due_time, t->priority);
    storage_save_tasks(&g_app);
    storage_save_history(&g_app);

    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "ok"); jw_bool(&w, 1);
    jw_key(&w, "task"); write_task(&w, t);
    jw_obj_end(&w);
    send_json(res, 201, &w);
}

static void handle_task_update(const HttpRequest *req, HttpResponse *res, int id)
{
    Task *t = lookup_task(id);
    if (!t) { send_error(res, 404, "Task not found."); return; }
    if (!req->body) { send_error(res, 400, "Missing request body."); return; }

    char buf[TITLE_LEN];
    char dbuf[DESC_LEN];
    char datebuf[DATE_LEN];
    char timebuf[TIME_LEN];
    int num = 0;

    if (json_get_string(req->body, "title", buf, sizeof buf)) {
        util_trim(buf);
        if (buf[0] == '\0') { send_error(res, 400, "A task title is required."); return; }
        util_copy(t->title, TITLE_LEN, buf);
    }
    if (json_get_string(req->body, "description", dbuf, sizeof dbuf))
        util_copy(t->description, DESC_LEN, dbuf);
    if (json_get_string(req->body, "category", buf, sizeof buf) && buf[0])
        t->category = task_category_from_name(buf, t->category);
    if (json_get_string(req->body, "importance", buf, sizeof buf) && buf[0])
        t->importance = task_importance_from_name(buf, t->importance);
    if (json_get_string(req->body, "reminder", buf, sizeof buf) && buf[0])
        t->reminder = task_reminder_from_name(buf, t->reminder);
    if (json_get_string(req->body, "dueDate", datebuf, sizeof datebuf) && datebuf[0]) {
        if (!date_is_valid(datebuf)) { send_error(res, 400, "Enter a valid due date in YYYY-MM-DD format."); return; }
        util_copy(t->due_date, DATE_LEN, datebuf);
    }
    if (json_get_string(req->body, "dueTime", timebuf, sizeof timebuf) && timebuf[0]) {
        if (!time_is_valid(timebuf)) { send_error(res, 400, "Enter a valid due time in HH:MM format."); return; }
        util_copy(t->due_time, TIME_LEN, timebuf);
    }
    if (json_get_int(req->body, "duration", &num) && num >= 5 && num <= 600)
        t->duration_min = num;
    if (json_get_string(req->body, "status", buf, sizeof buf) && buf[0])
        t->status = task_status_from_name(buf, t->status);

    char today[DATE_LEN];
    date_today(today);
    util_copy(t->last_action_on, DATE_LEN, today);
    app_recalculate(&g_app);
    history_add(&g_app.history, t->id, t->title, EV_EDITED, today, t->due_time, t->priority);
    storage_save_tasks(&g_app);
    storage_save_history(&g_app);

    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "ok"); jw_bool(&w, 1);
    jw_key(&w, "task"); write_task(&w, t);
    jw_obj_end(&w);
    send_json(res, 200, &w);
}

static void handle_task_delete(HttpResponse *res, int id)
{
    if (!task_find(g_app.tasks, id)) { send_error(res, 404, "Task not found."); return; }
    task_remove(&g_app.tasks, id);
    app_recalculate(&g_app);
    storage_save_tasks(&g_app);
    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "ok"); jw_bool(&w, 1);
    jw_key(&w, "message"); jw_str(&w, "Task deleted.");
    jw_obj_end(&w);
    send_json(res, 200, &w);
}

static void respond_with_task(HttpResponse *res, Task *t, const char *message)
{
    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "ok"); jw_bool(&w, 1);
    jw_key(&w, "message"); jw_str(&w, message);
    jw_key(&w, "task"); write_task(&w, t);
    jw_obj_end(&w);
    send_json(res, 200, &w);
}

static void handle_task_action(HttpResponse *res, int id, const char *action,
                               const HttpRequest *req)
{
    Task *t = lookup_task(id);
    if (!t) { send_error(res, 404, "Task not found."); return; }

    char today[DATE_LEN];
    date_today(today);

    if (util_ieq(action, "complete")) {
        if (t->status == ST_COMPLETED) {
            send_error(res, 409, "This task is already completed.");
            return;
        }
        t->status = ST_COMPLETED;
        t->times_completed++;
        util_copy(t->completed_on, DATE_LEN, today);
        util_copy(t->last_action_on, DATE_LEN, today);
        app_recalculate(&g_app);
        history_add(&g_app.history, t->id, t->title, EV_COMPLETED, today, t->due_time, t->priority);
        storage_save_tasks(&g_app);
        storage_save_history(&g_app);
        respond_with_task(res, t, "Task marked as completed.");
        return;
    }

    if (util_ieq(action, "miss")) {
        t->times_missed++;
        t->status = ST_MISSED;
        util_copy(t->last_missed_on, DATE_LEN, today);
        util_copy(t->last_action_on, DATE_LEN, today);
        app_recalculate(&g_app);
        history_add(&g_app.history, t->id, t->title, EV_MISSED, today, t->due_time, t->priority);
        storage_save_tasks(&g_app);
        storage_save_history(&g_app);
        char msg[128];
        snprintf(msg, sizeof msg, "Recorded as missed. Total misses: %d.", t->times_missed);
        respond_with_task(res, t, msg);
        return;
    }

    if (util_ieq(action, "reschedule")) {
        char datebuf[DATE_LEN] = "", timebuf[TIME_LEN] = "";
        if (req->body) {
            json_get_string(req->body, "dueDate", datebuf, sizeof datebuf);
            json_get_string(req->body, "dueTime", timebuf, sizeof timebuf);
        }
        if (datebuf[0] && !date_is_valid(datebuf)) {
            send_error(res, 400, "Enter a valid due date in YYYY-MM-DD format.");
            return;
        }
        if (timebuf[0] && !time_is_valid(timebuf)) {
            send_error(res, 400, "Enter a valid due time in HH:MM format.");
            return;
        }
        if (datebuf[0]) util_copy(t->due_date, DATE_LEN, datebuf);
        if (timebuf[0]) util_copy(t->due_time, TIME_LEN, timebuf);
        t->status = ST_RESCHEDULED;
        util_copy(t->last_action_on, DATE_LEN, today);
        app_recalculate(&g_app);
        history_add(&g_app.history, t->id, t->title, EV_RESCHEDULED, today, t->due_time, t->priority);
        storage_save_tasks(&g_app);
        storage_save_history(&g_app);
        respond_with_task(res, t, "Task rescheduled.");
        return;
    }

    if (util_ieq(action, "reopen")) {
        t->status = ST_PENDING;
        util_copy(t->last_action_on, DATE_LEN, today);
        app_recalculate(&g_app);
        storage_save_tasks(&g_app);
        respond_with_task(res, t, "Task moved back to pending.");
        return;
    }

    send_error(res, 404, "Unknown task action.");
}

/* ------------------------------------------------------------------ */
/* Dashboard                                                           */
/* ------------------------------------------------------------------ */

static int completed_between(History *hist, const char *from, const char *to)
{
    int n = 0;
    for (int i = 0; i < hist->count; i++) {
        const HistoryEvent *e = &hist->items[i];
        if (e->event != EV_COMPLETED) continue;
        if (strcmp(e->date, from) >= 0 && strcmp(e->date, to) <= 0) n++;
    }
    return n;
}

static void write_notifications(JsonWriter *w)
{
    char today[DATE_LEN];
    date_today(today);
    int overdue = 0, critical = 0, missed_today = 0, due_today = 0;
    Task *worst = NULL;
    for (Task *t = g_app.tasks; t; t = t->next) {
        if (t->status != ST_COMPLETED && priority_days_left(t) < 0) {
            overdue++;
            if (!worst || t->priority > worst->priority) worst = t;
        }
        if (t->priority >= 80 && t->status != ST_COMPLETED) critical++;
        if (strcmp(t->last_missed_on, today) == 0) missed_today++;
        if (strcmp(t->due_date, today) == 0 && t->status != ST_COMPLETED) due_today++;
    }

    jw_arr(w);
    char text[256];
    if (overdue > 0) {
        jw_obj(w);
        jw_key(w, "type"); jw_str(w, "warning");
        jw_key(w, "title"); jw_str(w, "Overdue tasks");
        snprintf(text, sizeof text,
                 "%d %s overdue.%s", overdue, overdue == 1 ? "task is" : "tasks are",
                 worst ? " Start with the highest-priority one." : "");
        jw_key(w, "text"); jw_str(w, text);
        jw_obj_end(w);
    }
    if (critical > 0) {
        jw_obj(w);
        jw_key(w, "type"); jw_str(w, "alert");
        jw_key(w, "title"); jw_str(w, "Critical priority");
        snprintf(text, sizeof text, "%d open %s in the Critical band (score 80-100).",
                 critical, critical == 1 ? "task" : "tasks");
        jw_key(w, "text"); jw_str(w, text);
        jw_obj_end(w);
    }
    if (missed_today > 0) {
        jw_obj(w);
        jw_key(w, "type"); jw_str(w, "info");
        jw_key(w, "title"); jw_str(w, "Missed today");
        snprintf(text, sizeof text, "%d %s marked as missed today.", missed_today,
                 missed_today == 1 ? "task was" : "tasks were");
        jw_key(w, "text"); jw_str(w, text);
        jw_obj_end(w);
    }
    if (due_today > 0) {
        jw_obj(w);
        jw_key(w, "type"); jw_str(w, "info");
        jw_key(w, "title"); jw_str(w, "Due today");
        snprintf(text, sizeof text, "%d %s scheduled for today.", due_today,
                 due_today == 1 ? "task is" : "tasks are");
        jw_key(w, "text"); jw_str(w, text);
        jw_obj_end(w);
    }
    if (overdue == 0 && critical == 0 && due_today == 0) {
        jw_obj(w);
        jw_key(w, "type"); jw_str(w, "success");
        jw_key(w, "title"); jw_str(w, "All clear");
        jw_key(w, "text"); jw_str(w, "Nothing overdue and no critical tasks waiting.");
        jw_obj_end(w);
    }
    jw_arr_end(w);
}

static void handle_dashboard(const HttpRequest *req, HttpResponse *res)
{
    (void)req;
    char today[DATE_LEN];
    date_today(today);
    int dow = date_day_of_week(today);
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    int hour = tm ? tm->tm_hour : 12;
    const char *greeting = hour < 12 ? "Good morning" : (hour < 17 ? "Good afternoon" : "Good evening");

    int total = 0, completed = 0, pending = 0, missed = 0, rescheduled = 0;
    int overdue = 0, due_today = 0, critical = 0;
    long sum_priority = 0;
    for (Task *t = g_app.tasks; t; t = t->next) {
        total++;
        sum_priority += t->priority;
        switch (t->status) {
            case ST_COMPLETED: completed++; break;
            case ST_MISSED: missed++; break;
            case ST_RESCHEDULED: rescheduled++; break;
            default: pending++; break;
        }
        if (t->status != ST_COMPLETED && priority_days_left(t) < 0) overdue++;
        if (strcmp(t->due_date, today) == 0 && t->status != ST_COMPLETED) due_today++;
        if (t->priority >= 80 && t->status != ST_COMPLETED) critical++;
    }

    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "today");   jw_str(&w, today);
    jw_key(&w, "weekday"); jw_str(&w, date_day_name(dow));
    jw_key(&w, "dateLabel");
    {
        char label[64];
        snprintf(label, sizeof label, "%s, %d %s %s", date_day_name(dow),
                 (today[8] - '0') * 10 + (today[9] - '0'),
                 date_month_name((today[5] - '0') * 10 + (today[6] - '0')),
                 today); /* ISO tail replaced below */
        /* Build a cleaner label: "Tuesday, 2 December 2026" */
        int y = (today[0] - '0') * 1000 + (today[1] - '0') * 100 + (today[2] - '0') * 10 + (today[3] - '0');
        snprintf(label, sizeof label, "%s, %d %s %d", date_day_name(dow),
                 (today[8] - '0') * 10 + (today[9] - '0'),
                 date_month_name((today[5] - '0') * 10 + (today[6] - '0')), y);
        jw_str(&w, label);
    }
    jw_key(&w, "greeting"); jw_str(&w, greeting);
    jw_key(&w, "user");     jw_str(&w, g_app.settings.user_name);

    jw_key(&w, "stats");
    jw_obj(&w);
    jw_key(&w, "total");          jw_int(&w, total);
    jw_key(&w, "completed");      jw_int(&w, completed);
    jw_key(&w, "pending");        jw_int(&w, pending);
    jw_key(&w, "rescheduled");    jw_int(&w, rescheduled);
    jw_key(&w, "missed");         jw_int(&w, missed);
    jw_key(&w, "overdue");        jw_int(&w, overdue);
    jw_key(&w, "todayDue");       jw_int(&w, due_today);
    jw_key(&w, "critical");       jw_int(&w, critical);
    jw_key(&w, "completionRate"); jw_int(&w, total > 0 ? (completed * 100) / total : 0);
    jw_key(&w, "avgPriority");    jw_double(&w, total > 0 ? (double)sum_priority / total : 0.0, 1);
    jw_key(&w, "alerts");         jw_int(&w, overdue + critical);
    jw_obj_end(&w);

    /* Weekly productivity: last 7 days of completed / missed events */
    int series_n = 0;
    DayPoint *series = reports_series(&g_app.history, 7, &series_n);
    jw_key(&w, "weekly");
    jw_arr(&w);
    for (int i = 0; i < series_n; i++) {
        jw_obj(&w);
        jw_key(&w, "date");      jw_str(&w, series[i].date);
        jw_key(&w, "label");     jw_str(&w, series[i].label);
        jw_key(&w, "completed"); jw_int(&w, series[i].completed);
        jw_key(&w, "missed");    jw_int(&w, series[i].missed);
        jw_key(&w, "created");   jw_int(&w, series[i].created);
        jw_obj_end(&w);
    }
    jw_arr_end(&w);
    free(series);

    /* Tasks you often forget */
    ForgottenItem items[5];
    int items_n = forgotten_collect(g_app.tasks, items, 5, 2);
    jw_key(&w, "oftenForgotten");
    jw_arr(&w);
    for (int i = 0; i < items_n; i++) {
        jw_obj(&w);
        write_task_fields(&w, items[i].task);
        jw_obj_end(&w);
    }
    jw_arr_end(&w);

    /* Today's focus: highest priority open tasks */
    int n = 0;
    Task **all = collect_tasks(g_app.tasks, &n);
    Task **focus = (Task **)malloc(sizeof(Task *) * (size_t)(n > 0 ? n : 1));
    int focus_n = 0;
    if (focus) {
        for (int i = 0; i < n; i++)
            if (all[i]->status != ST_COMPLETED) focus[focus_n++] = all[i];
        task_sort_array(focus, focus_n, SORT_PRIORITY, 1);
        if (focus_n > 3) focus_n = 3;
    }
    jw_key(&w, "todayFocus");
    write_task_array(&w, focus, focus_n);
    free(focus);

    /* Today's schedule */
    Task **schedule = (Task **)malloc(sizeof(Task *) * (size_t)(n > 0 ? n : 1));
    int schedule_n = 0;
    if (schedule) {
        for (int i = 0; i < n; i++)
            if (strcmp(all[i]->due_date, today) == 0) schedule[schedule_n++] = all[i];
        task_sort_array(schedule, schedule_n, SORT_DUE, 0);
    }
    jw_key(&w, "schedule");
    write_task_array(&w, schedule, schedule_n);
    free(schedule);
    free(all);

    jw_key(&w, "notifications");
    write_notifications(&w);

    char recs[6][REC_LEN];
    int recs_n = forgotten_insights(g_app.tasks, &g_app.history, recs, 6);
    jw_key(&w, "recommendations");
    jw_arr(&w);
    for (int i = 0; i < recs_n; i++) jw_str(&w, recs[i]);
    jw_arr_end(&w);

    CategoryStats stats[MAX_CATEGORIES];
    forgotten_category_stats(g_app.tasks, stats);
    jw_key(&w, "categories");
    jw_arr(&w);
    for (int i = 0; i < MAX_CATEGORIES; i++) {
        if (stats[i].task_count == 0) continue;
        jw_obj(&w);
        jw_key(&w, "name");     jw_str(&w, task_category_name(stats[i].category));
        jw_key(&w, "tasks");    jw_int(&w, stats[i].task_count);
        jw_key(&w, "missed");   jw_int(&w, stats[i].missed_total);
        jw_key(&w, "pending");  jw_int(&w, stats[i].pending);
        jw_obj_end(&w);
    }
    jw_arr_end(&w);

    jw_obj_end(&w);
    send_json(res, 200, &w);
}

/* ------------------------------------------------------------------ */
/* Forgotten patterns                                                  */
/* ------------------------------------------------------------------ */

static void handle_forgotten(const HttpRequest *req, HttpResponse *res)
{
    (void)req;
    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);

    int total_misses = 0, repeated = 0, missed_now = 0;
    for (Task *t = g_app.tasks; t; t = t->next) {
        total_misses += t->times_missed;
        if (t->times_missed >= 2) repeated++;
        if (t->status == ST_MISSED) missed_now++;
    }

    jw_key(&w, "summary");
    jw_obj(&w);
    jw_key(&w, "totalMisses");   jw_int(&w, total_misses);
    jw_key(&w, "repeatedTasks"); jw_int(&w, repeated);
    jw_key(&w, "currentlyMissed"); jw_int(&w, missed_now);
    jw_key(&w, "threshold");     jw_int(&w, 2);
    jw_obj_end(&w);

    ForgottenItem items[24];
    int items_n = forgotten_collect(g_app.tasks, items, 24, 1);
    jw_key(&w, "repeated");
    jw_arr(&w);
    for (int i = 0; i < items_n; i++) {
        jw_obj(&w);
        write_task_fields(&w, items[i].task);
        jw_obj_end(&w);
    }
    jw_arr_end(&w);

    CategoryStats stats[MAX_CATEGORIES];
    forgotten_category_stats(g_app.tasks, stats);
    jw_key(&w, "categories");
    jw_arr(&w);
    for (int i = 0; i < MAX_CATEGORIES; i++) {
        jw_obj(&w);
        jw_key(&w, "name");          jw_str(&w, task_category_name(stats[i].category));
        jw_key(&w, "missed");        jw_int(&w, stats[i].missed_total);
        jw_key(&w, "tasks");         jw_int(&w, stats[i].task_count);
        jw_key(&w, "repeatedTasks"); jw_int(&w, stats[i].repeated_tasks);
        jw_key(&w, "pending");       jw_int(&w, stats[i].pending);
        jw_obj_end(&w);
    }
    jw_arr_end(&w);

    TrendPoint trend[4];
    forgotten_trend(&g_app.history, trend, 4);
    jw_key(&w, "trend");
    jw_arr(&w);
    for (int i = 0; i < 4; i++) {
        jw_obj(&w);
        jw_key(&w, "label");  jw_str(&w, trend[i].label);
        jw_key(&w, "missed"); jw_int(&w, trend[i].missed);
        jw_obj_end(&w);
    }
    jw_arr_end(&w);

    char recs[6][REC_LEN];
    int recs_n = forgotten_insights(g_app.tasks, &g_app.history, recs, 6);
    jw_key(&w, "insights");
    jw_arr(&w);
    for (int i = 0; i < recs_n; i++) jw_str(&w, recs[i]);
    jw_arr_end(&w);

    const CategoryStats *worst = forgotten_worst_category(stats);
    jw_key(&w, "worstCategory");
    jw_str(&w, worst ? task_category_name(worst->category) : "");

    jw_obj_end(&w);
    send_json(res, 200, &w);
}

/* ------------------------------------------------------------------ */
/* Priority analysis                                                   */
/* ------------------------------------------------------------------ */

static void handle_priority(const HttpRequest *req, HttpResponse *res)
{
    (void)req;
    int buckets[4] = {0, 0, 0, 0};
    long sum = 0;
    int total = 0, urgent = 0;
    for (Task *t = g_app.tasks; t; t = t->next) {
        total++;
        sum += t->priority;
        buckets[priority_class_id(t->priority)]++;
        if (t->priority >= g_app.settings.urgent_threshold && t->status != ST_COMPLETED) urgent++;
    }

    int n = 0;
    Task **arr = collect_tasks(g_app.tasks, &n);
    task_sort_array(arr, n, SORT_PRIORITY, 1);

    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "average");      jw_double(&w, total > 0 ? (double)sum / total : 0.0, 1);
    jw_key(&w, "urgentCount");  jw_int(&w, urgent);
    jw_key(&w, "threshold");    jw_int(&w, g_app.settings.urgent_threshold);
    jw_key(&w, "distribution");
    jw_arr(&w);
    static const char *labels[4] = {"Low (0-39)", "Medium (40-59)", "High (60-79)", "Critical (80-100)"};
    for (int i = 0; i < 4; i++) {
        jw_obj(&w);
        jw_key(&w, "label"); jw_str(&w, labels[i]);
        jw_key(&w, "count"); jw_int(&w, buckets[i]);
        jw_obj_end(&w);
    }
    jw_arr_end(&w);

    jw_key(&w, "tasks");
    write_task_array(&w, arr, n);
    jw_obj_end(&w);
    free(arr);
    send_json(res, 200, &w);
}

/* ------------------------------------------------------------------ */
/* Reports                                                             */
/* ------------------------------------------------------------------ */

static void handle_reports(const HttpRequest *req, HttpResponse *res)
{
    char period[16] = "week";
    qparam(req->query, "period", period, sizeof period);
    int monthly = util_ieq(period, "month");

    int series_n = 0;
    DayPoint *series = monthly ? reports_weekly_series(&g_app.history, 6, &series_n)
                               : reports_series(&g_app.history, 7, &series_n);

    ReportSummary summary;
    reports_summary(g_app.tasks, &summary);

    char today[DATE_LEN], week_ago[DATE_LEN], two_weeks_ago[DATE_LEN], yesterday[DATE_LEN];
    date_today(today);
    date_add_days(today, -6, week_ago);
    date_add_days(today, -13, two_weeks_ago);
    date_add_days(today, -7, yesterday);
    int this_week_done = completed_between(&g_app.history, week_ago, today);
    int last_week_done = completed_between(&g_app.history, two_weeks_ago, yesterday);

    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "period"); jw_str(&w, monthly ? "month" : "week");

    jw_key(&w, "series");
    jw_arr(&w);
    for (int i = 0; i < series_n; i++) {
        jw_obj(&w);
        jw_key(&w, "date");        jw_str(&w, series[i].date);
        jw_key(&w, "label");       jw_str(&w, series[i].label);
        jw_key(&w, "completed");   jw_int(&w, series[i].completed);
        jw_key(&w, "missed");      jw_int(&w, series[i].missed);
        jw_key(&w, "created");     jw_int(&w, series[i].created);
        jw_key(&w, "rescheduled"); jw_int(&w, series[i].rescheduled);
        jw_obj_end(&w);
    }
    jw_arr_end(&w);
    free(series);

    jw_key(&w, "summary");
    jw_obj(&w);
    jw_key(&w, "totalTasks");       jw_int(&w, summary.total);
    jw_key(&w, "completed");        jw_int(&w, summary.completed);
    jw_key(&w, "pending");          jw_int(&w, summary.pending);
    jw_key(&w, "missed");           jw_int(&w, summary.missed);
    jw_key(&w, "rescheduled");      jw_int(&w, summary.rescheduled);
    jw_key(&w, "overdue");          jw_int(&w, summary.overdue);
    jw_key(&w, "completionRate");   jw_int(&w, summary.completion_rate);
    jw_key(&w, "totalMisses");      jw_int(&w, summary.total_misses);
    jw_key(&w, "avgPriority");      jw_double(&w, summary.avg_priority, 1);
    jw_key(&w, "completedThisWeek"); jw_int(&w, this_week_done);
    jw_key(&w, "completedLastWeek"); jw_int(&w, last_week_done);
    jw_obj_end(&w);

    /* Category-wise forgotten tasks */
    CategoryStats stats[MAX_CATEGORIES];
    forgotten_category_stats(g_app.tasks, stats);
    jw_key(&w, "categoryMissed");
    jw_arr(&w);
    for (int i = 0; i < MAX_CATEGORIES; i++) {
        if (stats[i].task_count == 0) continue;
        jw_obj(&w);
        jw_key(&w, "name");   jw_str(&w, task_category_name(stats[i].category));
        jw_key(&w, "missed"); jw_int(&w, stats[i].missed_total);
        jw_key(&w, "tasks");  jw_int(&w, stats[i].task_count);
        jw_obj_end(&w);
    }
    jw_arr_end(&w);

    int buckets[4] = {0, 0, 0, 0};
    for (Task *t = g_app.tasks; t; t = t->next) buckets[priority_class_id(t->priority)]++;
    jw_key(&w, "priorityDistribution");
    jw_arr(&w);
    static const char *plabels[4] = {"Low", "Medium", "High", "Critical"};
    for (int i = 0; i < 4; i++) {
        jw_obj(&w);
        jw_key(&w, "label"); jw_str(&w, plabels[i]);
        jw_key(&w, "count"); jw_int(&w, buckets[i]);
        jw_obj_end(&w);
    }
    jw_arr_end(&w);

    ForgottenItem items[6];
    int items_n = forgotten_collect(g_app.tasks, items, 6, 1);
    jw_key(&w, "topMissed");
    jw_arr(&w);
    for (int i = 0; i < items_n; i++) {
        jw_obj(&w);
        jw_key(&w, "title");       jw_str(&w, items[i].task->title);
        jw_key(&w, "category");    jw_str(&w, task_category_name(items[i].task->category));
        jw_key(&w, "timesMissed"); jw_int(&w, items[i].task->times_missed);
        jw_key(&w, "priority");    jw_int(&w, items[i].task->priority);
        jw_key(&w, "importance");  jw_str(&w, task_importance_name(items[i].task->importance));
        jw_obj_end(&w);
    }
    jw_arr_end(&w);

    jw_key(&w, "dailyCompletion");
    jw_obj(&w);
    jw_key(&w, "today");     jw_int(&w, history_count_event_on(&g_app.history, EV_COMPLETED, today));
    jw_key(&w, "thisWeek");  jw_int(&w, this_week_done);
    jw_key(&w, "thisMonth");
    {
        char month_start[DATE_LEN];
        util_copy(month_start, DATE_LEN, today);
        month_start[8] = '0';
        month_start[9] = '1';
        jw_int(&w, completed_between(&g_app.history, month_start, today));
    }
    jw_obj_end(&w);

    jw_obj_end(&w);
    send_json(res, 200, &w);
}

static void handle_export(const HttpRequest *req, HttpResponse *res)
{
    char type[24] = "tasks";
    qparam(req->query, "type", type, sizeof type);
    char *csv = NULL;
    size_t len = 0;
    const char *filename = "dfltd-tasks.csv";
    if (util_ieq(type, "history")) {
        csv = reports_csv_history(&g_app.history, &len);
        filename = "dfltd-history.csv";
    } else if (util_ieq(type, "missed")) {
        csv = reports_csv_missed(g_app.tasks, &len);
        filename = "dfltd-missed-tasks.csv";
    } else {
        csv = reports_csv_tasks(g_app.tasks, &len);
    }
    if (!csv) { send_error(res, 500, "Could not build the CSV export."); return; }
    res->status = 200;
    util_copy(res->content_type, sizeof res->content_type, "text/csv; charset=utf-8");
    res->body = csv;
    res->body_len = len;
    snprintf(res->extra_headers, sizeof res->extra_headers,
             "Content-Disposition: attachment; filename=\"%s\"\r\nCache-Control: no-store\r\n",
             filename);
}

/* ------------------------------------------------------------------ */
/* Missed tasks, history, settings, meta, data reset                   */
/* ------------------------------------------------------------------ */

static void handle_missed(const HttpRequest *req, HttpResponse *res)
{
    (void)req;
    char today[DATE_LEN];
    date_today(today);
    int n = 0;
    Task **all = collect_tasks(g_app.tasks, &n);
    Task **keep = (Task **)malloc(sizeof(Task *) * (size_t)(n > 0 ? n : 1));
    int kept = 0;
    if (keep) {
        for (int i = 0; i < n; i++) {
            Task *t = all[i];
            int is_missed = t->status == ST_MISSED;
            int is_overdue = t->status != ST_COMPLETED && priority_days_left(t) < 0;
            if (is_missed || is_overdue) keep[kept++] = t;
        }
        task_sort_array(keep, kept, SORT_MISSED, 1);
    }
    free(all);

    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "tasks");
    jw_arr(&w);
    for (int i = 0; i < kept; i++) {
        jw_obj(&w);
        write_task_fields(&w, keep[i]);
        jw_key(&w, "marker");
        jw_str(&w, keep[i]->status == ST_MISSED ? "Missed" : "Overdue");
        jw_obj_end(&w);
    }
    jw_arr_end(&w);
    jw_key(&w, "count"); jw_int(&w, kept);
    jw_obj_end(&w);
    free(keep);
    send_json(res, 200, &w);
}

static void handle_history(const HttpRequest *req, HttpResponse *res)
{
    char task_id[16] = "", limit_s[16] = "";
    qparam(req->query, "taskId", task_id, sizeof task_id);
    qparam(req->query, "limit", limit_s, sizeof limit_s);
    int filter_id = task_id[0] ? atoi(task_id) : -1;
    int limit = limit_s[0] ? atoi(limit_s) : 100;
    if (limit <= 0 || limit > 500) limit = 100;

    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "events");
    jw_arr(&w);
    int emitted = 0;
    for (int i = g_app.history.count - 1; i >= 0 && emitted < limit; i--) {
        const HistoryEvent *e = &g_app.history.items[i];
        if (filter_id >= 0 && e->task_id != filter_id) continue;
        jw_obj(&w);
        jw_key(&w, "taskId");   jw_int(&w, e->task_id);
        jw_key(&w, "title");    jw_str(&w, e->title);
        jw_key(&w, "event");    jw_str(&w, task_event_name(e->event));
        jw_key(&w, "eventId");  jw_int(&w, e->event);
        jw_key(&w, "date");     jw_str(&w, e->date);
        jw_key(&w, "time");     jw_str(&w, e->time);
        jw_key(&w, "priority"); jw_int(&w, e->priority);
        jw_obj_end(&w);
        emitted++;
    }
    jw_arr_end(&w);
    jw_key(&w, "count"); jw_int(&w, emitted);
    jw_obj_end(&w);
    send_json(res, 200, &w);
}

static void write_option_list(JsonWriter *w, const char *const *names, int count)
{
    jw_arr(w);
    for (int i = 0; i < count; i++) {
        jw_obj(w);
        jw_key(w, "value");
        jw_str(w, names[i]);
        jw_key(w, "label");
        jw_str(w, names[i]);
        jw_obj_end(w);
    }
    jw_arr_end(w);
}

static void handle_meta(const HttpRequest *req, HttpResponse *res)
{
    (void)req;
    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);

    jw_key(&w, "categories");
    {
        static const char *names[7] = {"Personal", "Education", "Health", "Work",
                                       "Household", "Financial", "Other"};
        write_option_list(&w, names, 7);
    }
    jw_key(&w, "importances");
    {
        static const char *names[4] = {"Low", "Medium", "High", "Critical"};
        write_option_list(&w, names, 4);
    }
    jw_key(&w, "statuses");
    {
        static const char *names[4] = {"Pending", "Completed", "Missed", "Rescheduled"};
        write_option_list(&w, names, 4);
    }
    jw_key(&w, "reminders");
    {
        static const char *names[5] = {"None", "1 hour before", "1 day before",
                                       "3 days before", "1 week before"};
        write_option_list(&w, names, 5);
    }
    jw_key(&w, "settings");
    jw_obj(&w);
    jw_key(&w, "userName");         jw_str(&w, g_app.settings.user_name);
    jw_key(&w, "userRole");         jw_str(&w, g_app.settings.user_role);
    jw_key(&w, "weekStart");        jw_int(&w, g_app.settings.week_start);
    jw_key(&w, "defaultReminder");  jw_str(&w, task_reminder_name(g_app.settings.default_reminder));
    jw_key(&w, "urgentThreshold");  jw_int(&w, g_app.settings.urgent_threshold);
    jw_key(&w, "showCompleted");    jw_bool(&w, g_app.settings.show_completed);
    jw_obj_end(&w);
    char today[DATE_LEN];
    date_today(today);
    jw_key(&w, "today"); jw_str(&w, today);
    jw_key(&w, "version"); jw_str(&w, "1.0.0");
    jw_obj_end(&w);
    send_json(res, 200, &w);
}

static void handle_settings_get(HttpResponse *res)
{
    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "userName");        jw_str(&w, g_app.settings.user_name);
    jw_key(&w, "userRole");        jw_str(&w, g_app.settings.user_role);
    jw_key(&w, "weekStart");       jw_int(&w, g_app.settings.week_start);
    jw_key(&w, "defaultReminder"); jw_str(&w, task_reminder_name(g_app.settings.default_reminder));
    jw_key(&w, "urgentThreshold"); jw_int(&w, g_app.settings.urgent_threshold);
    jw_key(&w, "showCompleted");   jw_bool(&w, g_app.settings.show_completed);
    jw_key(&w, "dataDir");         jw_str(&w, g_app.data_dir);
    jw_key(&w, "taskCount");       jw_int(&w, task_count(g_app.tasks));
    jw_key(&w, "historyCount");    jw_int(&w, g_app.history.count);
    jw_key(&w, "storageMessage");  jw_str(&w, g_app.status_msg);
    jw_key(&w, "recovered");       jw_bool(&w, g_app.recovered);
    jw_key(&w, "version");         jw_str(&w, "1.0.0");
    jw_obj_end(&w);
    send_json(res, 200, &w);
}

static void handle_settings_put(const HttpRequest *req, HttpResponse *res)
{
    if (!req->body) { send_error(res, 400, "Missing request body."); return; }
    char buf[128];
    int num = 0;
    if (json_get_string(req->body, "userName", buf, sizeof buf)) {
        util_trim(buf);
        if (buf[0] == '\0') { send_error(res, 400, "Display name cannot be empty."); return; }
        util_copy(g_app.settings.user_name, sizeof g_app.settings.user_name, buf);
    }
    if (json_get_string(req->body, "userRole", buf, sizeof buf))
        util_copy(g_app.settings.user_role, sizeof g_app.settings.user_role, buf);
    if (json_get_int(req->body, "weekStart", &num))
        g_app.settings.week_start = (num == 0) ? 0 : 1;
    if (json_get_string(req->body, "defaultReminder", buf, sizeof buf) && buf[0])
        g_app.settings.default_reminder = task_reminder_from_name(buf, g_app.settings.default_reminder);
    if (json_get_int(req->body, "urgentThreshold", &num) && num >= 40 && num <= 100)
        g_app.settings.urgent_threshold = num;
    if (json_get_int(req->body, "showCompleted", &num))
        g_app.settings.show_completed = num ? 1 : 0;
    else if (json_get_bool(req->body, "showCompleted", &num))
        g_app.settings.show_completed = num;

    storage_save_settings(&g_app);
    app_recalculate(&g_app);
    handle_settings_get(res);
}

static void handle_reset_data(const HttpRequest *req, HttpResponse *res)
{
    (void)req;
    if (!seed_demo_data(&g_app)) {
        send_error(res, 500, "Could not write the sample dataset.");
        return;
    }
    JsonWriter w;
    jw_init(&w);
    jw_obj(&w);
    jw_key(&w, "ok"); jw_bool(&w, 1);
    jw_key(&w, "message"); jw_str(&w, "Sample dataset restored.");
    jw_obj_end(&w);
    send_json(res, 200, &w);
}

/* ------------------------------------------------------------------ */
/* Static files                                                        */
/* ------------------------------------------------------------------ */

static const char *content_type_for(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (util_ieq(dot, ".html")) return "text/html; charset=utf-8";
    if (util_ieq(dot, ".css")) return "text/css; charset=utf-8";
    if (util_ieq(dot, ".js")) return "application/javascript; charset=utf-8";
    if (util_ieq(dot, ".json")) return "application/json; charset=utf-8";
    if (util_ieq(dot, ".svg")) return "image/svg+xml";
    if (util_ieq(dot, ".png")) return "image/png";
    if (util_ieq(dot, ".ico")) return "image/x-icon";
    return "application/octet-stream";
}

static void serve_static(const HttpRequest *req, HttpResponse *res)
{
    if (strcmp(req->method, "GET") != 0) {
        send_error(res, 405, "Method not allowed.");
        return;
    }
    char rel[512];
    if (strcmp(req->path, "/") == 0) util_copy(rel, sizeof rel, "index.html");
    else util_copy(rel, sizeof rel, req->path + 1);

    if (strstr(rel, "..") || rel[0] == '/') {
        send_error(res, 404, "Not found.");
        return;
    }
    char full[1024];
    snprintf(full, sizeof full, "%s/%s", g_static_dir, rel);

    FILE *f = fopen(full, "rb");
    if (!f) {
        snprintf(full, sizeof full, "%s/%s", g_exe_dir, rel);
        f = fopen(full, "rb");
    }
    if (!f) {
        res->status = 404;
        util_copy(res->content_type, sizeof res->content_type, "text/html; charset=utf-8");
        const char *msg = "<!doctype html><meta charset=\"utf-8\"><title>Not found</title>"
                          "<body style=\"font-family:system-ui;padding:48px\">"
                          "<h1>404 &middot; File not found</h1>"
                          "<p>The page you requested is not part of this build.</p>"
                          "<p><a href=\"/\">Back to the application</a></p></body>";
        http_reply(res, 404, "text/html; charset=utf-8", msg, strlen(msg));
        return;
    }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); send_error(res, 500, "Cannot read file."); return; }
    long size = ftell(f);
    if (size < 0) { fclose(f); send_error(res, 500, "Cannot read file."); return; }
    rewind(f);
    char *buf = (char *)malloc((size_t)size + 1);
    if (!buf) { fclose(f); send_error(res, 500, "Out of memory."); return; }
    size_t got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    buf[got] = '\0';
    res->status = 200;
    util_copy(res->content_type, sizeof res->content_type, content_type_for(full));
    res->body = buf;
    res->body_len = got;
    snprintf(res->extra_headers, sizeof res->extra_headers,
             "Cache-Control: no-cache\r\n");
}

/* ------------------------------------------------------------------ */
/* Router                                                              */
/* ------------------------------------------------------------------ */

static void handle_request(const HttpRequest *req, HttpResponse *res, void *ctx)
{
    (void)ctx;
    const char *path = req->path;

    if (strncmp(path, "/api/", 5) != 0) {
        serve_static(req, res);
        return;
    }

    int post = strcmp(req->method, "POST") == 0;
    int get = strcmp(req->method, "GET") == 0;
    int put = strcmp(req->method, "PUT") == 0;
    int del = strcmp(req->method, "DELETE") == 0;

    /* Public endpoints */
    if (strcmp(path, "/api/login") == 0) {
        if (!post) { send_error(res, 405, "Use POST for login."); return; }
        handle_login(req, res);
        return;
    }
    if (strcmp(path, "/api/session") == 0) {
        handle_session(req, res);
        return;
    }
    if (strcmp(path, "/api/meta") == 0) {
        handle_meta(req, res);       /* public: needed to render the login screen */
        return;
    }

    /* Everything below requires a live session. */
    if (!auth_validate(session_token(req))) {
        send_error(res, 401, "Session expired. Please sign in again.");
        return;
    }

    if (strcmp(path, "/api/logout") == 0 && post) {
        auth_logout(session_token(req));
        JsonWriter w;
        jw_init(&w);
        jw_obj(&w);
        jw_key(&w, "ok"); jw_bool(&w, 1);
        jw_obj_end(&w);
        send_json(res, 200, &w);
        return;
    }
    if (strcmp(path, "/api/dashboard") == 0 && get) { handle_dashboard(req, res); return; }
    if (strcmp(path, "/api/tasks") == 0) {
        if (get) handle_tasks_list(req, res);
        else if (post) handle_task_create(req, res);
        else send_error(res, 405, "Method not allowed.");
        return;
    }
    if (strcmp(path, "/api/missed") == 0 && get) { handle_missed(req, res); return; }
    if (strcmp(path, "/api/history") == 0 && get) { handle_history(req, res); return; }
    if (strcmp(path, "/api/forgotten") == 0 && get) { handle_forgotten(req, res); return; }
    if (strcmp(path, "/api/priority") == 0 && get) { handle_priority(req, res); return; }
    if (strcmp(path, "/api/reports") == 0 && get) { handle_reports(req, res); return; }
    if (strcmp(path, "/api/export") == 0 && get) { handle_export(req, res); return; }
    if (strcmp(path, "/api/settings") == 0) {
        if (get) handle_settings_get(res);
        else if (put) handle_settings_put(req, res);
        else send_error(res, 405, "Method not allowed.");
        return;
    }
    if (strcmp(path, "/api/data/reset") == 0 && post) { handle_reset_data(req, res); return; }

    /* /api/tasks/<id>[/action] */
    int id = 0;
    char action[32] = "";
    if (sscanf(path, "/api/tasks/%d/%31s", &id, action) == 2) {
        if (!post) { send_error(res, 405, "Use POST for task actions."); return; }
        handle_task_action(res, id, action, req);
        return;
    }
    if (sscanf(path, "/api/tasks/%d", &id) == 1) {
        if (get) handle_task_detail(req, res, id);
        else if (put) handle_task_update(req, res, id);
        else if (del) handle_task_delete(res, id);
        else send_error(res, 405, "Method not allowed.");
        return;
    }

    send_error(res, 404, "Unknown API endpoint.");
}

/* ------------------------------------------------------------------ */
/* Self test (documentation + verification helper)                     */
/* ------------------------------------------------------------------ */

static int run_selftest(void)
{
    int failures = 0;
    char hash[65];
    sha256_hex("abc", 3, hash);
    printf("SHA-256(\"abc\") = %s\n", hash);
    if (strcmp(hash, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") != 0) {
        printf("  FAIL: expected ba7816bf...f20015ad\n");
        failures++;
    } else {
        printf("  OK\n");
    }

    const char *dates[3] = {"2026-12-02", "2000-02-29", "1970-01-01"};
    for (int i = 0; i < 3; i++) {
        char back[DATE_LEN];
        date_from_days(date_to_days(dates[i]), back);
        printf("round-trip %s -> %s %s\n", dates[i], back,
               strcmp(dates[i], back) == 0 ? "OK" : "FAIL");
        if (strcmp(dates[i], back) != 0) failures++;
    }
    printf("2026-12-02 is a %s\n", date_day_name(date_day_of_week("2026-12-02")));
    if (date_day_of_week("2026-12-02") != 3) { printf("  FAIL: expected Wednesday\n"); failures++; }
    printf("date_is_valid(\"2026-02-30\") = %d (expect 0)\n", date_is_valid("2026-02-30"));
    if (date_is_valid("2026-02-30")) failures++;

    /* Priority examples */
    printf("\nPriority formula check\n");
    Task sample;
    memset(&sample, 0, sizeof sample);
    sample.importance = IMP_HIGH;
    sample.times_missed = 3;
    date_today(sample.due_date);
    date_today(sample.created_on);
    sample.status = ST_PENDING;
    PriorityParts p = priority_compute(&sample);
    printf("  High importance, 3 misses, due today, created today:\n");
    printf("    importance=%d missed=%d urgency=%d age=%d -> score=%d (%s)\n",
           p.importance, p.missed, p.urgency, p.age, p.score, priority_class(p.score));
    /* 0.4*75 + 0.3*83 + 0.2*96 + 0.1*0 = 74.1 -> 74 */
    int expected = 74;
    printf("    expected %d -> %s\n", expected, p.score == expected ? "OK" : "FAIL");
    if (p.score != expected) failures++;

    printf("\n%s (%d failure%s)\n", failures == 0 ? "ALL CHECKS PASSED" : "CHECKS FAILED",
           failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}

/* ------------------------------------------------------------------ */
/* Entry point                                                         */
/* ------------------------------------------------------------------ */

static void usage(const char *argv0)
{
    printf("Daily Life Forgotten Task Detector (DLFTD) v1.0.0\n\n");
    printf("Usage: %s [options]\n", argv0);
    printf("  --port N        HTTP port to listen on (default 8080)\n");
    printf("  --data DIR      data directory for .dat files (default data)\n");
    printf("  --static DIR    frontend directory (default frontend)\n");
    printf("  --seed          write the sample dataset and exit\n");
    printf("  --selftest      run hashing/date/priority checks and exit\n");
    printf("  --help          show this message\n");
}

int main(int argc, char **argv)
{
    int port = 8080;
    const char *data_dir = "data";
    int do_seed = 0, do_selftest = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) port = atoi(argv[++i]);
        else if (strcmp(argv[i], "--data") == 0 && i + 1 < argc) data_dir = argv[++i];
        else if (strcmp(argv[i], "--static") == 0 && i + 1 < argc)
            util_copy(g_static_dir, sizeof g_static_dir, argv[++i]);
        else if (strcmp(argv[i], "--seed") == 0) do_seed = 1;
        else if (strcmp(argv[i], "--selftest") == 0) do_selftest = 1;
        else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            usage(argv[0]);
            return 2;
        }
    }
    if (port < 1 || port > 65535) {
        fprintf(stderr, "Invalid port %d\n", port);
        return 2;
    }

    app_init(&g_app, data_dir);
    storage_load(&g_app);
    auth_init(g_app.data_dir);

    if (do_selftest) {
        int rc = run_selftest();
        app_free(&g_app);
        return rc;
    }
    if (do_seed) {
        int ok = seed_demo_data(&g_app);
        app_free(&g_app);
        return ok ? 0 : 1;
    }

    char err[256] = "";
    int fd = http_listen(port, err, sizeof err);
    if (fd < 0) {
        fprintf(stderr, "Cannot start server: %s\n", err);
        app_free(&g_app);
        return 1;
    }

    printf("\n  Daily Life Forgotten Task Detector\n");
    printf("  ------------------------------------------------\n");
    printf("  Server   : http://localhost:%d\n", port);
    printf("  Frontend : %s/\n", g_static_dir);
    printf("  Data     : %s/  (%d tasks, %d history events)\n",
           g_app.data_dir, task_count(g_app.tasks), g_app.history.count);
    printf("  Account  : %s / %s  (demo login, hashed locally)\n", DEFAULT_USER, DEFAULT_PASS);
    if (g_app.recovered)
        printf("  Notice   : a corrupt data file was rebuilt (backup kept as *.bak)\n");
    printf("  Stop     : Ctrl+C\n\n");
    fflush(stdout);

    http_serve_forever(fd, handle_request, &g_app);

    app_free(&g_app);
    return 0;
}
