#define _POSIX_C_SOURCE 200809L

#include "auth.h"
#include "util.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

/*
 * Local account storage.
 *
 * users.dat layout (binary):
 *      magic "DLFTDUS" + version + username[64] + salt[33] + hash[65] + created[11]
 *
 * The password itself is never written.  A 16-byte random salt is generated
 * per account and the stored value is SHA-256 iterated 513 times over
 * salt|password|salt, which makes offline guessing deliberately expensive.
 *
 * Sessions live in memory only (a restart signs everyone out), each with a
 * 12-hour expiry and a 64-character random token.
 */

typedef struct {
    char username[64];
    char salt[33];
    char hash[65];
    char created_on[11];
} UserRecord;

typedef struct {
    char token[65];
    int active;
    time_t expires;
} Session;

static UserRecord g_user;
static int g_has_user = 0;
static char g_dir[256] = "data";
static Session g_sessions[SESSION_COUNT];

static void user_path(char *out, size_t n)
{
    snprintf(out, n, "%s/users.dat", g_dir);
}

static int load_user(void)
{
    char path[512];
    user_path(path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char magic[8];
    int version = 0;
    UserRecord u;
    memset(&u, 0, sizeof u);
    int ok = 1;
    ok &= fread(magic, sizeof magic, 1, f) == 1;
    ok &= fread(&version, sizeof version, 1, f) == 1;
    ok &= memcmp(magic, "DLFTDUS", 7) == 0 && version == 1;
    if (ok) {
        ok &= fread(u.username, sizeof u.username, 1, f) == 1;
        ok &= fread(u.salt, sizeof u.salt, 1, f) == 1;
        ok &= fread(u.hash, sizeof u.hash, 1, f) == 1;
        ok &= fread(u.created_on, sizeof u.created_on, 1, f) == 1;
    }
    fclose(f);
    if (!ok) return 0;
    u.username[63] = '\0';
    u.salt[32] = '\0';
    u.hash[64] = '\0';
    u.created_on[10] = '\0';
    g_user = u;
    g_has_user = 1;
    return 1;
}

static int save_user(void)
{
    char path[512];
    user_path(path, sizeof path);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    char magic[8] = {'D', 'L', 'F', 'T', 'D', 'U', 'S', 0};
    int version = 1;
    int ok = 1;
    ok &= fwrite(magic, sizeof magic, 1, f) == 1;
    ok &= fwrite(&version, sizeof version, 1, f) == 1;
    ok &= fwrite(g_user.username, sizeof g_user.username, 1, f) == 1;
    ok &= fwrite(g_user.salt, sizeof g_user.salt, 1, f) == 1;
    ok &= fwrite(g_user.hash, sizeof g_user.hash, 1, f) == 1;
    ok &= fwrite(g_user.created_on, sizeof g_user.created_on, 1, f) == 1;
    if (fclose(f) != 0) ok = 0;
    return ok;
}

int auth_init(const char *data_dir)
{
    if (data_dir && data_dir[0]) util_copy(g_dir, sizeof g_dir, data_dir);
    memset(g_sessions, 0, sizeof g_sessions);
    g_has_user = 0;
    if (load_user()) return 1;

    /* First run: create the documented demo account with a fresh salt. */
    memset(&g_user, 0, sizeof g_user);
    util_copy(g_user.username, sizeof g_user.username, DEFAULT_USER);
    random_hex(g_user.salt, 32);
    password_hash(g_user.salt, DEFAULT_PASS, g_user.hash);
    date_today(g_user.created_on);
    g_has_user = 1;
    if (!save_user()) {
        fprintf(stderr, "[auth] warning: could not write users.dat; the account will not persist.\n");
        return 0;
    }
    fprintf(stderr,
            "[auth] created local account '%s' with password '%s' (stored only as a salted hash)\n",
            DEFAULT_USER, DEFAULT_PASS);
    return 1;
}

int auth_has_account(void)
{
    return g_has_user;
}

static Session *session_by_token(const char *token)
{
    if (!token || !token[0]) return NULL;
    for (int i = 0; i < SESSION_COUNT; i++) {
        if (!g_sessions[i].active) continue;
        if (secure_compare(g_sessions[i].token, token)) return &g_sessions[i];
    }
    return NULL;
}

int auth_login(const char *username, const char *password, char token[65])
{
    if (!g_has_user || !username || !password) return 0;
    if (!util_ieq(username, g_user.username)) return 0;

    char computed[65];
    password_hash(g_user.salt, password, computed);
    if (!secure_compare(computed, g_user.hash)) return 0;

    /* Reuse a free slot, otherwise replace the oldest session. */
    Session *slot = NULL;
    for (int i = 0; i < SESSION_COUNT; i++) {
        if (!g_sessions[i].active) { slot = &g_sessions[i]; break; }
    }
    if (!slot) {
        slot = &g_sessions[0];
        for (int i = 1; i < SESSION_COUNT; i++)
            if (g_sessions[i].expires < slot->expires) slot = &g_sessions[i];
    }
    random_hex(slot->token, 64);
    slot->active = 1;
    slot->expires = time(NULL) + 12 * 3600;
    util_copy(token, 65, slot->token);
    return 1;
}

void auth_logout(const char *token)
{
    Session *s = session_by_token(token);
    if (s) {
        memset(s, 0, sizeof *s);
    }
}

int auth_validate(const char *token)
{
    Session *s = session_by_token(token);
    if (!s) return 0;
    if (time(NULL) > s->expires) {
        memset(s, 0, sizeof *s);
        return 0;
    }
    return 1;
}

void auth_username(char *out, size_t outsz)
{
    util_copy(out, outsz, g_has_user ? g_user.username : "");
}
