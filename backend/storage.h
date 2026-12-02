#ifndef STORAGE_H
#define STORAGE_H

#include "task.h"

#define DATA_DIR_MAX 256

/* Application state: the in-memory mirror of the .dat files. */
typedef struct {
    Task *tasks;             /* head of the singly linked list        */
    History history;         /* dynamically grown history array       */
    Settings settings;
    int next_id;             /* next free task id (no duplicates)     */
    char data_dir[DATA_DIR_MAX];
    char status_msg[256];    /* last storage message for the UI       */
    int recovered;           /* a corrupt file was rebuilt            */
    int loaded_tasks;
} App;

void app_init(App *app, const char *data_dir);
void app_free(App *app);
void app_default_settings(Settings *s);
void app_recalculate(App *app);

int storage_load(App *app);
int storage_save_tasks(App *app);
int storage_save_history(App *app);
int storage_save_settings(App *app);
int storage_save_all(App *app);
void storage_path(const App *app, const char *name, char *out, size_t outsz);

#endif /* STORAGE_H */
