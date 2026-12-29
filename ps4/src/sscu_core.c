#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#include <orbis/libkernel.h>
#include <orbis/Sysmodule.h>
#include <orbis/Http.h>
#include <orbis/Ssl.h>
#include <orbis/Net.h>
#include <orbis/AppInstUtil.h>

#include "sscu_core.h"
#include "phone_server.h"

#define HTTP_USER_AGENT "SecretStashCatalogsUpdater/0.241 (+PS4)"
#define NET_POOLSIZE (4 * 1024)

#define UPDATE_JSON_TMP SSCU_UPDATER_DIR "/update.json.tmp"
#define MANIFEST_TMP SSCU_UPDATER_DIR "/manifest.json.tmp"
#define LOG_PATH_OLD SSCU_UPDATER_DIR "/sscu.log.1"

#define CATALOG_MAX_BYTES (5u * 1024u * 1024u)
#define MANIFEST_MAX_BYTES (64u * 1024u)
#define UPDATE_JSON_MAX_BYTES (64u * 1024u)
#define PKG_MAX_BYTES (64u * 1024u * 1024u)
#define LOG_ROTATE_BYTES (256u * 1024u)
#define DISK_MARGIN_BYTES (4ull * 1024ull * 1024ull)

#define HTTP_BASE_TRIES 2
#define HTTP_MIRROR_TRIES 1
#define HTTP_RETRY_DELAY_US 700000u
#define CONNECT_TIMEOUT_US (15u * 1000u * 1000u)
#define RECV_TIMEOUT_US (30u * 1000u * 1000u)

static int g_net_ready = 0;
static int g_net_base_ready = 0;
static int g_net_mem_id = 0;
static int g_ssl_ctx_id = 0;
static int g_http_ctx_id = 0;
static int g_dialog_init = 0;
static char g_ui_mode[16] = "gui";
static SscuProgressCb g_progress_cb = NULL;

/* ------------------------------------------------------------------ */
/* Public helpers                                                      */
/* ------------------------------------------------------------------ */

void sscu_set_ui_context(const char *mode, int dialog_init)
{
    if (mode && mode[0]) snprintf(g_ui_mode, sizeof(g_ui_mode), "%s", mode);
    g_dialog_init = dialog_init;
}

void sscu_set_progress_cb(SscuProgressCb cb)
{
    g_progress_cb = cb;
}

static void progress(const char *message, int percent)
{
    if (g_progress_cb) g_progress_cb(message, percent);
}

void sscu_ensure_dirs(void)
{
    mkdir("/data", 0777);
    mkdir("/data/SecretStash", 0777);
    mkdir("/data/SecretStash/catalogs", 0777);
    mkdir(SSCU_UPDATER_DIR, 0777);
    mkdir(SSCU_BACKUP_DIR, 0777);
    mkdir("/data/pkg", 0777);
}

int sscu_cleanup_legacy_catalogs(void)
{
    static const char *DIRS[2] = {
        "/data/SecretStash/catalogs",
        SSCU_UPDATER_DIR "/disabled",
    };
    static const char *PREFIX = "pkgzone-homebrew";
    const size_t plen = strlen(PREFIX);
    int removed = 0;
    for (size_t i = 0; i < sizeof(DIRS) / sizeof(DIRS[0]); ++i) {
        DIR *d = opendir(DIRS[i]);
        if (!d) continue; /* missing dir or permission error: skip safely */
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            const char *name = de->d_name;
            if (!name || strncmp(name, PREFIX, plen) != 0) continue;
            size_t len = strlen(name);
            if (len <= plen || len < 5 ||
                strcmp(name + len - 5, ".json") != 0)
                continue;
            char path[700];
            snprintf(path, sizeof(path), "%s/%s", DIRS[i], name);
            struct stat st;
            if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
            if (remove(path) == 0) {
                removed++;
                sscu_log("INFO", "legacy cleanup removed=%s dir=%s", name,
                         DIRS[i]);
            }
        }
        closedir(d);
    }
    if (removed > 0)
        remove("/data/SecretStash/catalog-counts");
    sscu_log("INFO", "legacy cleanup summary removed=%d", removed);
    return removed;
}

/* ------------------------------------------------------------------ */
/* Logging                                                             */
/* ------------------------------------------------------------------ */

static void timestamp_utc(char *out, size_t outsz)
{
    time_t t = time(NULL);
    long long secs = (long long)t;
    if (secs < 0) secs = 0;
    long long days = secs / 86400;
    int rem = (int)(secs % 86400);

    long long z = days + 719468;
    long long era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long y = (long long)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned d = doy - (153 * mp + 2) / 5 + 1;
    unsigned m = mp < 10 ? mp + 3 : mp - 9;
    if (m <= 2) y++;

    int hh = rem / 3600;
    int mm = (rem % 3600) / 60;
    int ss = rem % 60;
    snprintf(out, outsz, "%04lld-%02u-%02u %02d:%02d:%02d", y, m, d, hh, mm, ss);
}

void sscu_log(const char *level, const char *fmt, ...)
{
    struct stat st;
    if (stat(SSCU_LOG_PATH, &st) == 0 && (size_t)st.st_size > LOG_ROTATE_BYTES) {
        remove(LOG_PATH_OLD);
        rename(SSCU_LOG_PATH, LOG_PATH_OLD);
    }

    char ts[32];
    timestamp_utc(ts, sizeof(ts));
    char body[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(body, sizeof(body), fmt, ap);
    va_end(ap);

    FILE *f = fopen(SSCU_LOG_PATH, "ab");
    if (!f) return;
    fprintf(f, "%s [%s] %s\n", ts, level ? level : "INFO", body);
    fflush(f);
    fclose(f);
}

static uint64_t now_ms(void)
{
    uint64_t freq = sceKernelGetProcessTimeCounterFrequency();
    uint64_t cnt = sceKernelGetProcessTimeCounter();
    if (freq == 0) return (uint64_t)time(NULL) * 1000ull;
    return (cnt / freq) * 1000ull + ((cnt % freq) * 1000ull) / freq;
}

/* ------------------------------------------------------------------ */
/* Filesystem / text helpers                                           */
/* ------------------------------------------------------------------ */

int sscu_file_stat(const char *path, unsigned long long *size, long long *mtime)
{
    /* OpenOrbis stat() st_size is unreliable on PS4; count bytes by reading. */
    if (!path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    unsigned char buf[65536];
    unsigned long long total = 0;
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) total += (unsigned long long)n;
    int err = ferror(f);
    fclose(f);
    if (err) return 0;
    if (size) *size = total;
    if (mtime) {
        *mtime = 0;
        struct stat st;
        if (stat(path, &st) == 0) *mtime = (long long)st.st_mtime;
    }
    return 1;
}

int sscu_read_text_file(const char *path, char *buf, size_t bufsz)
{
    if (!path || !buf || bufsz == 0) return -1;
    buf[0] = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(buf, 1, bufsz - 1, f);
    int err = ferror(f);
    fclose(f);
    buf[n] = 0;
    if (err) return -1;
    return (int)n;
}

static int file_size(const char *path, size_t *out)
{
    unsigned long long sz = 0;
    if (!sscu_file_stat(path, &sz, NULL)) return 0;
    if (out) *out = (size_t)sz;
    return 1;
}

static int is_ws(int c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int file_looks_like_json(const char *path, size_t min_bytes)
{
    size_t size = 0;
    if (!file_size(path, &size)) return 0;
    if (size < min_bytes) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;

    unsigned char buf[16384];
    int first = -1;
    int last = -1;
    size_t total = 0;
    const size_t max_scan = 16u * 1024u * 1024u;
    int read_error = 0;
    for (;;) {
        size_t n = fread(buf, 1, sizeof(buf), f);
        if (n == 0) {
            if (ferror(f)) read_error = 1;
            break;
        }
        for (size_t i = 0; i < n; ++i) {
            int c = buf[i];
            if (!is_ws(c)) {
                if (first < 0) first = c;
                last = c;
            }
        }
        total += n;
        if (total >= max_scan) break;
    }
    fclose(f);
    if (read_error) return 0;
    return first == '{' && last == '}';
}

int sscu_file_json_ok(const char *path)
{
    return file_looks_like_json(path, 101);
}

int sscu_free_bytes(const char *path, unsigned long long *out)
{
    /* PS4 statvfs() may return garbage; accept only a plausible range. */
    struct statvfs st;
    if (!path) path = "/data";
    if (statvfs(path, &st) != 0) return 0;
    unsigned long long frsize = (unsigned long long)st.f_frsize;
    if (frsize == 0) frsize = (unsigned long long)st.f_bsize;
    unsigned long long avail = (unsigned long long)st.f_bavail;
    if (frsize == 0 || frsize > (1024ull * 1024ull)) return 0;
    if (avail > (1ull << 40)) return 0;
    unsigned long long free_b = frsize * avail;
    const unsigned long long min_valid = 1ull * 1024ull * 1024ull;
    const unsigned long long max_valid = 64ull * 1024ull * 1024ull * 1024ull * 1024ull;
    if (free_b < min_valid || free_b > max_valid) return 0;
    if (out) *out = free_b;
    return 1;
}

static int copy_file(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s.tmp", dst);
    remove(tmp);
    FILE *out = fopen(tmp, "wb");
    if (!out) {
        fclose(in);
        return -2;
    }
    unsigned char buf[65536];
    size_t n;
    int rc = 0;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            rc = -3;
            break;
        }
    }
    if (fclose(out) != 0 && rc == 0) rc = -4;
    fclose(in);
    if (rc == 0) {
        if (rename(tmp, dst) != 0) rc = -5;
    }
    if (rc != 0) remove(tmp);
    return rc;
}

void sscu_record_catalog_time(const char *name)
{
    if (!name || !name[0] || strlen(name) > 120) return;
    if (strchr(name, '\n') || strchr(name, '\r')) return;
    sscu_ensure_dirs();
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s.tmp", SSCU_CATALOG_TIMES_PATH);
    remove(tmp);
    FILE *out = fopen(tmp, "wb");
    if (!out) return;
    FILE *in = fopen(SSCU_CATALOG_TIMES_PATH, "rb");
    if (in) {
        char line[512];
        while (fgets(line, sizeof(line), in)) {
            char *eol = strpbrk(line, "\r\n");
            if (eol) *eol = 0;
            if (!line[0]) continue;
            char *eq = strrchr(line, '=');
            if (!eq || eq == line) continue;
            *eq = 0;
            char *endp = NULL;
            long long ts = strtoll(eq + 1, &endp, 10);
            if (!endp || endp == eq + 1 || *endp != 0 || ts <= 0) continue;
            if (strcmp(line, name) == 0) continue;
            fprintf(out, "%s=%lld\n", line, ts);
        }
        fclose(in);
    }
    fprintf(out, "%s=%lld\n", name, (long long)time(NULL));
    if (fclose(out) != 0 || rename(tmp, SSCU_CATALOG_TIMES_PATH) != 0)
        remove(tmp);
}

/* ------------------------------------------------------------------ */
/* SHA-256 (self-contained, public-domain style)                       */
/* ------------------------------------------------------------------ */

typedef struct Sha256Ctx {
    uint32_t state[8];
    uint64_t total_len;
    uint8_t data[64];
    size_t datalen;
} Sha256Ctx;

static const uint32_t SHA256_K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

static uint32_t sha_rotr(uint32_t x, uint32_t n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(Sha256Ctx *ctx, const uint8_t data[64])
{
    uint32_t m[64];
    for (int i = 0; i < 16; ++i) {
        m[i] = ((uint32_t)data[i * 4] << 24) |
               ((uint32_t)data[i * 4 + 1] << 16) |
               ((uint32_t)data[i * 4 + 2] << 8) |
               ((uint32_t)data[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = sha_rotr(m[i - 15], 7) ^ sha_rotr(m[i - 15], 18) ^ (m[i - 15] >> 3);
        uint32_t s1 = sha_rotr(m[i - 2], 17) ^ sha_rotr(m[i - 2], 19) ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }
    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2],
             d = ctx->state[3], e = ctx->state[4], f = ctx->state[5],
             g = ctx->state[6], h = ctx->state[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = sha_rotr(e, 6) ^ sha_rotr(e, 11) ^ sha_rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t temp1 = h + S1 + ch + SHA256_K[i] + m[i];
        uint32_t S0 = sha_rotr(a, 2) ^ sha_rotr(a, 13) ^ sha_rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temp2 = S0 + maj;
        h = g; g = f; f = e; e = d + temp1;
        d = c; c = b; b = a; a = temp1 + temp2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void sha256_init(Sha256Ctx *ctx)
{
    ctx->datalen = 0;
    ctx->total_len = 0;
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

static void sha256_update(Sha256Ctx *ctx, const uint8_t *data, size_t len)
{
    ctx->total_len += (uint64_t)len;
    while (len > 0) {
        size_t take = 64 - ctx->datalen;
        if (take > len) take = len;
        memcpy(ctx->data + ctx->datalen, data, take);
        ctx->datalen += take;
        data += take;
        len -= take;
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->datalen = 0;
        }
    }
}

static void sha256_final(Sha256Ctx *ctx, uint8_t hash[32])
{
    uint64_t bitlen = ctx->total_len * 8ull;
    uint8_t pad = 0x80;
    sha256_update(ctx, &pad, 1);
    uint8_t zero = 0;
    while (ctx->datalen != 56) sha256_update(ctx, &zero, 1);
    uint8_t len_be[8];
    for (int i = 0; i < 8; ++i)
        len_be[i] = (uint8_t)(bitlen >> (56 - i * 8));
    uint8_t tmp[64];
    memcpy(tmp, ctx->data, 56);
    memcpy(tmp + 56, len_be, 8);
    sha256_transform(ctx, tmp);
    for (int i = 0; i < 8; ++i) {
        hash[i * 4] = (uint8_t)(ctx->state[i] >> 24);
        hash[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
        hash[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
        hash[i * 4 + 3] = (uint8_t)(ctx->state[i]);
    }
}

static int sha256_file_hex(const char *path, char *hex_out, size_t hex_sz)
{
    if (hex_sz < 65) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    Sha256Ctx ctx;
    sha256_init(&ctx);
    unsigned char buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) sha256_update(&ctx, buf, n);
    int ok = !ferror(f);
    fclose(f);
    if (!ok) return 0;
    uint8_t hash[32];
    sha256_final(&ctx, hash);
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 32; ++i) {
        hex_out[i * 2] = hex[hash[i] >> 4];
        hex_out[i * 2 + 1] = hex[hash[i] & 0x0f];
    }
    hex_out[64] = 0;
    return 1;
}

static int sha256_file_matches(const char *path, const char *expected_hex,
                               char *actual_out, size_t actual_sz)
{
    char actual[65] = {0};
    if (!sha256_file_hex(path, actual, sizeof(actual))) {
        if (actual_out && actual_sz) actual_out[0] = 0;
        return 0;
    }
    if (actual_out && actual_sz) snprintf(actual_out, actual_sz, "%s", actual);
    if (!expected_hex) return 0;
    char exp[80];
    snprintf(exp, sizeof(exp), "%s", expected_hex);
    for (char *p = exp; *p; ++p) {
        if (*p >= 'A' && *p <= 'F') *p = (char)(*p - 'A' + 'a');
    }
    return strlen(exp) == 64 && strcmp(exp, actual) == 0;
}

/* ------------------------------------------------------------------ */
/* Custom sources (sources.txt)                                        */
/* ------------------------------------------------------------------ */

int sscu_validate_source(const char *source)
{
    if (!source) return 0;
    size_t len = strlen(source);
    if (len == 0 || len >= SSCU_SOURCE_MAX_LEN) return 0;
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)source[i];
        if (c < 0x21 || c == 0x7f) return 0;
    }
    if (strncmp(source, "http://", 7) == 0) return len > 7;
    if (strncmp(source, "https://", 8) == 0) return len > 8;
    if (strncmp(source, "/data/", 6) == 0) return len > 6;
    if (strncmp(source, "/mnt/", 5) == 0) return len > 5;
    return 0;
}

void sscu_sanitize_source_label(const char *in, char *out, size_t outsz)
{
    if (!out || outsz == 0) return;
    out[0] = 0;
    if (!in) return;
    while (*in == ' ' || *in == '\t' || *in == '\r' || *in == '\n') in++;
    const char *end = in + strlen(in);
    while (end > in &&
           (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' ||
            end[-1] == '\n'))
        end--;
    size_t max_len = SSCU_SOURCE_LABEL_MAX_LEN - 1;
    if (outsz - 1 < max_len) max_len = outsz - 1;
    size_t o = 0;
    for (const char *p = in; p < end;) {
        unsigned char c = (unsigned char)*p;
        if (c < 0x20 || c == 0x7f) {
            p++;
            continue;
        }
        size_t need = 1;
        if ((c & 0xE0) == 0xC0) need = 2;
        else if ((c & 0xF0) == 0xE0) need = 3;
        else if ((c & 0xF8) == 0xF0) need = 4;
        if (p + need > end) need = 1;
        int valid = 1;
        for (size_t k = 1; k < need; ++k) {
            if (((unsigned char)p[k] & 0xC0) != 0x80) valid = 0;
        }
        if (!valid) need = 1;
        if (o + need > max_len) break;
        memcpy(out + o, p, need);
        o += need;
        p += need;
    }
    out[o] = 0;
}

int sscu_load_sources(SscuSourceList *list)
{
    if (!list) return 0;
    memset(list, 0, sizeof(*list));
    FILE *f = fopen(SSCU_SOURCES_PATH, "rb");
    if (!f) return 0;
    char line[512];
    while (fgets(line, sizeof(line), f) && list->count < SSCU_MAX_CUSTOM) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        char *end = p + strlen(p);
        while (end > p && (end[-1] == '\n' || end[-1] == '\r' ||
                           end[-1] == ' ' || end[-1] == '\t'))
            *--end = 0;
        if (*p == 0 || *p == '#') continue;
        char *tab = strchr(p, '\t');
        char url[SSCU_SOURCE_MAX_LEN];
        const char *label_src = "";
        if (tab) {
            size_t ulen = (size_t)(tab - p);
            while (ulen > 0 && (p[ulen - 1] == ' ' || p[ulen - 1] == '\t'))
                ulen--;
            if (ulen >= sizeof(url)) ulen = sizeof(url) - 1;
            memcpy(url, p, ulen);
            url[ulen] = 0;
            label_src = tab + 1;
        } else {
            snprintf(url, sizeof(url), "%s", p);
        }
        if (!sscu_validate_source(url)) continue;
        int dup = 0;
        for (int i = 0; i < list->count; ++i) {
            if (strcmp(list->items[i], url) == 0) {
                dup = 1;
                break;
            }
        }
        if (dup) continue;
        snprintf(list->items[list->count], SSCU_SOURCE_MAX_LEN, "%s", url);
        sscu_sanitize_source_label(label_src,
                                   list->labels[list->count],
                                   SSCU_SOURCE_LABEL_MAX_LEN);
        list->count++;
    }
    fclose(f);
    return list->count;
}

int sscu_save_sources(const SscuSourceList *list)
{
    if (!list) return 0;
    remove(SSCU_SOURCES_PATH ".tmp");
    FILE *f = fopen(SSCU_SOURCES_PATH ".tmp", "wb");
    if (!f) return 0;
    fprintf(f, "# Secret Stash Catalogs Updater - custom catalog sources\n");
    fprintf(f, "# One entry per line: http(s)://... URL or /data/... /mnt/... local path\n");
    int written = 0;
    for (int i = 0; i < list->count && i < SSCU_MAX_CUSTOM; ++i) {
        if (!sscu_validate_source(list->items[i])) continue;
        char label[SSCU_SOURCE_LABEL_MAX_LEN];
        sscu_sanitize_source_label(list->labels[i], label, sizeof(label));
        if (label[0])
            fprintf(f, "%s\t%s\n", list->items[i], label);
        else
            fprintf(f, "%s\n", list->items[i]);
        written++;
    }
    if (fclose(f) != 0) {
        remove(SSCU_SOURCES_PATH ".tmp");
        return 0;
    }
    if (rename(SSCU_SOURCES_PATH ".tmp", SSCU_SOURCES_PATH) != 0) {
        remove(SSCU_SOURCES_PATH ".tmp");
        return 0;
    }
    return written + 1;
}

void sscu_derive_custom_name(const char *source, int index, char *out, size_t outsz)
{
    if (!out || outsz == 0) return;
    out[0] = 0;
    if (!source) source = "";

    char work[512];
    snprintf(work, sizeof(work), "%s", source);
    char basename[256] = "";

    if (strncmp(work, "http://", 7) == 0 ||
        strncmp(work, "https://", 8) == 0) {
        char *p = strstr(work, "://");
        p = p ? p + 3 : work;
        char *slash = strchr(p, '/');
        if (slash) {
            size_t plen = strcspn(slash, "?#");
            slash[plen] = 0;
            char *last = strrchr(slash, '/');
            snprintf(basename, sizeof(basename), "%s", last ? last + 1 : slash);
        }
    } else {
        size_t plen = strcspn(work, "?#");
        work[plen] = 0;
        char *last = strrchr(work, '/');
        snprintf(basename, sizeof(basename), "%s", last ? last + 1 : work);
    }

    char clean[128];
    int o = 0;
    for (const char *p = basename; *p && o < 100; ++p) {
        unsigned char c = (unsigned char)*p;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-') {
            clean[o++] = (char)c;
        } else if (o > 0 && clean[o - 1] != '_') {
            clean[o++] = '_';
        }
    }
    clean[o] = 0;
    while (o > 0 && (clean[o - 1] == '.' || clean[o - 1] == '_' ||
                     clean[o - 1] == '-'))
        clean[--o] = 0;
    if (clean[0] == 0) snprintf(clean, sizeof(clean), "custom-%d", index + 1);
    size_t clen = strlen(clean);
    if (clen < 5 || strcmp(clean + clen - 5, ".json") != 0)
        snprintf(clean + clen, sizeof(clean) - clen, ".json");
    snprintf(out, outsz, "%s", clean);
}

/* ------------------------------------------------------------------ */
/* Settings (language)                                                 */
/* ------------------------------------------------------------------ */

void sscu_load_language(char *out, size_t outsz)
{
    if (!out || outsz == 0) return;
    snprintf(out, outsz, "en");
    FILE *f = fopen(SSCU_SETTINGS_PATH, "rb");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, "language=", 9) == 0) {
            char *val = p + 9;
            char *end = val + strlen(val);
            while (end > val && (end[-1] == '\n' || end[-1] == '\r' ||
                                 end[-1] == ' ' || end[-1] == '\t'))
                *--end = 0;
            if (strcmp(val, "pl") == 0) snprintf(out, outsz, "pl");
            else if (strcmp(val, "en") == 0) snprintf(out, outsz, "en");
            break;
        }
    }
    fclose(f);
}

int sscu_save_language(const char *lang)
{
    if (!lang) lang = "en";
    if (strcmp(lang, "pl") != 0) lang = "en";
    char buf[4096];
    int n = sscu_read_text_file(SSCU_SETTINGS_PATH, buf, sizeof(buf));
    remove(SSCU_SETTINGS_PATH ".tmp");
    FILE *f = fopen(SSCU_SETTINGS_PATH ".tmp", "wb");
    if (!f) return 0;
    int wrote_lang = 0;
    if (n > 0) {
        char *p = buf;
        while (*p) {
            char *eol = strchr(p, '\n');
            size_t len = eol ? (size_t)(eol - p) : strlen(p);
            char line[256];
            if (len >= sizeof(line)) len = sizeof(line) - 1;
            memcpy(line, p, len);
            line[len] = 0;
            char *t = line;
            while (*t == ' ' || *t == '\t') t++;
            if (strncmp(t, "language=", 9) == 0) {
                if (!wrote_lang) {
                    fprintf(f, "language=%s\n", lang);
                    wrote_lang = 1;
                }
            } else if (line[0] != 0) {
                fprintf(f, "%s\n", line);
            }
            if (!eol) break;
            p = eol + 1;
        }
    }
    if (!wrote_lang) fprintf(f, "language=%s\n", lang);
    if (fclose(f) != 0) {
        remove(SSCU_SETTINGS_PATH ".tmp");
        return 0;
    }
    if (rename(SSCU_SETTINGS_PATH ".tmp", SSCU_SETTINGS_PATH) != 0) {
        remove(SSCU_SETTINGS_PATH ".tmp");
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Config (base_url + mirror_url)                                      */
/* ------------------------------------------------------------------ */

static void trim_inplace(char *s)
{
    char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len > 0 &&
           (s[len - 1] == ' ' || s[len - 1] == '\t' ||
            s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = 0;
    }
}

static void strip_trailing_slashes(char *s)
{
    size_t len = strlen(s);
    while (len > 0 && s[len - 1] == '/') s[--len] = 0;
}

/* Reads config.txt. Returns 1 only when a valid base_url= is present.
   mirror is still filled when present (used when saving overrides). */
static int read_local_config(char *base, size_t bsz, char *mirror, size_t msz)
{
    if (base && bsz) snprintf(base, bsz, "%s", SSCU_DEFAULT_BASE_URL);
    if (mirror && msz) mirror[0] = 0;
    FILE *f = fopen(SSCU_CONFIG_PATH, "rb");
    if (!f) return 0;
    int has_base = 0;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        trim_inplace(line);
        if (line[0] == 0 || line[0] == '#' || line[0] == ';') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *key = line;
        char *val = eq + 1;
        trim_inplace(key);
        trim_inplace(val);
        strip_trailing_slashes(val);
        if ((strncmp(val, "http://", 7) == 0 ||
             strncmp(val, "https://", 8) == 0) && val[0]) {
            if (strcmp(key, "base_url") == 0 && base && bsz) {
                snprintf(base, bsz, "%s", val);
                has_base = 1;
            } else if (strcmp(key, "mirror_url") == 0 && mirror && msz) {
                snprintf(mirror, msz, "%s", val);
            }
        }
    }
    fclose(f);
    return has_base;
}

int sscu_load_config(char *base, size_t bsz, char *mirror, size_t msz)
{
    char tmp_base[256];
    if (!base || !bsz) base = tmp_base, bsz = sizeof(tmp_base);
    return read_local_config(base, bsz, mirror, msz);
}

int sscu_save_base_url_override(const char *base_url)
{
    if (!base_url) return 0;
    char url[256];
    snprintf(url, sizeof(url), "%s", base_url);
    trim_inplace(url);
    strip_trailing_slashes(url);
    if (url[0] == 0 || strlen(url) >= 250) return 0;
    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0)
        return 0;
    for (const char *p = url; *p; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c <= 0x20 || c == '"' || c == '\\' || c == 0x7f) return 0;
    }
    char old_base[256], old_mirror[256];
    read_local_config(old_base, sizeof(old_base), old_mirror, sizeof(old_mirror));
    mkdir(SSCU_UPDATER_DIR, 0777);
    remove(SSCU_CONFIG_PATH ".tmp");
    FILE *f = fopen(SSCU_CONFIG_PATH ".tmp", "wb");
    if (!f) return 0;
    fprintf(f, "base_url=%s\nmirror_url=%s\n", url, old_mirror);
    if (fclose(f) != 0) {
        remove(SSCU_CONFIG_PATH ".tmp");
        return 0;
    }
    if (rename(SSCU_CONFIG_PATH ".tmp", SSCU_CONFIG_PATH) != 0) {
        remove(SSCU_CONFIG_PATH ".tmp");
        return 0;
    }
    return 1;
}

int sscu_clear_config_override(void)
{
    remove(SSCU_CONFIG_PATH ".tmp");
    remove(SSCU_CONFIG_PATH);
    return 1;
}

static void join_url(char *out, size_t outsz, const char *base, const char *path)
{
    if (strncmp(path, "http://", 7) == 0 ||
        strncmp(path, "https://", 8) == 0) {
        snprintf(out, outsz, "%s", path);
        return;
    }
    while (*path == '/') path++;
    size_t blen = strlen(base);
    while (blen > 0 && base[blen - 1] == '/') blen--;
    snprintf(out, outsz, "%.*s/%s", (int)blen, base, path);
}

/* ------------------------------------------------------------------ */
/* Network                                                             */
/* ------------------------------------------------------------------ */

static int skip_ssl_callback(int libsslId, unsigned int verifyErr,
                             void *const sslCert[], int certNum,
                             void *userArg)
{
    (void)libsslId;
    (void)verifyErr;
    (void)sslCert;
    (void)certNum;
    (void)userArg;
    return 1;
}

int sscu_net_init_base(void)
{
    if (g_net_base_ready) return 1;
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET) < 0) {
        sscu_log("ERROR", "net init: load INTERNAL_NET failed");
        return 0;
    }
    int32_t ret = sceNetInit();
    if (ret < 0) {
        sscu_log("ERROR", "net init: sceNetInit failed rc=0x%08X", (unsigned)ret);
        return 0;
    }
    ret = sceNetPoolCreate("sscuNetPool", NET_POOLSIZE, 0);
    if (ret < 0) {
        sscu_log("ERROR", "net init: sceNetPoolCreate failed rc=0x%08X", (unsigned)ret);
        return 0;
    }
    g_net_mem_id = ret;
    g_net_base_ready = 1;
    return 1;
}

static int http_init(void)
{
    if (g_net_ready) return 1;

    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP) < 0) {
        sscu_log("ERROR", "net init: load INTERNAL_HTTP failed");
        return 0;
    }
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL) < 0) {
        sscu_log("ERROR", "net init: load INTERNAL_SSL failed");
        return 0;
    }
    if (!sscu_net_init_base()) return 0;

    int32_t ret = sceSslInit(SSL_POOLSIZE);
    if (ret < 0) {
        sscu_log("ERROR", "net init: sceSslInit failed rc=0x%08X", (unsigned)ret);
        return 0;
    }
    g_ssl_ctx_id = ret;

    ret = sceHttpInit(g_net_mem_id, g_ssl_ctx_id, LIBHTTP_POOLSIZE);
    if (ret < 0) {
        sscu_log("ERROR", "net init: sceHttpInit failed rc=0x%08X", (unsigned)ret);
        return 0;
    }
    g_http_ctx_id = ret;
    g_net_ready = 1;
    return 1;
}

static int http_download_once(const char *url, const char *tmp_path,
                              uint32_t max_bytes, const char *label,
                              size_t *out_size)
{
    if (out_size) *out_size = 0;
    if (!g_net_ready) return -1;

    uint64_t t0 = now_ms();
    int tpl = -1, conn = -1, req = -1;
    int rc = -30;
    FILE *f = NULL;
    int32_t status_code = -1;
    size_t total = 0;
    int ok = 0;

    remove(tmp_path);

    tpl = sceHttpCreateTemplate(g_http_ctx_id, HTTP_USER_AGENT,
                                ORBIS_HTTP_VERSION_1_1, 1);
    if (tpl < 0) {
        sscu_log("ERROR",
                 "fetch %s url=%s stage=template result=FAIL rc=0x%08X",
                 label, url, (unsigned)tpl);
        return -10;
    }

    int32_t ssl_rc = sceHttpsSetSslCallback(tpl, skip_ssl_callback, NULL);
    if (ssl_rc < 0) {
        sscu_log("WARN", "fetch %s url=%s stage=ssl_callback rc=0x%08X",
                 label, url, (unsigned)ssl_rc);
    }
    sceHttpSetConnectTimeOut(tpl, CONNECT_TIMEOUT_US);
    sceHttpSetRecvTimeOut(tpl, RECV_TIMEOUT_US);
    sceHttpSetSendTimeOut(tpl, CONNECT_TIMEOUT_US);

    conn = sceHttpCreateConnectionWithURL(tpl, url, 1);
    if (conn < 0) {
        sscu_log("WARN", "fetch %s url=%s stage=connection result=FAIL rc=0x%08X",
                 label, url, (unsigned)conn);
        rc = -11;
        goto done;
    }
    req = sceHttpCreateRequestWithURL(conn, ORBIS_METHOD_GET, url, 0);
    if (req < 0) {
        sscu_log("WARN", "fetch %s url=%s stage=request result=FAIL rc=0x%08X",
                 label, url, (unsigned)req);
        rc = -12;
        goto done;
    }
    int32_t send_rc = sceHttpSendRequest(req, NULL, 0);
    if (send_rc < 0) {
        sscu_log("WARN",
                 "fetch %s url=%s stage=send result=FAIL rc=0x%08X",
                 label, url, (unsigned)send_rc);
        rc = -13;
        goto done;
    }
    int32_t status_rc = sceHttpGetStatusCode(req, &status_code);
    if (status_rc < 0) {
        sscu_log("WARN",
                 "fetch %s url=%s stage=status_code result=FAIL rc=0x%08X",
                 label, url, (unsigned)status_rc);
        rc = -14;
        goto done;
    }
    if (status_code != 200) {
        sscu_log("WARN", "fetch %s url=%s http=%d result=FAIL http_status",
                 label, url, (int)status_code);
        rc = -15;
        goto done;
    }

    int32_t cl_type = -1;
    size_t content_length = 0;
    if (sceHttpGetResponseContentLength(req, &cl_type, &content_length) >= 0 &&
        cl_type == ORBIS_HTTP_CONTENTLEN_EXIST) {
        if (content_length > max_bytes) {
            sscu_log("WARN", "fetch %s url=%s content_length=%zu > max=%u",
                     label, url, content_length, (unsigned)max_bytes);
            rc = -20;
            goto done;
        }
    }

    f = fopen(tmp_path, "wb");
    if (!f) {
        sscu_log("WARN", "fetch %s url=%s stage=open_tmp result=FAIL errno=%d",
                 label, url, errno);
        rc = -18;
        goto done;
    }

    unsigned char buf[16 * 1024];
    int read_ok = 0;
    for (;;) {
        int32_t n = sceHttpReadData(req, buf, sizeof(buf));
        if (n < 0) {
            sscu_log("WARN", "fetch %s url=%s stage=read result=FAIL rc=0x%08X",
                     label, url, (unsigned)n);
            rc = -16;
            read_ok = 0;
            break;
        }
        if (n == 0) {
            read_ok = 1;
            break;
        }
        if (total + (size_t)n > max_bytes) {
            sscu_log("WARN", "fetch %s url=%s stage=read result=FAIL reason=too_large total=%zu",
                     label, url, total + (size_t)n);
            read_ok = 0;
            rc = -20;
            break;
        }
        if (fwrite(buf, 1, (size_t)n, f) != (size_t)n) {
            sscu_log("WARN", "fetch %s url=%s stage=write result=FAIL errno=%d",
                     label, url, errno);
            read_ok = 0;
            rc = -19;
            break;
        }
        total += (size_t)n;
    }
    if (f && fclose(f) != 0) {
        sscu_log("WARN", "fetch %s url=%s stage=close_tmp result=FAIL errno=%d",
                 label, url, errno);
        read_ok = 0;
        rc = -19;
    }
    f = NULL;

    if (read_ok) {
        ok = 1;
        rc = 0;
        if (out_size) *out_size = total;
    }

done:
    if (f) fclose(f);
    if (req > 0) {
        int32_t dr = sceHttpDeleteRequest(req);
        if (dr < 0)
            sscu_log("WARN", "fetch %s cleanup request rc=0x%08X", label,
                     (unsigned)dr);
    }
    if (conn > 0) {
        int32_t dc = sceHttpDeleteConnection(conn);
        if (dc < 0)
            sscu_log("WARN", "fetch %s cleanup connection rc=0x%08X", label,
                     (unsigned)dc);
    }
    if (tpl > 0) {
        int32_t dt = sceHttpDeleteTemplate(tpl);
        if (dt < 0)
            sscu_log("WARN", "fetch %s cleanup template rc=0x%08X", label,
                     (unsigned)dt);
    }

    if (ok) {
        sscu_log("INFO", "fetch %s url=%s http=%d bytes=%zu time_ms=%llu result=OK",
                 label, url, (int)status_code, total,
                 (unsigned long long)(now_ms() - t0));
        return 0;
    }

    remove(tmp_path);
    sscu_log("WARN",
             "fetch %s url=%s http=%d time_ms=%llu result=FAIL rc=%d",
             label, url, (int)status_code,
             (unsigned long long)(now_ms() - t0), rc);
    return rc;
}

static int http_download_tries(const char *url, const char *tmp_path,
                               uint32_t max_bytes, const char *label,
                               size_t *out_size, int tries)
{
    if (out_size) *out_size = 0;
    if (tries < 1) tries = 1;
    for (int attempt = 1; attempt <= tries; ++attempt) {
        sscu_log("INFO", "fetch %s attempt=%d/%d url=%s", label, attempt,
                 tries, url);
        int rc = http_download_once(url, tmp_path, max_bytes, label, out_size);
        if (rc == 0) return 0;
        if (attempt < tries) sceKernelUsleep(HTTP_RETRY_DELAY_US);
    }
    return -1;
}

enum {
    FETCH_OK = 0,
    FETCH_ERR_NET = -1,
    FETCH_ERR_SIZE = -2,
    FETCH_ERR_SHA = -3,
    FETCH_ERR_JSON = -4,
    FETCH_ERR_MIN = -5,
};

typedef struct FetchSpec {
    const char *rel_or_url;
    uint32_t max_bytes;
    const char *label;
    int require_json;
    int enforce_size;
    unsigned long long expect_size;
    char expect_sha[80];
    size_t min_bytes;
} FetchSpec;

static int validate_downloaded(const char *tmp, const FetchSpec *sp, size_t size,
                               int *err_out)
{
    if (err_out) *err_out = FETCH_ERR_NET;
    if (sp->enforce_size && size != (size_t)sp->expect_size) {
        sscu_log("WARN", "verify %s size_mismatch expected=%llu actual=%zu",
                 sp->label, sp->expect_size, size);
        if (err_out) *err_out = FETCH_ERR_SIZE;
        return 0;
    }
    if (sp->min_bytes > 0 && size < sp->min_bytes) {
        sscu_log("WARN", "verify %s too_small size=%zu min=%zu",
                 sp->label, size, sp->min_bytes);
        if (err_out) *err_out = FETCH_ERR_MIN;
        return 0;
    }
    if (sp->require_json && (size <= 100 || !file_looks_like_json(tmp, 101))) {
        sscu_log("WARN", "verify %s json_sanity=FAIL size=%zu", sp->label, size);
        if (err_out) *err_out = FETCH_ERR_JSON;
        return 0;
    }
    if (sp->expect_sha[0]) {
        char actual[65] = {0};
        char exp12[16] = {0};
        snprintf(exp12, sizeof(exp12), "%.12s", sp->expect_sha);
        int match = sha256_file_matches(tmp, sp->expect_sha, actual,
                                        sizeof(actual));
        if (!match) {
            sscu_log("WARN",
                     "verify %s sha256 expected=%s actual=%.12s result=MISMATCH",
                     sp->label, exp12, actual);
            if (err_out) *err_out = FETCH_ERR_SHA;
            return 0;
        }
        sscu_log("INFO",
                 "verify %s size=%zu sha256 expected=%s actual=%.12s result=OK",
                 sp->label, size, exp12, actual);
    } else {
        sscu_log("INFO", "verify %s size=%zu sha256=not_provided result=OK",
                 sp->label, size);
    }
    return 1;
}

static int fetch_with_mirror(const char *base, const char *mirror,
                             const FetchSpec *sp, const char *tmp_path,
                             size_t *out_size, char *out_host, size_t host_sz,
                             int *out_err)
{
    if (out_size) *out_size = 0;
    if (out_host && host_sz) out_host[0] = 0;
    if (out_err) *out_err = FETCH_ERR_NET;
    if (!sp || !sp->rel_or_url) return -1;

    char ub[1024], um[1024];
    int absolute = (strncmp(sp->rel_or_url, "http://", 7) == 0 ||
                    strncmp(sp->rel_or_url, "https://", 8) == 0);
    if (absolute) {
        snprintf(ub, sizeof(ub), "%s", sp->rel_or_url);
        um[0] = 0;
    } else {
        join_url(ub, sizeof(ub), base, sp->rel_or_url);
        if (mirror && mirror[0]) join_url(um, sizeof(um), mirror, sp->rel_or_url);
        else um[0] = 0;
    }

    for (int host = 0; host < 2; ++host) {
        const char *url = host == 0 ? ub : um;
        if (!url || !url[0]) continue;
        if (host == 1 && strcmp(ub, um) == 0) continue;
        if (host == 1) {
            sscu_log("INFO", "fetch %s mirror host=mirror url=%s", sp->label, url);
        }
        int tries = host == 0 ? HTTP_BASE_TRIES : HTTP_MIRROR_TRIES;
        size_t sz = 0;
        int rc = http_download_tries(url, tmp_path, sp->max_bytes, sp->label,
                                     &sz, tries);
        if (rc != 0) {
            if (out_err) *out_err = FETCH_ERR_NET;
            continue;
        }
        int verr = FETCH_ERR_NET;
        if (validate_downloaded(tmp_path, sp, sz, &verr)) {
            if (out_size) *out_size = sz;
            if (out_host && host_sz)
                snprintf(out_host, host_sz, "%s", host == 0 ? "base" : "mirror");
            if (out_err) *out_err = FETCH_OK;
            sscu_log("INFO", "fetch %s source_host=%s bytes=%zu result=OK",
                     sp->label, host == 0 ? "base" : "mirror", sz);
            return 0;
        }
        remove(tmp_path);
        if (out_err) *out_err = verr;
    }
    if (out_err && *out_err == FETCH_OK) *out_err = FETCH_ERR_NET;
    return -1;
}

/* ------------------------------------------------------------------ */
/* Minimal JSON helpers                                                */
/* ------------------------------------------------------------------ */

static const char *json_find_value(const char *json, const char *key)
{
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = json;
    while ((p = strstr(p, pattern)) != NULL) {
        const char *v = p + strlen(pattern);
        while (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n') v++;
        if (*v != ':') {
            p += strlen(pattern);
            continue;
        }
        v++;
        while (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n') v++;
        return v;
    }
    return NULL;
}

static int json_get_string(const char *json, const char *key,
                           char *out, size_t outsz)
{
    const char *v = json_find_value(json, key);
    if (!v || *v != '"') return 0;
    v++;
    size_t o = 0;
    while (*v && *v != '"') {
        if (*v == '\\' && v[1]) v++;
        if (o + 1 < outsz) out[o++] = *v;
        v++;
    }
    if (*v != '"') return 0;
    out[o] = 0;
    return 1;
}

static int json_get_number(const char *json, const char *key,
                           unsigned long long *out)
{
    const char *v = json_find_value(json, key);
    if (!v || *v < '0' || *v > '9') return 0;
    unsigned long long n = 0;
    while (*v >= '0' && *v <= '9') {
        n = n * 10ull + (unsigned long long)(*v - '0');
        v++;
    }
    *out = n;
    return 1;
}

static int extract_json_object(const char *json, const char *key,
                               char *out, size_t outsz)
{
    const char *v = json_find_value(json, key);
    if (!v || *v != '{' || outsz < 2) return 0;
    int depth = 0, in_str = 0, esc = 0;
    size_t o = 0;
    for (const char *p = v; *p; ++p) {
        char c = *p;
        if (in_str) {
            if (esc) esc = 0;
            else if (c == '\\') esc = 1;
            else if (c == '"') in_str = 0;
        } else if (c == '"') {
            in_str = 1;
        } else if (c == '{') {
            depth++;
        } else if (c == '}') {
            depth--;
            if (depth == 0) {
                if (o + 1 >= outsz) return 0;
                out[o++] = c;
                out[o] = 0;
                return 1;
            }
        }
        if (o + 1 >= outsz) return 0;
        out[o++] = c;
    }
    return 0;
}

/* Copies one balanced {...} object starting at *pp; advances *pp past it. */
static int copy_one_object(const char **pp, char *out, size_t outsz)
{
    const char *p = *pp;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '{' || outsz < 2) return 0;
    int depth = 0, in_str = 0, esc = 0;
    size_t o = 0;
    for (; *p; ++p) {
        char c = *p;
        if (in_str) {
            if (esc) esc = 0;
            else if (c == '\\') esc = 1;
            else if (c == '"') in_str = 0;
        } else if (c == '"') {
            in_str = 1;
        } else if (c == '{') {
            depth++;
        } else if (c == '}') {
            depth--;
            if (depth == 0) {
                if (o + 1 >= outsz) return 0;
                out[o++] = c;
                out[o] = 0;
                *pp = p + 1;
                return 1;
            }
        }
        if (o + 1 >= outsz) return 0;
        out[o++] = c;
    }
    return 0;
}

static int is_hex64(const char *s)
{
    if (!s || strlen(s) != 64) return 0;
    for (int i = 0; i < 64; ++i) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F')))
            return 0;
    }
    return 1;
}

static int parse_version(const char *s, int v[3])
{
    v[0] = v[1] = v[2] = 0;
    if (!s || !s[0]) return 0;
    if (*s == 'v' || *s == 'V') s++;
    int idx = 0;
    while (*s && idx < 3) {
        int num = 0, digits = 0;
        while (*s >= '0' && *s <= '9') {
            if (digits >= 6) return 0;
            num = num * 10 + (*s - '0');
            digits++;
            s++;
        }
        if (!digits) return 0;
        v[idx++] = num;
        if (*s == '.') {
            s++;
            if (!*s) return 0;
        } else if (*s != 0) {
            return 0;
        }
    }
    return *s == 0 && idx >= 1;
}

static int version_is_newer(const char *remote, const char *local)
{
    int rv[3], lv[3];
    if (!parse_version(remote, rv)) return 0;
    if (!parse_version(local, lv)) return 0;
    for (int i = 0; i < 3; ++i) {
        if (rv[i] > lv[i]) return 1;
        if (rv[i] < lv[i]) return 0;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Remote bootstrap pointer + config resolution                        */
/* ------------------------------------------------------------------ */

#define BOOTSTRAP_MAX_BYTES 8192
static const char *BOOTSTRAP_URLS[2] = {
    "https://gist.githubusercontent.com/foxtrotdev/33a6d7ab053b8fbeb1e7760eeead2bfb/raw/sscu-bootstrap.json",
    "https://foxtrotdev.github.io/secret-stash-catalogs-updater/bootstrap.json",
};
static const char *BOOTSTRAP_URL_LABELS[2] = { "gist", "pages" };

void sscu_bootstrap_source_info(const char *config_source,
                                const char *bootstrap_source, char *type,
                                size_t tsz, char *target, size_t wsz)
{
    if (type && tsz) type[0] = 0;
    if (target && wsz) target[0] = 0;
    const char *cs = config_source ? config_source : "";
    const char *bs = bootstrap_source ? bootstrap_source : "";
    const char *t = "DEFAULT";
    const char *u = SSCU_DEFAULT_BASE_URL;
    if (strcmp(cs, "local_config") == 0) {
        t = "CONFIG";
        u = SSCU_CONFIG_PATH;
    } else if (strcmp(bs, "gist") == 0) {
        t = "GIST";
        u = BOOTSTRAP_URLS[0];
    } else if (strcmp(bs, "pages") == 0) {
        t = "PAGES";
        u = BOOTSTRAP_URLS[1];
    } else if (strcmp(bs, "local") == 0) {
        t = "LOCAL";
        u = SSCU_BOOTSTRAP_LOCAL_PATH;
    }
    if (type && tsz) snprintf(type, tsz, "%s", t);
    if (target && wsz) snprintf(target, wsz, "%s", u);
}

static int valid_http_url(const char *s)
{
    if (!s || !s[0]) return 0;
    if (strncmp(s, "http://", 7) != 0 && strncmp(s, "https://", 8) != 0)
        return 0;
    if (strlen(s) > 240) return 0;
    for (const char *p = s; *p; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c <= 0x20 || c == '"' || c == '\\' || c == 0x7f) return 0;
    }
    return 1;
}

static int text_looks_like_json_object(const char *text)
{
    if (!text) return 0;
    const char *p = text;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '{') return 0;
    const char *end = text + strlen(text);
    while (end > p && (end[-1] == ' ' || end[-1] == '\t' ||
                       end[-1] == '\r' || end[-1] == '\n'))
        end--;
    return end > p && end[-1] == '}';
}

static int parse_bootstrap_json(const char *text, char *base, size_t bsz,
                                char *mirror, size_t msz, char *manifest_url,
                                size_t musz, char *source_label, size_t ssz)
{
    if (!text_looks_like_json_object(text)) return 0;
    unsigned long long schema = 0;
    if (!json_get_number(text, "schema", &schema) || schema != 1) return 0;
    char b[256] = {0}, m[256] = {0}, mu[512] = {0}, src[32] = {0};
    if (!json_get_string(text, "base_url", b, sizeof(b)) || !valid_http_url(b))
        return 0;
    strip_trailing_slashes(b);
    if (b[0] == 0) return 0;
    if (json_get_string(text, "mirror_url", m, sizeof(m))) {
        if (m[0] && !valid_http_url(m)) return 0;
        strip_trailing_slashes(m);
    } else {
        m[0] = 0;
    }
    if (json_get_string(text, "manifest_url", mu, sizeof(mu))) {
        if (mu[0] && !valid_http_url(mu)) return 0;
    } else {
        mu[0] = 0;
    }
    if (json_get_string(text, "_source", src, sizeof(src))) {
        if (strcmp(src, "gist") != 0 && strcmp(src, "pages") != 0) src[0] = 0;
    }
    if (base && bsz) snprintf(base, bsz, "%s", b);
    if (mirror && msz) snprintf(mirror, msz, "%s", m);
    if (manifest_url && musz) snprintf(manifest_url, musz, "%s", mu);
    if (source_label && ssz) snprintf(source_label, ssz, "%s", src);
    return 1;
}

static int read_small_text_file(const char *path, char *buf, size_t bufsz)
{
    if (!buf || bufsz < 2) return 0;
    buf[0] = 0;
    unsigned long long sz = 0;
    if (!sscu_file_stat(path, &sz, NULL) || sz == 0 || sz >= bufsz)
        return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t got = fread(buf, 1, (size_t)sz, f);
    int err = ferror(f);
    fclose(f);
    if (err || got != (size_t)sz) return 0;
    buf[got] = 0;
    return 1;
}

static int fetch_bootstrap_text(const char *url, char *buf, size_t bufsz)
{
    if (!g_net_ready || !url) return 0;
    FetchSpec sp = { url, BOOTSTRAP_MAX_BYTES, "bootstrap", 0, 0, 0, "", 2 };
    char tmp[] = SSCU_UPDATER_DIR "/bootstrap.tmp";
    size_t sz = 0;
    char host[16] = {0};
    int err = 0;
    if (fetch_with_mirror("", "", &sp, tmp, &sz, host, sizeof(host), &err) != 0)
        return 0;
    int ok = read_small_text_file(tmp, buf, bufsz);
    remove(tmp);
    return ok;
}

static void write_bootstrap_cache(const char *base, const char *mirror,
                                  const char *manifest_url, const char *label)
{
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s.tmp", SSCU_BOOTSTRAP_CACHE_PATH);
    remove(tmp);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    fprintf(f,
            "{\"schema\":1,\"base_url\":\"%s\",\"mirror_url\":\"%s\",\"manifest_url\":\"%s\",\"_source\":\"%s\"}\n",
            base, mirror, manifest_url, label);
    if (fclose(f) != 0 || rename(tmp, SSCU_BOOTSTRAP_CACHE_PATH) != 0)
        remove(tmp);
}

int sscu_resolve_config(char *base, size_t bsz, char *mirror, size_t msz,
                        char *manifest_url, size_t musz, char *config_source,
                        size_t csz, char *bootstrap_source, size_t bsz2,
                        int allow_network)
{
    static char buf[BOOTSTRAP_MAX_BYTES + 1];
    char b[256] = {0}, m[256] = {0}, mu[512] = {0}, src[32] = {0};

    if (base && bsz) base[0] = 0;
    if (mirror && msz) mirror[0] = 0;
    if (manifest_url && musz) manifest_url[0] = 0;
    if (config_source && csz) config_source[0] = 0;
    if (bootstrap_source && bsz2) bootstrap_source[0] = 0;

    /* 1) Explicit local config.txt base_url overrides everything. */
    char lb[256] = {0}, lm[256] = {0};
    if (read_local_config(lb, sizeof(lb), lm, sizeof(lm))) {
        if (base && bsz) snprintf(base, bsz, "%s", lb);
        if (mirror && msz) snprintf(mirror, msz, "%s", lm);
        if (config_source && csz) snprintf(config_source, csz, "local_config");
        if (bootstrap_source && bsz2) snprintf(bootstrap_source, bsz2, "none");
        return 1;
    }

    /* 2) Network bootstrap candidates: Gist first, Pages second. */
    if (allow_network && g_net_ready) {
        for (int i = 0; i < 2; ++i) {
            if (fetch_bootstrap_text(BOOTSTRAP_URLS[i], buf, sizeof(buf)) &&
                parse_bootstrap_json(buf, b, sizeof(b), m, sizeof(m), mu,
                                     sizeof(mu), src, sizeof(src))) {
                if (base && bsz) snprintf(base, bsz, "%s", b);
                if (mirror && msz) snprintf(mirror, msz, "%s", m);
                if (manifest_url && musz) snprintf(manifest_url, musz, "%s", mu);
                if (config_source && csz)
                    snprintf(config_source, csz, "bootstrap_%s",
                             BOOTSTRAP_URL_LABELS[i]);
                if (bootstrap_source && bsz2)
                    snprintf(bootstrap_source, bsz2, "%s",
                             BOOTSTRAP_URL_LABELS[i]);
                write_bootstrap_cache(b, m, mu, BOOTSTRAP_URL_LABELS[i]);
                sscu_log("INFO",
                         "bootstrap source=%s base_url=%s mirror=%s manifest_url=%s",
                         BOOTSTRAP_URL_LABELS[i], b, m[0] ? m : "none",
                         mu[0] ? mu : "none");
                return 1;
            }
        }
    }

    /* 3) Local bootstrap file placed by user/community. */
    if (read_small_text_file(SSCU_BOOTSTRAP_LOCAL_PATH, buf, sizeof(buf)) &&
        parse_bootstrap_json(buf, b, sizeof(b), m, sizeof(m), mu, sizeof(mu),
                             src, sizeof(src))) {
        if (base && bsz) snprintf(base, bsz, "%s", b);
        if (mirror && msz) snprintf(mirror, msz, "%s", m);
        if (manifest_url && musz) snprintf(manifest_url, musz, "%s", mu);
        if (config_source && csz) snprintf(config_source, csz, "bootstrap_local");
        if (bootstrap_source && bsz2) snprintf(bootstrap_source, bsz2, "local");
        sscu_log("INFO", "bootstrap source=local base_url=%s manifest_url=%s",
                 b, mu[0] ? mu : "none");
        return 1;
    }

    /* 4) Display-only cached bootstrap from the last successful network fetch. */
    if (!allow_network &&
        read_small_text_file(SSCU_BOOTSTRAP_CACHE_PATH, buf, sizeof(buf)) &&
        parse_bootstrap_json(buf, b, sizeof(b), m, sizeof(m), mu, sizeof(mu),
                             src, sizeof(src)) && src[0]) {
        if (base && bsz) snprintf(base, bsz, "%s", b);
        if (mirror && msz) snprintf(mirror, msz, "%s", m);
        if (manifest_url && musz) snprintf(manifest_url, musz, "%s", mu);
        if (config_source && csz)
            snprintf(config_source, csz, "bootstrap_%s", src);
        if (bootstrap_source && bsz2) snprintf(bootstrap_source, bsz2, "%s", src);
        return 1;
    }

    if (base && bsz) snprintf(base, bsz, "%s", SSCU_DEFAULT_BASE_URL);
    if (config_source && csz) snprintf(config_source, csz, "default");
    if (bootstrap_source && bsz2) snprintf(bootstrap_source, bsz2, "none");
    return 0;
}

/* ------------------------------------------------------------------ */
/* Manifest                                                            */
/* ------------------------------------------------------------------ */

typedef struct ManifestCat {
    char name[80];
    char path[512];
    unsigned long long size;
    char sha256[80];
} ManifestCat;

typedef struct Manifest {
    int valid;
    int has_app;
    char app_version[32];
    char app_url[512];
    unsigned long long app_size;
    int app_has_size;
    char app_sha[80];
    int app_has_sha;
    int cat_count;
    ManifestCat cats[16];
} Manifest;

static int parse_manifest(const char *json, Manifest *m)
{
    memset(m, 0, sizeof(*m));
    if (!json || !json[0]) return 0;

    char obj[4096];
    if (extract_json_object(json, "app", obj, sizeof(obj))) {
        char ver[32] = {0}, url[512] = {0}, sha[80] = {0};
        unsigned long long sz = 0;
        if (json_get_string(obj, "version", ver, sizeof(ver)) && ver[0] &&
            json_get_string(obj, "url", url, sizeof(url)) && url[0]) {
            m->has_app = 1;
            snprintf(m->app_version, sizeof(m->app_version), "%s", ver);
            snprintf(m->app_url, sizeof(m->app_url), "%s", url);
            if (json_get_number(obj, "size", &sz)) {
                m->app_has_size = 1;
                m->app_size = sz;
            }
            if (json_get_string(obj, "sha256", sha, sizeof(sha)) && sha[0]) {
                m->app_has_sha = 1;
                snprintf(m->app_sha, sizeof(m->app_sha), "%s", sha);
            }
        }
    }

    const char *p = json_find_value(json, "catalogs");
    if (p && *p == '[') {
        p++;
        while (*p && m->cat_count < 16) {
            while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' ||
                   *p == ',')
                p++;
            if (*p == ']' || *p == 0) break;
            if (*p != '{') break;
            char entry[4096];
            if (!copy_one_object(&p, entry, sizeof(entry))) break;
            char name[80] = {0}, path[512] = {0}, sha[80] = {0};
            unsigned long long sz = 0;
            int ok = json_get_string(entry, "name", name, sizeof(name)) &&
                     name[0] && strcmp(name, ".") != 0 &&
                     strcmp(name, "..") != 0 && !strchr(name, '/') &&
                     !strchr(name, '\\') &&
                     json_get_string(entry, "path", path, sizeof(path)) &&
                     path[0] &&
                     json_get_number(entry, "size", &sz) &&
                     json_get_string(entry, "sha256", sha, sizeof(sha)) &&
                     is_hex64(sha);
            if (ok) {
                for (int i = 0; i < m->cat_count; ++i) {
                    if (strcmp(m->cats[i].name, name) == 0) {
                        ok = 0;
                        break;
                    }
                }
            }
            if (ok) {
                ManifestCat *c = &m->cats[m->cat_count++];
                snprintf(c->name, sizeof(c->name), "%s", name);
                snprintf(c->path, sizeof(c->path), "%s", path);
                c->size = sz;
                snprintf(c->sha256, sizeof(c->sha256), "%s", sha);
            } else {
                sscu_log("WARN", "manifest catalogs entry invalid, skipped");
            }
        }
    }

    m->valid = (m->has_app || m->cat_count > 0);
    return m->valid;
}

/* ------------------------------------------------------------------ */
/* Checks                                                              */
/* ------------------------------------------------------------------ */

const char *sscu_check_label(int status)
{
    switch (status) {
    case SSCU_CHK_OK: return "OK";
    case SSCU_CHK_WARN: return "WARN";
    case SSCU_CHK_FAIL: return "FAIL";
    default: return "SKIP";
    }
}

static void check_report(SscuSyncResult *r, int st, const char *name,
                         const char *fmt, ...)
{
    char detail[256];
    detail[0] = 0;
    if (fmt && fmt[0]) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(detail, sizeof(detail), fmt, ap);
        va_end(ap);
    }
    if (st == SSCU_CHK_OK || st == SSCU_CHK_WARN || st == SSCU_CHK_FAIL) {
        if (st == SSCU_CHK_OK) r->checks_ok++;
        else if (st == SSCU_CHK_WARN) r->checks_warn++;
        else r->checks_fail++;
        if (r->check_count < SSCU_MAX_CHECKS) {
            SscuCheck *c = &r->checks[r->check_count++];
            snprintf(c->name, sizeof(c->name), "%s", name);
            snprintf(c->detail, sizeof(c->detail), "%s", detail);
            c->status = st;
        }
        if (detail[0])
            sscu_log("CHECK", "%s = %s (%s)", name, sscu_check_label(st), detail);
        else
            sscu_log("CHECK", "%s = %s", name, sscu_check_label(st));
    } else {
        if (detail[0])
            sscu_log("CHECK", "%s = SKIP (%s)", name, detail);
        else
            sscu_log("CHECK", "%s = SKIP", name);
    }
}

static int probe_writable(const char *dir)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/.sscu_probe", dir);
    remove(path);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    int ok = (fwrite("ok", 1, 2, f) == 2);
    if (fclose(f) != 0) ok = 0;
    remove(path);
    return ok;
}

#define SSCU_ACTIVE_SCAN_MAX 24

static int cmp_catalog_names(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

/* Lists active catalog JSON files in /data/SecretStash/catalogs (sorted). */
static int list_active_catalogs(char names[][96], int max)
{
    if (!names || max <= 0) return 0;
    DIR *d = opendir("/data/SecretStash/catalogs");
    if (!d) return 0;
    int count = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && count < max) {
        const char *n = de->d_name;
        if (n[0] == '.') continue;
        size_t len = strlen(n);
        if (len <= 5 || len >= 96 || strcmp(n + len - 5, ".json") != 0)
            continue;
        snprintf(names[count], 96, "%s", n);
        count++;
    }
    closedir(d);
    if (count > 1)
        qsort(names, (size_t)count, 96, cmp_catalog_names);
    return count;
}

static void result_add_catalog(SscuSyncResult *r, const char *name,
                               const char *status)
{
    if (!r || !name || !status) return;
    if (r->catalog_count < SSCU_MAX_MANIFEST_CATS) {
        SscuCatalogResult *c = &r->catalogs[r->catalog_count++];
        snprintf(c->name, sizeof(c->name), "%s", name);
        snprintf(c->status, sizeof(c->status), "%s", status);
    }
}

static int cleanup_tmp_files(void)
{
    static const char *dirs[] = {
        "/data/SecretStash/catalogs",
        SSCU_UPDATER_DIR,
        SSCU_UPDATER_DIR "/disabled",
        SSCU_BACKUP_DIR,
        "/data/pkg",
    };
    int removed = 0, failed = 0;
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); ++i) {
        DIR *d = opendir(dirs[i]);
        if (!d) continue;
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            size_t len = strlen(de->d_name);
            if (len < 4 || strcmp(de->d_name + len - 4, ".tmp") != 0) continue;
            char path[700];
            snprintf(path, sizeof(path), "%s/%s", dirs[i], de->d_name);
            if (remove(path) == 0) removed++;
            else failed++;
        }
        closedir(d);
    }
    if (removed > 0 || failed > 0)
        sscu_log("INFO", "tmp cleanup removed=%d failed=%d", removed, failed);
    return failed == 0 ? removed : -(failed);
}

void sscu_run_checks(SscuSyncResult *r)
{
    if (!r) return;

    if (r->base_url[0] == 0) {
        sscu_resolve_config(r->base_url, sizeof(r->base_url), r->mirror_url,
                            sizeof(r->mirror_url), r->manifest_url,
                            sizeof(r->manifest_url), r->config_source,
                            sizeof(r->config_source), r->bootstrap_source,
                            sizeof(r->bootstrap_source), 0);
    }

    int local_cfg = strcmp(r->config_source, "local_config") == 0;
    if (local_cfg)
        check_report(r, SSCU_CHK_OK, "config",
                     "config.txt valid source=local_config mirror=%s",
                     r->mirror_url[0] ? "configured" : "none");
    else
        check_report(r, SSCU_CHK_WARN, "config",
                     "no local base_url (source=%s)",
                     r->config_source[0] ? r->config_source : "default");
    {
        const char *bsrc = r->bootstrap_source[0] ? r->bootstrap_source : "none";
        int bst = (local_cfg || strncmp(r->config_source, "bootstrap_", 10) == 0)
                      ? SSCU_CHK_OK
                      : SSCU_CHK_WARN;
        char btype[16] = "";
        char btarget[512] = "";
        sscu_bootstrap_source_info(r->config_source, r->bootstrap_source,
                                   btype, sizeof(btype), btarget, sizeof(btarget));
        const char *kind =
            (strncmp(btarget, "http://", 7) == 0 ||
             strncmp(btarget, "https://", 8) == 0) ? "url" : "path";
        check_report(r, bst, "bootstrap", "source=%s config=%s %s=%s", bsrc,
                     r->config_source[0] ? r->config_source : "default", kind,
                     btarget);
    }
    if (phone_server_running() && phone_server_error()[0] == 0)
        check_report(r, SSCU_CHK_OK, "phone_server", "running port=%d url=%s",
                     phone_server_port(), phone_server_url());
    else
        check_report(r, SSCU_CHK_WARN, "phone_server", "%s",
                     phone_server_error()[0] ? phone_server_error()
                                             : (phone_server_running()
                                                    ? "no LAN IP"
                                                    : "not running"));

    int dir_ok = probe_writable("/data/SecretStash/catalogs") &&
                 probe_writable(SSCU_UPDATER_DIR) &&
                 probe_writable("/data/pkg");
    check_report(r, dir_ok ? SSCU_CHK_OK : SSCU_CHK_FAIL, "dir_writable",
                 dir_ok ? "catalogs+updater+pkg probe=OK"
                        : "probe write failed");

    int backup_dir_ok = probe_writable(SSCU_BACKUP_DIR);
    check_report(r, backup_dir_ok ? SSCU_CHK_OK : SSCU_CHK_WARN, "backup_dir",
                 backup_dir_ok ? "backup dir writable" : "backup dir unavailable");

    char active[SSCU_ACTIVE_SCAN_MAX][96];
    int active_count = list_active_catalogs(active, SSCU_ACTIVE_SCAN_MAX);
    int missing_backups = 0;
    for (int i = 0; i < active_count; ++i) {
        char bak[512];
        snprintf(bak, sizeof(bak), "%s/%s.bak", SSCU_BACKUP_DIR, active[i]);
        if (!file_size(bak, NULL)) missing_backups++;
    }
    if (missing_backups == 0)
        check_report(r, SSCU_CHK_OK, "backups",
                     active_count > 0 ? "backup exists for active catalogs"
                                      : "no catalog files yet");
    else
        check_report(r, SSCU_CHK_WARN, "backups",
                     "missing backup for %d of %d catalogs", missing_backups,
                     active_count);

    if (active_count == 0) {
        check_report(r, SSCU_CHK_WARN, "catalogs",
                     "no active catalog files yet");
    } else {
        for (int i = 0; i < active_count; ++i) {
            char dst[512], cname[128];
            snprintf(dst, sizeof(dst), "/data/SecretStash/catalogs/%s", active[i]);
            snprintf(cname, sizeof(cname), "catalog_%.90s", active[i]);
            size_t sz = 0;
            int exists = file_size(dst, &sz);
            int json_ok = exists && file_looks_like_json(dst, 101);
            if (exists && sz > 100 && json_ok)
                check_report(r, SSCU_CHK_OK, cname, "size=%zu json_ok=1", sz);
            else
                check_report(r, SSCU_CHK_FAIL, cname,
                             "size=%zu exists=%d json_ok=%d", sz, exists, json_ok);
        }
    }

    int tmp_res = cleanup_tmp_files();
    if (tmp_res >= 0)
        check_report(r, SSCU_CHK_OK, "tmp_clean", "removed=%d", tmp_res);
    else
        check_report(r, SSCU_CHK_WARN, "tmp_clean", "some tmp files could not be removed");

    unsigned long long free_b = 0;
    if (sscu_free_bytes("/data", &free_b)) {
        unsigned long long mb = free_b / (1024ull * 1024ull);
        if (free_b >= 16ull * 1024ull * 1024ull)
            check_report(r, SSCU_CHK_OK, "free_space", "free=%lluMB", mb);
        else
            check_report(r, SSCU_CHK_WARN, "free_space", "low free=%lluMB", mb);
    } else {
        check_report(r, SSCU_CHK_WARN, "free_space",
                     "unknown (statvfs invalid/unavailable)");
    }

    size_t lsz = 0;
    if (file_size(SSCU_LAST_SYNC_PATH, &lsz) && lsz > 0) {
        char syncbuf[4096];
        int n = sscu_read_text_file(SSCU_LAST_SYNC_PATH, syncbuf, sizeof(syncbuf));
        int manifest_seen = (n > 0 && strstr(syncbuf, "\nmanifest=ok") != NULL) ||
                            (n > 0 && strncmp(syncbuf, "manifest=ok", 11) == 0);
        int manifest_ok = r->ui_mode[0] ? r->manifest_ok : manifest_seen;
        if (manifest_ok)
            check_report(r, SSCU_CHK_OK, "manifest", "manifest.json ok");
        else
            check_report(r, SSCU_CHK_WARN, "manifest",
                         "manifest missing");
        check_report(r, SSCU_CHK_OK, "last_sync_file", "present size=%zu", lsz);
    } else {
        int manifest_ok = r->ui_mode[0] ? r->manifest_ok : 0;
        check_report(r, manifest_ok ? SSCU_CHK_OK : SSCU_CHK_WARN, "manifest",
                     manifest_ok ? "manifest.json ok"
                                 : "manifest missing");
        check_report(r, SSCU_CHK_WARN, "last_sync_file",
                     "missing - run sync first");
    }
}

/* ------------------------------------------------------------------ */
/* Backup / atomic replace helpers                                     */
/* ------------------------------------------------------------------ */

/* Returns 1 if dst existed and backup succeeded, 0 if no dst, -1 on error. */
static int backup_existing_catalog(const char *dst, const char *name,
                                   SscuSyncResult *r)
{
    if (!file_size(dst, NULL)) return 0;
    mkdir(SSCU_BACKUP_DIR, 0777);
    char bak[512];
    snprintf(bak, sizeof(bak), "%s/%s.bak", SSCU_BACKUP_DIR, name);
    if (copy_file(dst, bak) != 0) {
        sscu_log("ERROR", "backup failed name=%s dst=%s", name, bak);
        return -1;
    }
    r->backups_count++;
    sscu_log("INFO", "backup created name=%s path=%s", name, bak);
    return 1;
}

static int verify_file_full(const char *path, unsigned long long exp_size,
                            const char *exp_sha, int require_json)
{
    size_t sz = 0;
    if (!file_size(path, &sz)) return 0;
    if (exp_size > 0 && sz != (size_t)exp_size) return 0;
    if (require_json && !file_looks_like_json(path, 101)) return 0;
    if (exp_sha && exp_sha[0]) {
        char actual[65] = {0};
        if (!sha256_file_matches(path, exp_sha, actual, sizeof(actual))) return 0;
    }
    return 1;
}

static void restore_backup(const char *dst, const char *name, int had_backup)
{
    if (!had_backup) {
        remove(dst);
        return;
    }
    char bak[512];
    snprintf(bak, sizeof(bak), "%s/%s.bak", SSCU_BACKUP_DIR, name);
    if (copy_file(bak, dst) == 0)
        sscu_log("INFO", "rollback name=%s result=OK source=backup", name);
    else
        sscu_log("ERROR", "rollback name=%s result=FAIL source=backup", name);
}

/* tmp was downloaded/created next to dst; validates post-rename and rolls back. */
static int replace_catalog_atomic(const char *tmp, const char *dst,
                                  const char *name, unsigned long long exp_size,
                                  const char *exp_sha, int require_json,
                                  SscuSyncResult *r)
{
    int had_backup = backup_existing_catalog(dst, name, r);
    if (had_backup < 0) {
        remove(tmp);
        return 0;
    }
    if (rename(tmp, dst) != 0) {
        sscu_log("ERROR", "atomic rename failed name=%s errno=%d", name, errno);
        remove(tmp);
        return 0;
    }
    if (!verify_file_full(dst, exp_size, exp_sha, require_json)) {
        sscu_log("ERROR",
                 "post-rename verify failed name=%s rollback=%s", name,
                 had_backup > 0 ? "backup" : "remove");
        restore_backup(dst, name, had_backup > 0);
        return 0;
    }
    size_t sz = 0;
    file_size(dst, &sz);
    sscu_record_catalog_time(name);
    sscu_log("INFO", "atomic write name=%s size=%zu readback=OK sha=%s", name,
             sz, (exp_sha && exp_sha[0]) ? "verified" : "n/a");
    return 1;
}

static int replace_catalog_from_local(const char *src, const char *dst,
                                      const char *name, SscuSyncResult *r)
{
    size_t src_sz = 0;
    if (!file_size(src, &src_sz)) return 0;
    int had_backup = backup_existing_catalog(dst, name, r);
    if (had_backup < 0) return 0;
    if (copy_file(src, dst) != 0) return 0;
    if (!verify_file_full(dst, src_sz, "", 1)) {
        sscu_log("ERROR", "post-copy verify failed name=%s rollback=FAIL", name);
        restore_backup(dst, name, had_backup > 0);
        return 0;
    }
    sscu_record_catalog_time(name);
    sscu_log("INFO", "atomic write name=%s size=%zu readback=OK source=local",
             name, src_sz);
    return 1;
}

static int file_has_pkg_magic(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    unsigned char m[4];
    size_t n = fread(m, 1, 4, f);
    fclose(f);
    return n == 4 && m[0] == 0x7F && m[1] == 0x43 && m[2] == 0x4E &&
           m[3] == 0x54;
}

/* ------------------------------------------------------------------ */
/* Result formatting                                                   */
/* ------------------------------------------------------------------ */

const char *sscu_app_state_name(int state)
{
    switch (state) {
    case SSCU_APP_NONE: return "none";
    case SSCU_APP_UNAVAILABLE: return "unavailable";
    case SSCU_APP_DOWNLOAD_FAILED: return "download_failed";
    case SSCU_APP_SIZE_MISMATCH: return "size_mismatch";
    case SSCU_APP_HASH_MISMATCH: return "hash_mismatch";
    case SSCU_APP_NO_SPACE: return "no_space";
    case SSCU_APP_BAD_MAGIC: return "bad_magic";
    case SSCU_APP_SAVED_TO_PKG: return "saved_to_pkg";
    case SSCU_APP_INSTALLED_PENDING: return "installed_pending";
    default: return "unavailable";
    }
}

static const char *legacy_catalog_status(const char *s)
{
    if (strcmp(s, "unchanged") == 0 || strcmp(s, "updated") == 0 ||
        strcmp(s, "remote") == 0)
        return "remote";
    return "failed";
}

static void write_last_sync(const SscuSyncResult *r, const char *app_update)
{
    FILE *log = fopen(SSCU_LAST_SYNC_PATH, "wb");
    if (!log) return;
    fprintf(log,
            "version=%s\n"
            "ui=%s\n"
            "ok=%d\n"
            "fail=%d\n"
            "dialog_init=%d\n"
            "net_init=%d\n"
            "manifest=%s\n"
            "source_host=%s\n"
            "app_source=%s\n"
            "updated=%d\n"
            "unchanged=%d\n"
            "failed=%d\n"
            "backups=%d\n"
            "source=%s\n"
            "base_url=%s\n"
            "mirror_url=%s\n"
            "config_source=%s\n"
            "bootstrap=%s\n"
            "manifest_url=%s\n"
            "checks_ok=%d\n"
            "checks_warn=%d\n"
            "checks_fail=%d\n"
            "timestamp=%lld\n",
            SSCU_VERSION, r->ui_mode[0] ? r->ui_mode : "gui", r->ok, r->fail,
            r->dialog_init, r->net_init, r->manifest_ok ? "ok" : "missing",
            r->source_host[0] ? r->source_host : "none",
            r->app_source[0] ? r->app_source : "none", r->updated_count,
            r->unchanged_count, r->failed_count,
            r->backups_count, r->source, r->base_url, r->mirror_url,
            r->config_source,
            r->bootstrap_source[0] ? r->bootstrap_source : "none",
            r->manifest_url, r->checks_ok, r->checks_warn, r->checks_fail,
            (long long)time(NULL));
    for (int i = 0; i < r->check_count; ++i) {
        fprintf(log, "check_%s=%s\n", r->checks[i].name,
                sscu_check_label(r->checks[i].status));
    }
    for (int i = 0; i < r->catalog_count; ++i) {
        fprintf(log, "catalog=%s:%s\n", r->catalogs[i].name,
                r->catalogs[i].status);
        fprintf(log, "%s=%s\n", r->catalogs[i].name,
                legacy_catalog_status(r->catalogs[i].status));
    }
    for (int i = 0; i < r->custom_count; ++i) {
        fprintf(log, "source_custom=%s:%s\n", r->custom[i].name,
                r->custom[i].status);
    }
    fprintf(log, "app_update=%s\n", app_update);
    if (r->remote_version[0])
        fprintf(log, "app_remote_version=%s\n", r->remote_version);
    fprintf(log, "log_path=%s\n", SSCU_LOG_PATH);
    fclose(log);
}

/* ------------------------------------------------------------------ */
/* Custom source processing during sync                                */
/* ------------------------------------------------------------------ */

static void note_host(const char *host, int *used_base, int *used_mirror)
{
    if (!host) return;
    if (strcmp(host, "base") == 0) (*used_base)++;
    else if (strcmp(host, "mirror") == 0) (*used_mirror)++;
}

static void process_custom_sources(SscuSyncResult *r, int *used_base,
                                   int *used_mirror)
{
    SscuSourceList list;
    int n = sscu_load_sources(&list);
    r->custom_count = 0;
    if (n <= 0) return;

    for (int i = 0; i < n && i < SSCU_MAX_CUSTOM; ++i) {
        const char *src = list.items[i];
        char name[64];
        sscu_derive_custom_name(src, i, name, sizeof(name));
        SscuCustomResult *cr = &r->custom[r->custom_count];
        memset(cr, 0, sizeof(*cr));
        snprintf(cr->source, sizeof(cr->source), "%s", src);
        snprintf(cr->name, sizeof(cr->name), "%s", name);
        snprintf(cr->detail, sizeof(cr->detail), "pending");
        snprintf(cr->status, sizeof(cr->status), "fail");

        char pmsg[180];
        snprintf(pmsg, sizeof(pmsg), "Przetwarzam wlasne zrodlo: %s", name);
        progress(pmsg, 46 + (i * 12) / (n > 0 ? n : 1));

        char dst[512];
        snprintf(dst, sizeof(dst), "/data/SecretStash/catalogs/%s", name);
        int is_url = (strncmp(src, "http://", 7) == 0 ||
                      strncmp(src, "https://", 8) == 0);

        if (is_url) {
            if (!r->net_init) {
                snprintf(cr->detail, sizeof(cr->detail), "no_network");
                sscu_log("WARN", "source_custom=%s:fail reason=no_network url=%s",
                         name, src);
            } else {
                unsigned long long free_b = 0;
                if (sscu_free_bytes("/data", &free_b) &&
                    free_b < 8ull * 1024ull * 1024ull) {
                    snprintf(cr->detail, sizeof(cr->detail), "no_space");
                    sscu_log("WARN",
                             "source_custom=%s:fail reason=no_space url=%s",
                             name, src);
                } else {
                    char tmp[600];
                    snprintf(tmp, sizeof(tmp), "%s.tmp", dst);
                    char label[96];
                    snprintf(label, sizeof(label), "custom:%s", name);
                    size_t sz = 0;
                    int rc = http_download_tries(src, tmp, CATALOG_MAX_BYTES,
                                                 label, &sz, 1);
                    if (rc != 0) {
                        snprintf(cr->detail, sizeof(cr->detail), "download_failed");
                        sscu_log("WARN",
                                 "source_custom=%s:fail reason=download_failed url=%s",
                                 name, src);
                    } else if (sz <= 100 || !file_looks_like_json(tmp, 101)) {
                        remove(tmp);
                        snprintf(cr->detail, sizeof(cr->detail), "invalid_json");
                        sscu_log("WARN",
                                 "source_custom=%s:fail reason=invalid_json size=%zu",
                                 name, sz);
                    } else if (replace_catalog_atomic(tmp, dst, name, sz, "", 1,
                                                      r)) {
                        snprintf(cr->status, sizeof(cr->status), "remote");
                        snprintf(cr->detail, sizeof(cr->detail), "bytes=%zu", sz);
                        sscu_log("INFO",
                                 "source_custom=%s:remote bytes=%zu dst=%s", name,
                                 sz, dst);
                        r->updated_count++;
                    } else {
                        remove(tmp);
                        snprintf(cr->detail, sizeof(cr->detail), "replace_failed");
                        sscu_log("ERROR",
                                 "source_custom=%s:fail reason=replace_failed",
                                 name);
                    }
                }
            }
        } else {
            size_t src_sz = 0;
            if (!file_size(src, &src_sz)) {
                snprintf(cr->detail, sizeof(cr->detail), "missing_file");
                sscu_log("WARN", "source_custom=%s:fail reason=missing_file path=%s",
                         name, src);
            } else if (src_sz <= 100 || src_sz > CATALOG_MAX_BYTES ||
                       !file_looks_like_json(src, 101)) {
                snprintf(cr->detail, sizeof(cr->detail), "invalid_json");
                sscu_log("WARN",
                         "source_custom=%s:fail reason=invalid_json size=%zu path=%s",
                         name, src_sz, src);
            } else if (replace_catalog_from_local(src, dst, name, r)) {
                snprintf(cr->status, sizeof(cr->status), "local");
                snprintf(cr->detail, sizeof(cr->detail), "bytes=%zu", src_sz);
                sscu_log("INFO", "source_custom=%s:local bytes=%zu dst=%s", name,
                         src_sz, dst);
                r->updated_count++;
            } else {
                snprintf(cr->detail, sizeof(cr->detail), "copy_failed");
                sscu_log("ERROR", "source_custom=%s:fail reason=copy_failed", name);
            }
        }
        r->custom_count++;
    }
}

/* ------------------------------------------------------------------ */
/* Main sync flow                                                      */
/* ------------------------------------------------------------------ */

void sscu_run_sync(SscuSyncResult *r)
{
    if (!r) return;
    memset(r, 0, sizeof(*r));
    snprintf(r->ui_mode, sizeof(r->ui_mode), "%s", g_ui_mode);
    snprintf(r->pkg_path, sizeof(r->pkg_path), "%s", SSCU_PKG_PATH);
    r->dialog_init = g_dialog_init;

    uint64_t t_start = now_ms();
    sscu_ensure_dirs();
    sscu_log("INFO", "sync start version=%s title_id=%s ui=%s log=%s",
             SSCU_VERSION, SSCU_TITLE_ID, r->ui_mode, SSCU_LOG_PATH);
    progress("Lacze z serwerem...", 2);

    r->net_init = http_init();
    sscu_log(r->net_init ? "INFO" : "WARN", "net init result=%d", r->net_init);

    sscu_resolve_config(r->base_url, sizeof(r->base_url), r->mirror_url,
                        sizeof(r->mirror_url), r->manifest_url,
                        sizeof(r->manifest_url), r->config_source,
                        sizeof(r->config_source), r->bootstrap_source,
                        sizeof(r->bootstrap_source), r->net_init);
    unsigned long long free_start = 0;
    int free_ok = sscu_free_bytes("/data", &free_start);
    sscu_log("INFO",
             "bootstrap source=%s config_base_url=%s mirror=%s manifest_url=%s source=%s free_bytes=%llu",
             r->bootstrap_source[0] ? r->bootstrap_source : "none",
             r->base_url, r->mirror_url[0] ? r->mirror_url : "none",
             r->manifest_url[0] ? r->manifest_url : "none",
             r->config_source, free_ok ? free_start : 0ull);

    int used_base = 0, used_mirror = 0;
    Manifest man;
    memset(&man, 0, sizeof(man));
    r->manifest_ok = 0;
    if (r->net_init) {
        const char *manifest_target =
            r->manifest_url[0] ? r->manifest_url : "manifest.json";
        FetchSpec ms = { manifest_target, MANIFEST_MAX_BYTES, "manifest.json",
                         1, 0, 0, "", 2 };
        size_t msz = 0;
        char mhost[16] = {0};
        int merr = 0;
        if (fetch_with_mirror(r->base_url, r->mirror_url, &ms, MANIFEST_TMP,
                              &msz, mhost, sizeof(mhost), &merr) == 0) {
            note_host(mhost, &used_base, &used_mirror);
            static char mbuf[MANIFEST_MAX_BYTES + 1];
            FILE *mf = fopen(MANIFEST_TMP, "rb");
            size_t got = 0;
            if (mf) {
                got = fread(mbuf, 1, MANIFEST_MAX_BYTES, mf);
                fclose(mf);
            }
            remove(MANIFEST_TMP);
            mbuf[got] = 0;
            if (got > 0 && parse_manifest(mbuf, &man)) {
                r->manifest_ok = 1;
                sscu_log("INFO",
                         "manifest fetch=ok host=%s bytes=%zu app=%d catalogs=%d",
                         mhost, got, man.has_app, man.cat_count);
            } else {
                sscu_log("WARN", "manifest parse=FAIL bytes=%zu catalog_sync=skipped",
                         got);
            }
        } else {
            sscu_log("WARN", "manifest fetch=FAIL catalog_sync=skipped err=%d", merr);
        }
    }
    if (!r->manifest_ok) sscu_log("WARN", "manifest_missing catalog_sync=skipped");

    /* ---------------- catalogs (manifest-driven; no bundled default) -------- */
    if (r->manifest_ok) {
        int mcount = man.cat_count;
        if (mcount == 0)
            sscu_log("INFO", "manifest catalogs=0 built_in=none");
        for (int j = 0; j < mcount; ++j) {
            const ManifestCat *mc = &man.cats[j];
            const char *name = mc->name;
            char pmsg[180];
            snprintf(pmsg, sizeof(pmsg), "Sprawdzam: %s", name);
            progress(pmsg, 10 + (j * 32) / (mcount > 0 ? mcount : 1));

            char dst[512], tmp[600];
            snprintf(dst, sizeof(dst), "/data/SecretStash/catalogs/%s", name);
            snprintf(tmp, sizeof(tmp), "%s.tmp", dst);

            size_t lsz = 0;
            int local_exists = file_size(dst, &lsz);
            int unchanged = 0;
            if (local_exists && lsz == (size_t)mc->size) {
                char actual[65] = {0};
                if (sha256_file_matches(dst, mc->sha256, actual,
                                        sizeof(actual))) {
                    unchanged = 1;
                    sscu_log("INFO",
                             "catalog %s status=unchanged size=%zu sha=%.12s",
                             name, lsz, actual);
                } else {
                    sscu_log("INFO",
                             "catalog %s local_changed size=%zu sha_actual=%.12s sha_manifest=%.12s",
                             name, lsz, actual, mc->sha256);
                }
            } else if (local_exists) {
                sscu_log("INFO",
                         "catalog %s local_size=%zu manifest_size=%llu differs",
                         name, lsz, mc->size);
            }

            if (unchanged) {
                sscu_record_catalog_time(name);
                result_add_catalog(r, name, "unchanged");
                r->unchanged_count++;
                r->remote_count++;
                r->ok++;
                continue;
            }

            unsigned long long free_b = 0;
            int free_available = sscu_free_bytes("/data", &free_b);
            int no_space = free_available &&
                           free_b < mc->size + DISK_MARGIN_BYTES;
            int downloaded = 0;
            if (no_space) {
                sscu_log("WARN",
                         "catalog %s download skipped reason=no_space expected=%llu free=%llu",
                         name, mc->size, free_b);
            } else {
                FetchSpec cs = { mc->path, CATALOG_MAX_BYTES, name, 1, 1,
                                 mc->size, "", 101 };
                snprintf(cs.expect_sha, sizeof(cs.expect_sha), "%s",
                         mc->sha256);
                size_t dsz = 0;
                char host[16] = {0};
                int err = 0;
                progress(pmsg, 13 + (j * 32) / (mcount > 0 ? mcount : 1));
                if (fetch_with_mirror(r->base_url, r->mirror_url, &cs, tmp,
                                      &dsz, host, sizeof(host), &err) == 0) {
                    note_host(host, &used_base, &used_mirror);
                    if (replace_catalog_atomic(tmp, dst, name, mc->size,
                                               mc->sha256, 1, r)) {
                        downloaded = 1;
                        result_add_catalog(r, name, "updated");
                        r->updated_count++;
                        r->remote_count++;
                        r->ok++;
                        sscu_log("INFO",
                                 "catalog %s status=updated size=%zu sha=%.12s host=%s",
                                 name, dsz, mc->sha256, host);
                    } else {
                        sscu_log("ERROR",
                                 "catalog %s status=failed reason=replace_verify host=%s",
                                 name, host);
                    }
                } else {
                    sscu_log("WARN",
                             "catalog %s download=FAIL err=%d size_mismatch_sha_mismatch_or_net",
                             name, err);
                }
            }

            if (!downloaded) {
                result_add_catalog(r, name, "failed");
                r->failed_count++;
                r->fail++;
                if (local_exists && file_looks_like_json(dst, 101))
                    sscu_log("WARN",
                             "catalog %s status=failed kept_old=1 reason=%s",
                             name, no_space ? "no_space" : "download_or_verify");
                else
                    sscu_log("ERROR",
                             "catalog %s status=failed reason=%s",
                             name, no_space ? "no_space" : "download_or_verify");
            }
        }
    } else {
        sscu_log("WARN", "catalog sync skipped reason=manifest_missing");
    }

    /* source classification for legacy fields */
    if (r->catalog_count == 0)
        snprintf(r->source, sizeof(r->source), "none");
    else if (r->remote_count == r->catalog_count)
        snprintf(r->source, sizeof(r->source), "remote");
    else if (r->remote_count == 0)
        snprintf(r->source, sizeof(r->source), "none");
    else
        snprintf(r->source, sizeof(r->source), "mixed");

    /* ---------------- custom sources ---------------- */
    process_custom_sources(r, &used_base, &used_mirror);

    /* ---------------- checks ---------------- */
    progress("Sprawdzam pliki i kontrole...", 60);
    sscu_run_checks(r);

    /* ---------------- app update ---------------- */
    progress("Sprawdzam aktualizacje aplikacji...", 72);
    int app_state = SSCU_APP_UNAVAILABLE;
    snprintf(r->app_source, sizeof(r->app_source), "none");

    int has_app = 0;
    char app_ver[32] = {0}, app_url[512] = {0}, app_sha[80] = {0};
    unsigned long long app_size = 0;
    int app_has_size = 0, app_has_sha = 0;

    if (r->manifest_ok && man.has_app) {
        snprintf(app_ver, sizeof(app_ver), "%s", man.app_version);
        snprintf(app_url, sizeof(app_url), "%s", man.app_url);
        app_size = man.app_size;
        app_has_size = man.app_has_size;
        snprintf(app_sha, sizeof(app_sha), "%s", man.app_sha);
        app_has_sha = man.app_has_sha;
        has_app = 1;
        snprintf(r->app_source, sizeof(r->app_source), "manifest");
    } else if (r->net_init) {
        FetchSpec us = { "update.json", UPDATE_JSON_MAX_BYTES, "update.json",
                         1, 0, 0, "", 2 };
        size_t jsz = 0;
        char uhost[16] = {0};
        int uerr = 0;
        if (fetch_with_mirror(r->base_url, r->mirror_url, &us, UPDATE_JSON_TMP,
                              &jsz, uhost, sizeof(uhost), &uerr) == 0) {
            note_host(uhost, &used_base, &used_mirror);
            static char jbuf[UPDATE_JSON_MAX_BYTES + 1];
            FILE *jf = fopen(UPDATE_JSON_TMP, "rb");
            size_t got = 0;
            if (jf) {
                got = fread(jbuf, 1, UPDATE_JSON_MAX_BYTES, jf);
                fclose(jf);
            }
            remove(UPDATE_JSON_TMP);
            if (got > 0) {
                jbuf[got] = 0;
                char sha[80] = {0};
                unsigned long long sz = 0;
                if (json_get_string(jbuf, "version", app_ver, sizeof(app_ver)) &&
                    app_ver[0] &&
                    json_get_string(jbuf, "url", app_url, sizeof(app_url)) &&
                    app_url[0]) {
                    has_app = 1;
                    snprintf(r->app_source, sizeof(r->app_source), "update_json");
                    if (json_get_number(jbuf, "size", &sz)) {
                        app_has_size = 1;
                        app_size = sz;
                    }
                    if (json_get_string(jbuf, "sha256", sha, sizeof(sha)) &&
                        sha[0]) {
                        app_has_sha = 1;
                        snprintf(app_sha, sizeof(app_sha), "%s", sha);
                    }
                }
            }
        } else {
            sscu_log("WARN", "update.json fetch=FAIL err=%d", uerr);
        }
    }

    if (!has_app) {
        app_state = SSCU_APP_UNAVAILABLE;
        sscu_log("INFO", "app update decision=unavailable source=%s",
                 r->app_source);
        check_report(r, SSCU_CHK_WARN, "update_manifest",
                     "unavailable (no manifest app/update.json)");
    } else {
        int ver_parse[3];
        if (!parse_version(app_ver, ver_parse)) {
            app_state = SSCU_APP_UNAVAILABLE;
            sscu_log("WARN", "app update malformed version='%s' decision=unavailable",
                     app_ver);
            check_report(r, SSCU_CHK_WARN, "update_manifest",
                         "malformed version source=%s", r->app_source);
        } else {
            snprintf(r->remote_version, sizeof(r->remote_version), "%s", app_ver);
            check_report(r, SSCU_CHK_OK, "update_manifest",
                         "version=%s current=%s source=%s size=%s sha256=%s",
                         app_ver, SSCU_VERSION, r->app_source,
                         app_has_size ? "present" : "absent",
                         app_has_sha ? "present" : "absent");
            if (!version_is_newer(app_ver, SSCU_VERSION)) {
                app_state = SSCU_APP_NONE;
                sscu_log("INFO", "app update remote=%s current=%s decision=none source=%s",
                         app_ver, SSCU_VERSION, r->app_source);
            } else {
                sscu_log("INFO",
                         "app update remote=%s current=%s decision=update source=%s size=%llu sha=%s",
                         app_ver, SSCU_VERSION, r->app_source,
                         app_has_size ? app_size : 0ull,
                         app_has_sha ? "present" : "absent");
                unsigned long long free_b = 0;
                int free_available = sscu_free_bytes("/data", &free_b);
                unsigned long long need = (app_has_size ? app_size : 8ull * 1024ull * 1024ull) +
                                          DISK_MARGIN_BYTES;
                if (free_available && free_b < need) {
                    app_state = SSCU_APP_NO_SPACE;
                    sscu_log("WARN",
                             "app update no_space need=%llu free=%llu decision=no_space",
                             need, free_b);
                    check_report(r, SSCU_CHK_WARN, "free_space",
                                 "insufficient for pkg need=%lluMB free=%lluMB",
                                 need / (1024ull * 1024ull),
                                 free_b / (1024ull * 1024ull));
                } else {
                    char pkg_tmp[600];
                    snprintf(pkg_tmp, sizeof(pkg_tmp), "%s.tmp", r->pkg_path);
                    FetchSpec ps = { app_url, PKG_MAX_BYTES, "app_update.pkg", 0,
                                     app_has_size, app_size, "", 1 };
                    if (app_has_sha)
                        snprintf(ps.expect_sha, sizeof(ps.expect_sha), "%s",
                                 app_sha);
                    progress("Pobieram aktualizacje aplikacji...", 88);
                    size_t psz = 0;
                    char phost[16] = {0};
                    int perr = 0;
                    if (fetch_with_mirror(r->base_url, r->mirror_url, &ps,
                                          pkg_tmp, &psz, phost, sizeof(phost),
                                          &perr) != 0) {
                        remove(pkg_tmp);
                        if (perr == FETCH_ERR_SIZE) {
                            app_state = SSCU_APP_SIZE_MISMATCH;
                            check_report(r, SSCU_CHK_FAIL, "pkg_size",
                                         "expected=%llu actual mismatch",
                                         app_size);
                        } else if (perr == FETCH_ERR_SHA) {
                            app_state = SSCU_APP_HASH_MISMATCH;
                            check_report(r, SSCU_CHK_FAIL, "pkg_sha256",
                                         "mismatch expected=%.12s", app_sha);
                        } else {
                            app_state = SSCU_APP_DOWNLOAD_FAILED;
                        }
                        sscu_log("ERROR", "app update download/verify failed err=%d state=%s",
                                 perr, sscu_app_state_name(app_state));
                    } else {
                        note_host(phost, &used_base, &used_mirror);
                        if (app_has_size)
                            check_report(r, SSCU_CHK_OK, "pkg_size",
                                         "expected=%llu actual=%zu", app_size,
                                         psz);
                        if (app_has_sha)
                            check_report(r, SSCU_CHK_OK, "pkg_sha256",
                                         "match %.12s", app_sha);
                        if (!file_has_pkg_magic(pkg_tmp)) {
                            remove(pkg_tmp);
                            app_state = SSCU_APP_BAD_MAGIC;
                            check_report(r, SSCU_CHK_FAIL, "pkg_magic",
                                         "expected 7F434E54 (PS4 PKG) not found");
                            sscu_log("ERROR",
                                     "app update pkg_magic=BAD decision=bad_magic host=%s",
                                     phost);
                        } else {
                            check_report(r, SSCU_CHK_OK, "pkg_magic",
                                         "7F434E54 PS4 PKG");
                            if (rename(pkg_tmp, r->pkg_path) != 0) {
                                remove(pkg_tmp);
                                app_state = SSCU_APP_DOWNLOAD_FAILED;
                                sscu_log("ERROR",
                                         "app update pkg rename failed errno=%d",
                                         errno);
                            } else {
                                app_state = SSCU_APP_SAVED_TO_PKG;
                                sscu_log("INFO",
                                         "app update pkg saved path=%s bytes=%zu host=%s",
                                         r->pkg_path, psz, phost);
                            }
                        }
                    }
                }
            }
        }
    }

    progress("Finalizuje...", 98);

    /* Log + last_sync BEFORE install so data stays safe if install crashes. */
    if (app_state == SSCU_APP_SAVED_TO_PKG) {
        snprintf(r->app_update, sizeof(r->app_update), "pending");
        write_last_sync(r, "pending");
        sscu_log("INFO", "install pending path=%s", r->pkg_path);
        int32_t init_rc = sceAppInstUtilInitialize();
        sscu_log("INFO", "AppInstUtilInitialize rc=0x%08X", (unsigned)init_rc);
        if (init_rc >= 0) {
            int32_t inst_rc = sceAppInstUtilAppInstallPkg(r->pkg_path, NULL);
            sscu_log("INFO", "AppInstallPkg rc=0x%08X", (unsigned)inst_rc);
            int32_t term_rc = sceAppInstUtilTerminate();
            sscu_log("INFO", "AppInstUtilTerminate rc=0x%08X", (unsigned)term_rc);
            if (inst_rc >= 0) {
                app_state = SSCU_APP_INSTALLED_PENDING;
                check_report(r, SSCU_CHK_OK, "install_api",
                             "installed_pending rc=0x%08X", (unsigned)inst_rc);
            } else {
                app_state = SSCU_APP_SAVED_TO_PKG;
                check_report(r, SSCU_CHK_WARN, "install_api",
                             "failed rc=0x%08X fallback=saved_to_pkg",
                             (unsigned)inst_rc);
            }
        } else {
            app_state = SSCU_APP_SAVED_TO_PKG;
            check_report(r, SSCU_CHK_WARN, "install_api",
                         "init failed rc=0x%08X fallback=saved_to_pkg",
                         (unsigned)init_rc);
        }
    }

    r->app_state = app_state;
    snprintf(r->app_update, sizeof(r->app_update), "%s",
             sscu_app_state_name(app_state));
    if (used_base > 0 && used_mirror > 0)
        snprintf(r->source_host, sizeof(r->source_host), "mixed");
    else if (used_mirror > 0)
        snprintf(r->source_host, sizeof(r->source_host), "mirror");
    else if (used_base > 0)
        snprintf(r->source_host, sizeof(r->source_host), "base");
    else
        snprintf(r->source_host, sizeof(r->source_host), "none");

    uint64_t elapsed = now_ms() - t_start;
    sscu_log("INFO",
             "final summary ok=%d fail=%d manifest=%s source_host=%s app_source=%s updated=%d unchanged=%d failed=%d backups=%d app_update=%s checks=%d/%d/%d total_ms=%llu",
             r->ok, r->fail, r->manifest_ok ? "ok" : "missing",
             r->source_host, r->app_source, r->updated_count,
             r->unchanged_count, r->failed_count,
             r->backups_count, r->app_update, r->checks_ok, r->checks_warn,
             r->checks_fail, (unsigned long long)elapsed);
    write_last_sync(r, r->app_update);
    progress("Gotowe!", 100);
}
