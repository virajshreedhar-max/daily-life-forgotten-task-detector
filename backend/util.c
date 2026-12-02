#define _POSIX_C_SOURCE 200809L

#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/* Strings                                                             */
/* ------------------------------------------------------------------ */

void util_copy(char *dst, size_t dstsz, const char *src)
{
    if (!dst || dstsz == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= dstsz) n = dstsz - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

void util_trim(char *s)
{
    if (!s) return;
    char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
}

void util_lower(char *dst, size_t dstsz, const char *src)
{
    if (!dst || dstsz == 0) return;
    size_t i = 0;
    if (src) {
        for (; src[i] && i + 1 < dstsz; i++)
            dst[i] = (char)tolower((unsigned char)src[i]);
    }
    dst[i] = '\0';
}

int util_ieq(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

int util_icontains(const char *haystack, const char *needle)
{
    if (!haystack || !needle) return 0;
    if (*needle == '\0') return 1;
    size_t nl = strlen(needle);
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i]))
            i++;
        if (i == nl) return 1;
    }
    return 0;
}

static int hexval(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void util_url_decode(const char *src, char *dst, size_t dstsz)
{
    size_t o = 0;
    if (!src || !dst || dstsz == 0) return;
    for (size_t i = 0; src[i] && o + 1 < dstsz; i++) {
        if (src[i] == '%' && src[i + 1] && src[i + 2]) {
            int hi = hexval((unsigned char)src[i + 1]);
            int lo = hexval((unsigned char)src[i + 2]);
            if (hi >= 0 && lo >= 0) {
                dst[o++] = (char)((hi << 4) | lo);
                i += 2;
                continue;
            }
        }
        dst[o++] = (src[i] == '+') ? ' ' : src[i];
    }
    dst[o] = '\0';
}

/* ------------------------------------------------------------------ */
/* Dates                                                               */
/* ------------------------------------------------------------------ */

static int is_leap(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static int month_days(int y, int m)
{
    static const int md[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 0;
    if (m == 2 && is_leap(y)) return 29;
    return md[m - 1];
}

int date_is_valid(const char *date)
{
    if (!date) return 0;
    size_t n = strlen(date);
    if (n != 10) return 0;
    if (date[4] != '-' || date[7] != '-') return 0;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) continue;
        if (!isdigit((unsigned char)date[i])) return 0;
    }
    int y = (date[0] - '0') * 1000 + (date[1] - '0') * 100 + (date[2] - '0') * 10 + (date[3] - '0');
    int m = (date[5] - '0') * 10 + (date[6] - '0');
    int d = (date[8] - '0') * 10 + (date[9] - '0');
    if (y < 1970 || y > 2999) return 0;
    if (m < 1 || m > 12) return 0;
    if (d < 1 || d > month_days(y, m)) return 0;
    return 1;
}

int time_is_valid(const char *t)
{
    if (!t) return 0;
    if (strlen(t) != 5 || t[2] != ':') return 0;
    for (int i = 0; i < 5; i++) {
        if (i == 2) continue;
        if (!isdigit((unsigned char)t[i])) return 0;
    }
    int h = (t[0] - '0') * 10 + (t[1] - '0');
    int m = (t[3] - '0') * 10 + (t[4] - '0');
    return h >= 0 && h <= 23 && m >= 0 && m <= 59;
}

long date_to_days(const char *date)
{
    int y = (date[0] - '0') * 1000 + (date[1] - '0') * 100 + (date[2] - '0') * 10 + (date[3] - '0');
    int m = (date[5] - '0') * 10 + (date[6] - '0');
    int d = (date[8] - '0') * 10 + (date[9] - '0');
    y -= (m <= 2);
    long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097L + (long)doe - 719468L;
}

void date_from_days(long z, char *out)
{
    if (!out) return;
    z += 719468L;
    long era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long y = (long)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned d = doy - (153 * mp + 2) / 5 + 1;
    unsigned m = mp + (mp < 10 ? 3 : (unsigned)-9);
    y += (m <= 2);
    if (y < 0) y = 0;
    if (y > 9999) y = 9999;
    int year = (int)y;
    /* Built digit by digit: always exactly DATE_LEN bytes, no truncation. */
    out[0] = (char)('0' + (year / 1000) % 10);
    out[1] = (char)('0' + (year / 100) % 10);
    out[2] = (char)('0' + (year / 10) % 10);
    out[3] = (char)('0' + year % 10);
    out[4] = '-';
    out[5] = (char)('0' + (m / 10) % 10);
    out[6] = (char)('0' + m % 10);
    out[7] = '-';
    out[8] = (char)('0' + (d / 10) % 10);
    out[9] = (char)('0' + d % 10);
    out[10] = '\0';
}

void date_today(char *out)
{
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (!tm) { util_copy(out, DATE_LEN, "1970-01-01"); return; }
    char tmp[32];
    snprintf(tmp, sizeof tmp, "%04d-%02d-%02d", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday);
    memcpy(out, tmp, DATE_LEN);
    out[DATE_LEN - 1] = '\0';
}

int date_diff(const char *from, const char *to)
{
    return (int)(date_to_days(to) - date_to_days(from));
}

int date_add_days(const char *date, int days, char *out)
{
    if (!date_is_valid(date)) { if (out) out[0] = '\0'; return 0; }
    date_from_days(date_to_days(date) + days, out);
    return 1;
}

int date_day_of_week(const char *date)
{
    /* 1970-01-01 was a Thursday (4). */
    long d = date_to_days(date) + 4;
    int dow = (int)(d % 7);
    if (dow < 0) dow += 7;
    return dow;
}

const char *date_day_name(int dow)
{
    static const char *names[7] = {"Sunday", "Monday", "Tuesday", "Wednesday",
                                   "Thursday", "Friday", "Saturday"};
    if (dow < 0 || dow > 6) return "";
    return names[dow];
}

const char *date_day_short(int dow)
{
    static const char *names[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    if (dow < 0 || dow > 6) return "";
    return names[dow];
}

const char *date_month_name(int month)
{
    static const char *names[12] = {"January", "February", "March", "April", "May", "June",
                                    "July", "August", "September", "October", "November", "December"};
    if (month < 1 || month > 12) return "";
    return names[month - 1];
}

int time_to_minutes(const char *time)
{
    if (!time_is_valid(time)) return 0;
    return ((time[0] - '0') * 10 + (time[1] - '0')) * 60 + (time[3] - '0') * 10 + (time[4] - '0');
}

/* ------------------------------------------------------------------ */
/* SHA-256 (FIPS 180-4). Used for salted password hashing.             */
/* ------------------------------------------------------------------ */

static const unsigned int K256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u,
    0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u,
    0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
    0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
    0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au,
    0x5b9cca4fu, 0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

static unsigned int rotr32(unsigned int x, int n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(unsigned int h[8], const unsigned char blk[64])
{
    unsigned int w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((unsigned int)blk[i * 4] << 24) | ((unsigned int)blk[i * 4 + 1] << 16) |
               ((unsigned int)blk[i * 4 + 2] << 8) | (unsigned int)blk[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        unsigned int s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        unsigned int s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    unsigned int a = h[0], b = h[1], c = h[2], d = h[3];
    unsigned int e = h[4], f = h[5], g = h[6], k = h[7];
    for (int i = 0; i < 64; i++) {
        unsigned int S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        unsigned int ch = (e & f) ^ (~e & g);
        unsigned int t1 = k + S1 + ch + K256[i] + w[i];
        unsigned int S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        unsigned int maj = (a & b) ^ (a & c) ^ (b & c);
        unsigned int t2 = S0 + maj;
        k = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += k;
}

void sha256_hex(const void *data, size_t len, char out[65])
{
    unsigned int h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                         0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    const unsigned char *p = (const unsigned char *)data;
    size_t off = 0;
    unsigned long long bits = (unsigned long long)len * 8ull;

    while (len - off >= 64) {
        sha256_transform(h, p + off);
        off += 64;
    }
    size_t rem = len - off;
    unsigned char blk[64];
    memset(blk, 0, sizeof blk);
    if (rem) memcpy(blk, p + off, rem);
    blk[rem] = 0x80;
    if (rem >= 56) {
        sha256_transform(h, blk);
        memset(blk, 0, sizeof blk);
    }
    for (int i = 0; i < 8; i++)
        blk[63 - i] = (unsigned char)((bits >> (8 * i)) & 0xffu);
    sha256_transform(h, blk);

    for (int i = 0; i < 8; i++) snprintf(out + i * 8, 9, "%08x", h[i]);
    out[64] = '\0';
}

void random_hex(char *out, size_t hexchars)
{
    static const char hexd[] = "0123456789abcdef";
    unsigned char raw[64];
    size_t need = hexchars / 2 + 1;
    if (need > sizeof raw) need = sizeof raw;
    int got = 0;
    FILE *f = fopen("/dev/urandom", "rb");
    if (f) {
        got = (int)fread(raw, 1, need, f);
        fclose(f);
    }
    if (got < (int)need) {
        time_t now = time(NULL);
        clock_t clk = clock();
        unsigned int seed = (unsigned int)(now ^ clk ^ (unsigned long)(size_t)out);
        for (size_t i = 0; i < need; i++) {
            seed = seed * 1103515245u + 12345u;
            raw[i] = (unsigned char)(seed >> 16);
        }
    }
    for (size_t i = 0; i < hexchars; i++) {
        unsigned char byte = raw[i / 2];
        out[i] = hexd[(i % 2 == 0) ? (byte >> 4) : (byte & 0x0f)];
    }
    out[hexchars] = '\0';
}

void password_hash(const char *salt, const char *password, char out[65])
{
    char buf[256];
    char hex[65];
    snprintf(buf, sizeof buf, "%s|%s|%s", salt ? salt : "", password ? password : "", salt ? salt : "");
    sha256_hex(buf, strlen(buf), hex);
    /* Key stretching: 512 extra hash rounds make guessing expensive. */
    for (int i = 0; i < 512; i++) {
        snprintf(buf, sizeof buf, "%s%s", hex, salt ? salt : "");
        sha256_hex(buf, strlen(buf), hex);
    }
    memcpy(out, hex, 65);
}

int secure_compare(const char *a, const char *b)
{
    if (!a || !b) return 0;
    size_t la = strlen(a), lb = strlen(b);
    unsigned char diff = (unsigned char)(la ^ lb);
    size_t n = la < lb ? la : lb;
    for (size_t i = 0; i < n; i++)
        diff |= (unsigned char)(a[i] ^ b[i]);
    return diff == 0;
}
