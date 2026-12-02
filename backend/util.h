#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>

#define DATE_LEN 11  /* "YYYY-MM-DD" + NUL */
#define TIME_LEN 6   /* "HH:MM" + NUL    */

/* ---------- strings ---------- */
void util_copy(char *dst, size_t dstsz, const char *src);
void util_trim(char *s);
void util_lower(char *dst, size_t dstsz, const char *src);
int  util_ieq(const char *a, const char *b);
int  util_icontains(const char *haystack, const char *needle);
void util_url_decode(const char *src, char *dst, size_t dstsz);

/* ---------- dates (proleptic Gregorian, Howard Hinnant's algorithms) ---------- */
int  date_is_valid(const char *date);      /* strictly "YYYY-MM-DD", real calendar date */
int  time_is_valid(const char *time);      /* strictly "HH:MM", 24h clock              */
long date_to_days(const char *date);       /* days since 1970-01-01                    */
void date_from_days(long days, char *out); /* inverse of date_to_days                  */
void date_today(char *out);
int  date_diff(const char *from, const char *to); /* to - from, in days               */
int  date_add_days(const char *date, int days, char *out);
int  date_day_of_week(const char *date);   /* 0 = Sunday ... 6 = Saturday              */
const char *date_day_name(int dow);
const char *date_day_short(int dow);
const char *date_month_name(int month);
int  time_to_minutes(const char *time);

/* ---------- security ---------- */
void sha256_hex(const void *data, size_t len, char out[65]);
/* Salted, iterated SHA-256. Never stores plain text passwords. */
void password_hash(const char *salt, const char *password, char out[65]);
void random_hex(char *out, size_t hexchars);
int  secure_compare(const char *a, const char *b);

#endif /* UTIL_H */
