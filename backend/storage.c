#define _POSIX_C_SOURCE 200809L

#include "storage.h"
#include "priority.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

/*
 * ------------------------------------------------------------------
 * Binary file storage
 * ------------------------------------------------------------------
 * Each file starts with a small header:
 *
 *      char magic[8];   "DLFTDTK" / "DLFTDHS" / "DLFTDST"
 *      int  version;    format version (1)
 *      int  count;      number of records that follow
 *
 * Records are written field by field (never as a raw struct) so the on-disk
 * layout is independent of compiler padding and stays readable by other
 * builds.  A header that does not validate is treated as corruption: the bad
 * file is renamed to *.bak and the application starts with a clean file
 * instead of crashing.
 * ------------------------------------------------------------------
 */

#define FILE_VERSION 1

void storage_path(const App *app, const char *name, char *out, size_t outsz)
{
    snprintf(out, outsz, "%s/%s", app->data_dir[0] ? app->data_dir : ".", name);
}

void app_default_settings(Settings *s)
{
    if (!s) return;
    memset(s, 0, sizeof *s);
    util_copy(s->user_name, sizeof s->user_name, "Aarav Sharma");
    util_copy(s->user_role, sizeof s->user_role, "MCA Student");
    s->week_start = 1;            /* Monday */
    s->default_reminder = REM_1D;
    s->urgent_threshold = 80;
    s->show_completed = 1;
}

void app_init(App *app, const char *data_dir)
{
    memset(app, 0, sizeof *app);
    util_copy(app->data_dir, sizeof app->data_dir, data_dir && data_dir[0] ? data_dir : "data");
    app_default_settings(&app->settings);
    app->next_id = 1;
    app->history.items = NULL;
    app->history.count = app->history.cap = 0;
}

void app_free(App *app)
{
    if (!app) return;
    task_list_free(app->tasks);
    app->tasks = NULL;
    history_free(&app->history);
}

void app_recalculate(App *app)
{
    if (!app) return;
    priority_recalculate(app->tasks);
    int next = task_next_id(app->tasks);
    if (next > app->next_id) app->next_id = next;
}

/* Move an unreadable file aside so the data is never silently destroyed. */
static void backup_corrupt(const char *path)
{
    char bak[512];
    snprintf(bak, sizeof bak, "%s.bak", path);
    remove(bak);
    if (rename(path, bak) == 0)
        fprintf(stderr, "[storage] %s was invalid; previous copy kept as %s\n", path, bak);
}

static int ensure_dir(const char *dir)
{
    struct stat st;
    if (stat(dir, &st) == 0) return S_ISDIR(st.st_mode) ? 1 : 0;
    if (mkdir(dir, 0775) == 0) return 1;
    if (errno == EEXIST) return 1;
    fprintf(stderr, "[storage] cannot create data directory %s: %s\n", dir, strerror(errno));
    return 0;
}

/* ------------------------------ tasks ------------------------------ */

static int write_tasks(App *app, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        snprintf(app->status_msg, sizeof app->status_msg, "Cannot write %s: %s", path, strerror(errno));
        return 0;
    }
    char magic[8] = {'D', 'L', 'F', 'T', 'D', 'T', 'K', 0};
    int version = FILE_VERSION;
    int count = task_count(app->tasks);
    int ok = 1;
    ok &= fwrite(magic, sizeof magic, 1, f) == 1;
    ok &= fwrite(&version, sizeof version, 1, f) == 1;
    ok &= fwrite(&count, sizeof count, 1, f) == 1;

    for (Task *t = app->tasks; t && ok; t = t->next) {
        ok &= fwrite(&t->id, sizeof t->id, 1, f) == 1;
        ok &= fwrite(t->title, TITLE_LEN, 1, f) == 1;
        ok &= fwrite(t->description, DESC_LEN, 1, f) == 1;
        ok &= fwrite(&t->category, sizeof t->category, 1, f) == 1;
        ok &= fwrite(t->due_date, DATE_LEN, 1, f) == 1;
        ok &= fwrite(t->due_time, TIME_LEN, 1, f) == 1;
        ok &= fwrite(&t->importance, sizeof t->importance, 1, f) == 1;
        ok &= fwrite(&t->duration_min, sizeof t->duration_min, 1, f) == 1;
        ok &= fwrite(&t->reminder, sizeof t->reminder, 1, f) == 1;
        ok &= fwrite(&t->status, sizeof t->status, 1, f) == 1;
        ok &= fwrite(&t->times_missed, sizeof t->times_missed, 1, f) == 1;
        ok &= fwrite(&t->times_completed, sizeof t->times_completed, 1, f) == 1;
        ok &= fwrite(t->created_on, DATE_LEN, 1, f) == 1;
        ok &= fwrite(t->completed_on, DATE_LEN, 1, f) == 1;
        ok &= fwrite(t->last_missed_on, DATE_LEN, 1, f) == 1;
        ok &= fwrite(t->last_action_on, DATE_LEN, 1, f) == 1;
        ok &= fwrite(&t->priority, sizeof t->priority, 1, f) == 1;
    }
    if (fclose(f) != 0) ok = 0;
    if (!ok)
        snprintf(app->status_msg, sizeof app->status_msg, "Write error on %s", path);
    return ok;
}

static int load_tasks(App *app, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0; /* missing file: caller starts empty */
    char magic[8];
    int version = 0, count = 0;
    if (fread(magic, sizeof magic, 1, f) != 1 ||
        fread(&version, sizeof version, 1, f) != 1 ||
        fread(&count, sizeof count, 1, f) != 1 ||
        memcmp(magic, "DLFTDTK", 7) != 0 || version != FILE_VERSION || count < 0 || count > 100000) {
        fclose(f);
        backup_corrupt(path);
        app->recovered = 1;
        return 0;
    }
    int loaded = 0;
    for (int i = 0; i < count; i++) {
        Task *t = (Task *)calloc(1, sizeof(Task));
        if (!t) { fclose(f); snprintf(app->status_msg, sizeof app->status_msg, "Out of memory while loading tasks"); return loaded; }
        int ok = 1;
        ok &= fread(&t->id, sizeof t->id, 1, f) == 1;
        ok &= fread(t->title, TITLE_LEN, 1, f) == 1;
        ok &= fread(t->description, DESC_LEN, 1, f) == 1;
        ok &= fread(&t->category, sizeof t->category, 1, f) == 1;
        ok &= fread(t->due_date, DATE_LEN, 1, f) == 1;
        ok &= fread(t->due_time, TIME_LEN, 1, f) == 1;
        ok &= fread(&t->importance, sizeof t->importance, 1, f) == 1;
        ok &= fread(&t->duration_min, sizeof t->duration_min, 1, f) == 1;
        ok &= fread(&t->reminder, sizeof t->reminder, 1, f) == 1;
        ok &= fread(&t->status, sizeof t->status, 1, f) == 1;
        ok &= fread(&t->times_missed, sizeof t->times_missed, 1, f) == 1;
        ok &= fread(&t->times_completed, sizeof t->times_completed, 1, f) == 1;
        ok &= fread(t->created_on, DATE_LEN, 1, f) == 1;
        ok &= fread(t->completed_on, DATE_LEN, 1, f) == 1;
        ok &= fread(t->last_missed_on, DATE_LEN, 1, f) == 1;
        ok &= fread(t->last_action_on, DATE_LEN, 1, f) == 1;
        ok &= fread(&t->priority, sizeof t->priority, 1, f) == 1;
        if (!ok) {
            free(t);
            fclose(f);
            backup_corrupt(path);
            task_list_free(app->tasks);
            app->tasks = NULL;
            app->recovered = 1;
            return 0;
        }
        /* sanitise values that could have been hand-edited */
        t->title[TITLE_LEN - 1] = '\0';
        t->description[DESC_LEN - 1] = '\0';
        t->due_date[DATE_LEN - 1] = '\0';
        t->due_time[TIME_LEN - 1] = '\0';
        t->created_on[DATE_LEN - 1] = '\0';
        t->completed_on[DATE_LEN - 1] = '\0';
        t->last_missed_on[DATE_LEN - 1] = '\0';
        t->last_action_on[DATE_LEN - 1] = '\0';
        if (!date_is_valid(t->due_date)) date_today(t->due_date);
        if (!time_is_valid(t->due_time)) util_copy(t->due_time, TIME_LEN, "18:00");
        if (!date_is_valid(t->created_on)) date_today(t->created_on);
        if (t->category < 0 || t->category > CAT_OTHER) t->category = CAT_OTHER;
        if (t->importance < IMP_LOW || t->importance > IMP_CRITICAL) t->importance = IMP_MEDIUM;
        if (t->status < ST_PENDING || t->status > ST_RESCHEDULED) t->status = ST_PENDING;
        if (t->times_missed < 0) t->times_missed = 0;
        if (t->times_completed < 0) t->times_completed = 0;
        if (t->duration_min <= 0) t->duration_min = 15;
        t->next = NULL;
        task_append(&app->tasks, t);
        loaded++;
    }
    fclose(f);
    app->loaded_tasks = loaded;
    return loaded;
}

/* ----------------------------- history ----------------------------- */

static int write_history(App *app, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        snprintf(app->status_msg, sizeof app->status_msg, "Cannot write %s: %s", path, strerror(errno));
        return 0;
    }
    char magic[8] = {'D', 'L', 'F', 'T', 'D', 'H', 'S', 0};
    int version = FILE_VERSION;
    int count = app->history.count;
    int ok = 1;
    ok &= fwrite(magic, sizeof magic, 1, f) == 1;
    ok &= fwrite(&version, sizeof version, 1, f) == 1;
    ok &= fwrite(&count, sizeof count, 1, f) == 1;
    for (int i = 0; i < app->history.count && ok; i++) {
        const HistoryEvent *e = &app->history.items[i];
        ok &= fwrite(&e->task_id, sizeof e->task_id, 1, f) == 1;
        ok &= fwrite(e->title, TITLE_LEN, 1, f) == 1;
        ok &= fwrite(&e->event, sizeof e->event, 1, f) == 1;
        ok &= fwrite(e->date, DATE_LEN, 1, f) == 1;
        ok &= fwrite(e->time, TIME_LEN, 1, f) == 1;
        ok &= fwrite(&e->priority, sizeof e->priority, 1, f) == 1;
    }
    if (fclose(f) != 0) ok = 0;
    return ok;
}

static int load_history(App *app, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char magic[8];
    int version = 0, count = 0;
    if (fread(magic, sizeof magic, 1, f) != 1 ||
        fread(&version, sizeof version, 1, f) != 1 ||
        fread(&count, sizeof count, 1, f) != 1 ||
        memcmp(magic, "DLFTDHS", 7) != 0 || version != FILE_VERSION || count < 0 || count > 500000) {
        fclose(f);
        backup_corrupt(path);
        app->recovered = 1;
        return 0;
    }
    for (int i = 0; i < count; i++) {
        HistoryEvent e;
        memset(&e, 0, sizeof e);
        int ok = 1;
        ok &= fread(&e.task_id, sizeof e.task_id, 1, f) == 1;
        ok &= fread(e.title, TITLE_LEN, 1, f) == 1;
        ok &= fread(&e.event, sizeof e.event, 1, f) == 1;
        ok &= fread(e.date, DATE_LEN, 1, f) == 1;
        ok &= fread(e.time, TIME_LEN, 1, f) == 1;
        ok &= fread(&e.priority, sizeof e.priority, 1, f) == 1;
        if (!ok) {
            fclose(f);
            backup_corrupt(path);
            history_free(&app->history);
            app->recovered = 1;
            return 0;
        }
        e.title[TITLE_LEN - 1] = '\0';
        e.date[DATE_LEN - 1] = '\0';
        e.time[TIME_LEN - 1] = '\0';
        history_add(&app->history, e.task_id, e.title, e.event, e.date, e.time, e.priority);
    }
    fclose(f);
    return count;
}

/* ---------------------------- settings ----------------------------- */

static int write_settings(App *app, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    char magic[8] = {'D', 'L', 'F', 'T', 'D', 'S', 'T', 0};
    int version = FILE_VERSION;
    int ok = 1;
    ok &= fwrite(magic, sizeof magic, 1, f) == 1;
    ok &= fwrite(&version, sizeof version, 1, f) == 1;
    ok &= fwrite(app->settings.user_name, 64, 1, f) == 1;
    ok &= fwrite(app->settings.user_role, 64, 1, f) == 1;
    ok &= fwrite(&app->settings.week_start, sizeof app->settings.week_start, 1, f) == 1;
    ok &= fwrite(&app->settings.default_reminder, sizeof app->settings.default_reminder, 1, f) == 1;
    ok &= fwrite(&app->settings.urgent_threshold, sizeof app->settings.urgent_threshold, 1, f) == 1;
    ok &= fwrite(&app->settings.show_completed, sizeof app->settings.show_completed, 1, f) == 1;
    if (fclose(f) != 0) ok = 0;
    return ok;
}

static int load_settings(App *app, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char magic[8];
    int version = 0;
    Settings s;
    app_default_settings(&s);
    int ok = 1;
    ok &= fread(magic, sizeof magic, 1, f) == 1;
    ok &= fread(&version, sizeof version, 1, f) == 1;
    ok &= memcmp(magic, "DLFTDST", 7) == 0;
    ok &= version == FILE_VERSION;
    if (ok) {
        ok &= fread(s.user_name, 64, 1, f) == 1;
        ok &= fread(s.user_role, 64, 1, f) == 1;
        ok &= fread(&s.week_start, sizeof s.week_start, 1, f) == 1;
        ok &= fread(&s.default_reminder, sizeof s.default_reminder, 1, f) == 1;
        ok &= fread(&s.urgent_threshold, sizeof s.urgent_threshold, 1, f) == 1;
        ok &= fread(&s.show_completed, sizeof s.show_completed, 1, f) == 1;
    }
    fclose(f);
    if (!ok) {
        backup_corrupt(path);
        app->recovered = 1;
        return 0;
    }
    s.user_name[63] = '\0';
    s.user_role[63] = '\0';
    if (s.week_start != 0 && s.week_start != 1) s.week_start = 1;
    if (s.default_reminder < REM_NONE || s.default_reminder > REM_1W) s.default_reminder = REM_1D;
    if (s.urgent_threshold < 40 || s.urgent_threshold > 100) s.urgent_threshold = 80;
    s.show_completed = s.show_completed ? 1 : 0;
    app->settings = s;
    return 1;
}

/* ------------------------------ public ----------------------------- */

int storage_save_tasks(App *app)
{
    char path[512];
    storage_path(app, "tasks.dat", path, sizeof path);
    return write_tasks(app, path);
}

int storage_save_history(App *app)
{
    char path[512];
    storage_path(app, "history.dat", path, sizeof path);
    return write_history(app, path);
}

int storage_save_settings(App *app)
{
    char path[512];
    storage_path(app, "settings.dat", path, sizeof path);
    return write_settings(app, path);
}

int storage_save_all(App *app)
{
    int ok = storage_save_tasks(app);
    ok &= storage_save_history(app);
    ok &= storage_save_settings(app);
    return ok;
}

int storage_load(App *app)
{
    if (!ensure_dir(app->data_dir)) {
        snprintf(app->status_msg, sizeof app->status_msg,
                 "Data directory is not usable; records will not persist.");
        return 0;
    }
    char path[512];
    storage_path(app, "tasks.dat", path, sizeof path);
    app->loaded_tasks = load_tasks(app, path);
    storage_path(app, "history.dat", path, sizeof path);
    load_history(app, path);
    storage_path(app, "settings.dat", path, sizeof path);
    load_settings(app, path);

    /* First run: create the files so the folder is never empty. */
    if (app->loaded_tasks == 0) {
        app->next_id = 1;
        storage_save_all(app);
    }
    app_recalculate(app);
    return 1;
}
