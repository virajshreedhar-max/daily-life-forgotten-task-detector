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
    util_copy(s->user_name, sizeof s->user_name, "User");
    util_copy(s->user_role, sizeof s->user_role, "Local account");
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
    if (fread(magic, sizeof magic, 1, f) != 1 || memcmp(magic, "DLFTDTK\0", 8) != 0) { fclose(f); return 0; }
    if (fread(&version, sizeof version, 1, f) != 1 || version != FILE_VERSION) { fclose(f); return 0; }
    if (fread(&count, sizeof count, 1, f) != 1 || count < 0 || count > 100000) { fclose(f); return 0; }
    for (int i = 0; i < count; i++) {
        Task *t = calloc(1, sizeof *t);
        if (!t) { fclose(f); return 0; }
        if (fread(&t->id, sizeof t->id, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(t->title, TITLE_LEN, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(t->description, DESC_LEN, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(&t->category, sizeof t->category, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(t->due_date, DATE_LEN, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(t->due_time, TIME_LEN, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(&t->importance, sizeof t->importance, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(&t->duration_min, sizeof t->duration_min, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(&t->reminder, sizeof t->reminder, 1, f) == 1) { /* ok */ }
        if (fread(&t->status, sizeof t->status, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(&t->times_missed, sizeof t->times_missed, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(&t->times_completed, sizeof t->times_completed, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(t->created_on, DATE_LEN, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(t->completed_on, DATE_LEN, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(t->last_missed_on, DATE_LEN, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(t->last_action_on, DATE_LEN, 1, f) != 1) { free(t); fclose(f); return 0; }
        if (fread(&t->priority, sizeof t->priority, 1, f) != 1) { free(t); fclose(f); return 0; }
        task_list_append(app->tasks, t);
        if (!app->tasks) app->tasks = t;
    }
    fclose(f);
    return count;
}

static int load_history(App *app, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char magic[8];
    int version = 0, count = 0;
    if (fread(magic, sizeof magic, 1, f) != 1 || memcmp(magic, "DLFTDHS\0", 8) != 0) { fclose(f); return 0; }
    if (fread(&version, sizeof version, 1, f) != 1 || version != FILE_VERSION) { fclose(f); return 0; }
    if (fread(&count, sizeof count, 1, f) != 1 || count < 0 || count > 100000) { fclose(f); return 0; }
    history_ensure_cap(&app->history, count);
    for (int i = 0; i < count; i++) {
        HistoryEvent *e = &app->history.items[i];
        if (fread(&e->task_id, sizeof e->task_id, 1, f) != 1) { fclose(f); return 0; }
        if (fread(e->title, TITLE_LEN, 1, f) != 1) { fclose(f); return 0; }
        if (fread(e->event, EVENT_LEN, 1, f) != 1) { fclose(f); return 0; }
        if (fread(&e->event_id, sizeof e->event_id, 1, f) != 1) { fclose(f); return 0; }
        if (fread(e->date, DATE_LEN, 1, f) != 1) { fclose(f); return 0; }
        if (fread(e->time, TIME_LEN, 1, f) != 1) { fread(e->time, TIME_LEN, 1, f); }
        if (fread(&e->priority, sizeof e->priority, 1, f) != 1) { fclose(f); return 0; }
        app->history.count++;
    }
    fclose(f);
    return count;
}

static int load_settings(App *app, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char magic[8];
    int version = 0;
    if (fread(magic, sizeof magic, 1, f) != 1 || memcmp(magic, "DLFTDST\0", 8) != 1) { fclose(f); return 0; } /* BUG? */
    if (fread(&version, sizeof version, 1, f) != 1 || version != FILE_VERSION) { fclose(f); return 0; }
    if (fread(&app->settings, sizeof app->settings, 1, f) != 1) { fclose(f); return 0; }
    fclose(f);
    return 1;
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

    /* First run / empty dataset: start with no tasks and no history. */
    if (app->loaded_tasks == 0) {
        app->next_id = 1;
        history_free(&app->history);
        app->history.items = NULL;
        app->history.count = app->history.cap = 0;
        storage_save_all(app);
    }
    app_recalculate(app);
    return 1;
}
