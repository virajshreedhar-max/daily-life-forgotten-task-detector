#ifndef AUTH_H
#define AUTH_H

#include <stddef.h>

#define SESSION_COUNT 16
#define DEFAULT_USER "student"
#define DEFAULT_PASS "task123"

/* Loads users.dat (creating the demo account on first run). */
int auth_init(const char *data_dir);

int auth_has_account(void);
int auth_login(const char *username, const char *password, char token[65]);
void auth_logout(const char *token);
int auth_validate(const char *token);        /* returns 1 for a live session */
void auth_username(char *out, size_t outsz);

#endif /* AUTH_H */
