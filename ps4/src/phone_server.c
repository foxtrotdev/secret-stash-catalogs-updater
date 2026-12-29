#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <orbis/libkernel.h>

#include "phone_server.h"
#include "sscu_core.h"

#define PHONE_PORTS 3
static const int PHONE_PORT_LIST[PHONE_PORTS] = { 8767, 8768, 8769 };
#define PHONE_MAX_JSON (512 * 1024)
#define PHONE_MAX_BODY (600 * 1024)
#define PHONE_MAX_REQUEST (PHONE_MAX_BODY + 16 * 1024)
#define PHONE_MAX_RESPONSE 8192
#define PHONE_TIMEOUT_MS 8000

static int g_listen_fd = -1;
static int g_port = 0;
static int g_running = 0;
static char g_lan_ip[32] = "";
static char g_url[64] = "";
static char g_error[64] = "";
static uint64_t g_next_ip_retry = 0;

static int g_conn_fd = -1;
static int g_state = 0; /* 0 = idle, 1 = receiving, 2 = sending */
static char g_req[PHONE_MAX_REQUEST + 1];
static size_t g_req_len = 0;
static char g_json[PHONE_MAX_JSON + 1];
static char g_resp[PHONE_MAX_RESPONSE + 1];
static size_t g_resp_len = 0;
static size_t g_resp_off = 0;
static uint64_t g_deadline = 0;

static uint64_t phone_now_ms(void)
{
    static uint64_t freq = 0;
    if (freq == 0) freq = sceKernelGetProcessTimeCounterFrequency();
    uint64_t cnt = sceKernelGetProcessTimeCounter();
    if (freq == 0) return cnt;
    return (cnt / freq) * 1000ull + ((cnt % freq) * 1000ull) / freq;
}

static void set_nonblock(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) flags = 0;
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

/* Zero-timeout readiness checks: never block the UI loop on sockets. */
static int fd_ready(int fd, int for_write)
{
    if (fd < 0) return 0;
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 0;
    int r = select(fd + 1, for_write ? NULL : &fds,
                   for_write ? &fds : NULL, NULL, &tv);
    if (r <= 0) return 0;
    return FD_ISSET(fd, &fds) ? 1 : 0;
}

static void trim_ip_text(char *s)
{
    char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n'))
        s[--len] = 0;
}

static int valid_ipv4(const char *text, char *out, size_t outsz)
{
    if (!text || !out || outsz < 8) return 0;
    char buf[64];
    snprintf(buf, sizeof(buf), "%s", text);
    trim_ip_text(buf);
    struct in_addr addr;
    if (inet_pton(AF_INET, buf, &addr) != 1) return 0;
    uint32_t host = ntohl(addr.s_addr);
    if (host == 0 || (host >> 24) == 127) return 0;
    snprintf(out, outsz, "%s", buf);
    return 1;
}

static int find_ip_config_file(const char *path, char *out, size_t outsz)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char line[256];
    int found = 0;
    while (fgets(line, sizeof(line), f)) {
        trim_ip_text(line);
        if (line[0] == 0 || line[0] == '#' || line[0] == ';') continue;
        const char *eq = strchr(line, '=');
        if (!eq) continue;
        char key[64];
        size_t klen = (size_t)(eq - line);
        if (klen >= sizeof(key)) klen = sizeof(key) - 1;
        memcpy(key, line, klen);
        key[klen] = 0;
        trim_ip_text(key);
        if (strcmp(key, "lan_ip") == 0 &&
            valid_ipv4(eq + 1, out, outsz)) {
            found = 1;
            break;
        }
    }
    fclose(f);
    return found;
}

static int find_ip_plain_file(const char *path, char *out, size_t outsz)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char line[128];
    int found = 0;
    if (fgets(line, sizeof(line), f)) {
        if (valid_ipv4(line, out, outsz)) found = 1;
    }
    fclose(f);
    return found;
}

static int find_lan_ip_ifaddrs(char *out, size_t outsz)
{
    if (!out || outsz < 8) return 0;
    out[0] = 0;
    struct ifaddrs *ifaddr = NULL;
    if (getifaddrs(&ifaddr) != 0) return 0;
    int found = 0;
    for (struct ifaddrs *ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next) {
        if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
        if (ifa->ifa_flags & IFF_LOOPBACK) continue;
        struct sockaddr_in *sa = (struct sockaddr_in *)ifa->ifa_addr;
        char buf[32];
        if (!inet_ntop(AF_INET, &sa->sin_addr, buf, sizeof(buf))) continue;
        if (valid_ipv4(buf, out, outsz)) {
            found = 1;
            break;
        }
    }
    freeifaddrs(ifaddr);
    return found;
}

static int find_lan_ip_udp(char *out, size_t outsz, char *target, size_t tsz)
{
    static const struct { const char *ip; int port; } targets[] = {
        { "8.8.8.8", 53 },
        { "1.1.1.1", 53 },
        { "192.168.1.1", 80 },
        { "10.0.0.1", 53 },
    };
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd < 0) continue;
        struct sockaddr_in dst;
        memset(&dst, 0, sizeof(dst));
        dst.sin_family = AF_INET;
        dst.sin_port = htons((uint16_t)targets[i].port);
        inet_pton(AF_INET, targets[i].ip, &dst.sin_addr);
        if (connect(fd, (struct sockaddr *)&dst, sizeof(dst)) == 0) {
            struct sockaddr_in local;
            memset(&local, 0, sizeof(local));
            socklen_t len = sizeof(local);
            if (getsockname(fd, (struct sockaddr *)&local, &len) == 0 &&
                local.sin_family == AF_INET) {
                char buf[32];
                if (inet_ntop(AF_INET, &local.sin_addr, buf, sizeof(buf)) &&
                    valid_ipv4(buf, out, outsz)) {
                    if (target && tsz)
                        snprintf(target, tsz, "%s:%d", targets[i].ip,
                                 targets[i].port);
                    close(fd);
                    return 1;
                }
            }
        }
        close(fd);
    }
    return 0;
}

/* Order: config.txt lan_ip=, lan_ip.txt, getifaddrs, UDP connect trick. */
static int detect_lan_ip(char *out, size_t outsz, char *source, size_t ssz,
                         char *target, size_t tsz)
{
    if (source && ssz) source[0] = 0;
    if (target && tsz) target[0] = 0;
    char cfg_path[512];
    snprintf(cfg_path, sizeof(cfg_path), "%s/config.txt", SSCU_UPDATER_DIR);
    if (find_ip_config_file(cfg_path, out, outsz)) {
        if (source && ssz) snprintf(source, ssz, "config");
        if (target && tsz) snprintf(target, tsz, "config.txt");
        return 1;
    }
    char plain_path[512];
    snprintf(plain_path, sizeof(plain_path), "%s/lan_ip.txt", SSCU_UPDATER_DIR);
    if (find_ip_plain_file(plain_path, out, outsz)) {
        if (source && ssz) snprintf(source, ssz, "config");
        if (target && tsz) snprintf(target, tsz, "lan_ip.txt");
        return 1;
    }
    if (find_lan_ip_ifaddrs(out, outsz)) {
        if (source && ssz) snprintf(source, ssz, "ifaddrs");
        if (target && tsz) snprintf(target, tsz, "getifaddrs");
        return 1;
    }
    if (find_lan_ip_udp(out, outsz, target, tsz)) {
        if (source && ssz) snprintf(source, ssz, "udp");
        return 1;
    }
    out[0] = 0;
    return 0;
}

int phone_server_running(void) { return g_running; }
int phone_server_port(void) { return g_port; }
const char *phone_server_url(void) { return g_url; }
const char *phone_server_error(void) { return g_error; }

int phone_server_start(void)
{
    if (g_running) return 1;
    g_error[0] = 0;
    g_lan_ip[0] = 0;
    g_url[0] = 0;
    if (!sscu_net_init_base()) {
        snprintf(g_error, sizeof(g_error), "No network");
        sscu_log("WARN", "phone server start failed reason=net_init");
        return 0;
    }
    char source[16] = "none";
    char target[48] = "";
    int have_ip = detect_lan_ip(g_lan_ip, sizeof(g_lan_ip), source,
                                sizeof(source), target, sizeof(target));
    if (have_ip) {
        sscu_log("INFO", "lan_ip=%s source=%s detail=%s", g_lan_ip, source,
                 target);
    } else {
        g_lan_ip[0] = 0;
        snprintf(g_error, sizeof(g_error), "No LAN IP");
        sscu_log("WARN", "phone server lan_ip=none source=none reason=no_lan_ip");
    }
    for (int i = 0; i < PHONE_PORTS; ++i) {
        int port = PHONE_PORT_LIST[i];
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) continue;
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons((uint16_t)port);
        if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
            listen(fd, 4) != 0) {
            close(fd);
            continue;
        }
        set_nonblock(fd);
        g_listen_fd = fd;
        g_port = port;
        g_running = 1;
        g_conn_fd = -1;
        g_state = 0;
        g_req_len = 0;
        g_next_ip_retry = 0;
        if (have_ip) {
            snprintf(g_url, sizeof(g_url), "http://%s:%d/", g_lan_ip, g_port);
        } else {
            snprintf(g_url, sizeof(g_url), "http://<PS4-IP>:%d/", g_port);
        }
        sscu_log("INFO", "phone server start url=%s port=%d lan_ip=%s source=%s",
                 g_url, g_port, have_ip ? g_lan_ip : "none", source);
        return 1;
    }
    snprintf(g_error, sizeof(g_error), "Port busy");
    sscu_log("WARN", "phone server start failed reason=bind_failed ports=8767-8769");
    return 0;
}

void phone_server_stop(void)
{
    if (g_conn_fd >= 0) {
        close(g_conn_fd);
        g_conn_fd = -1;
    }
    if (g_listen_fd >= 0) {
        close(g_listen_fd);
        g_listen_fd = -1;
        sscu_log("INFO", "phone server stop");
    }
    g_running = 0;
    g_state = 0;
}

static void close_conn(void)
{
    if (g_conn_fd >= 0) close(g_conn_fd);
    g_conn_fd = -1;
    g_state = 0;
    g_req_len = 0;
    g_resp_len = 0;
    g_resp_off = 0;
}

static const char *PHONE_PAGE =
    "<!doctype html>\n"
    "<html lang=\"en\">\n"
    "<head>\n"
    "<meta charset=\"utf-8\">\n"
    "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
    "<title>Add to PS4</title>\n"
    "<style>\n"
    ":root{color-scheme:dark}\n"
    "*{box-sizing:border-box}\n"
    "body{margin:0;background:#0d1320;color:#f3f6fb;"
    "font:16px/1.5 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;padding:20px}\n"
    "main{max-width:520px;margin:0 auto}\n"
    "h1{font-size:24px;margin:4px 0 16px}\n"
    "section{background:#122a52;border:1px solid #1e3a66;border-radius:12px;"
    "padding:18px;margin:0 0 16px}\n"
    "h2{font-size:16px;color:#a9b6cc;margin:0 0 12px;font-weight:600}\n"
    "label{display:block;font-size:13px;color:#a9b6cc;margin-bottom:6px}\n"
    "input,textarea{width:100%;background:#07162f;border:1px solid #1e3a66;"
    "border-radius:8px;color:#fff;font-size:16px;padding:10px 12px}\n"
    "input{height:46px}\n"
    "textarea{height:140px;font:13px/1.45 ui-monospace,SFMono-Regular,Menlo,monospace;"
    "resize:vertical}\n"
    "input+label{margin-top:12px}\n"
    "input:focus,textarea:focus{outline:2px solid #38bdf8;outline-offset:1px}\n"
    "pre{background:#07162f;border:1px solid #1e3a66;border-radius:8px;"
    "padding:10px 12px;margin:10px 0 0;font:12px/1.45 ui-monospace,SFMono-Regular,Menlo,monospace;"
    "color:#b8c9e6;overflow:auto}\n"
    "button{width:100%;height:46px;margin-top:12px;border:0;border-radius:8px;"
    "background:#38bdf8;color:#07162f;font-size:16px;font-weight:600}\n"
    "p{font-size:12px;color:#7f8ea8;margin:10px 0 0}\n"
    "</style>\n"
    "</head>\n"
    "<body>\n"
    "<main>\n"
    "<h1>Add to PS4</h1>\n"
    "<section>\n"
    "<h2>Catalog link</h2>\n"
    "<form method=\"post\" action=\"/add\">\n"
    "<label for=\"url\">Catalog .json URL</label>\n"
    "<input id=\"url\" name=\"url\" type=\"url\" inputmode=\"url\" "
    "autocomplete=\"off\" autocapitalize=\"off\" spellcheck=\"false\" "
    "placeholder=\"https://.../catalog.json\" required>\n"
    "<label for=\"name\">Name (optional)</label>\n"
    "<input id=\"name\" name=\"name\" type=\"text\" maxlength=\"40\" "
    "autocomplete=\"off\" placeholder=\"My catalog\">\n"
    "<button type=\"submit\">Send to PS4</button>\n"
    "</form>\n"
    "<p>Use http:// or https://. Saved to Links on the PS4.</p>\n"
    "</section>\n"
    "<section>\n"
    "<h2>Paste JSON catalog</h2>\n"
    "<form method=\"post\" action=\"/addjson\">\n"
    "<label for=\"json\">Catalog JSON</label>\n"
    "<textarea id=\"json\" name=\"json\" required spellcheck=\"false\" "
    "placeholder=\"{&quot;format&quot;:&quot;secret-stash-catalog&quot;, ...}\"></textarea>\n"
    "<pre>{\n"
    "  &quot;format&quot;: &quot;secret-stash-catalog&quot;,\n"
    "  &quot;version&quot;: 1,\n"
    "  &quot;titles&quot;: {\n"
    "    &quot;CUSA00001&quot;: {\n"
    "      &quot;info&quot;: { &quot;name&quot;: &quot;My Game&quot;, &quot;type&quot;: &quot;game&quot; },\n"
    "      &quot;game&quot;: [{ &quot;version&quot;: &quot;1.0&quot;, &quot;size&quot;: 123,\n"
    "        &quot;sources&quot;: [{ &quot;access&quot;: &quot;direct&quot;,\n"
    "          &quot;urls&quot;: [&quot;https://example.com/game.pkg&quot;] }] }]\n"
    "    }\n"
    "  }\n"
    "}</pre>\n"
    "<button type=\"submit\">Send JSON</button>\n"
    "</form>\n"
    "<p>Requires secret-stash-catalog v1. Saved as custom-N.json.</p>\n"
    "</section>\n"
    "</main>\n"
    "</body>\n"
    "</html>\n";

static const char *RESULT_PAGE_HEAD =
    "<!doctype html>\n"
    "<html lang=\"en\">\n"
    "<head>\n"
    "<meta charset=\"utf-8\">\n"
    "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
    "<title>Add catalog link</title>\n"
    "<style>\n"
    ":root{color-scheme:dark}\n"
    "*{box-sizing:border-box}\n"
    "body{margin:0;min-height:100vh;background:linear-gradient(#07162f,#0b1f45);"
    "color:#f3f6fb;font:16px/1.5 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;"
    "display:flex;align-items:center;justify-content:center;padding:24px}\n"
    "main{width:100%;max-width:440px;background:#122a52;border:1px solid #1e3a66;"
    "border-radius:14px;padding:24px}\n"
    "p{margin:0;font-size:17px}\n"
    "</style>\n"
    "</head>\n"
    "<body><main><p>";

static const char *RESULT_PAGE_TAIL = "</p></main></body>\n</html>\n";

static void prepare_response(int status, const char *reason, const char *body)
{
    const char *head_fmt =
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: text/html; charset=utf-8\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "Cache-Control: no-store\r\n"
        "\r\n";
    int n = snprintf(g_resp, sizeof(g_resp), head_fmt, status, reason,
                     strlen(body));
    if (n < 0) n = 0;
    size_t used = (size_t)n;
    size_t blen = strlen(body);
    if (used + blen >= sizeof(g_resp)) blen = sizeof(g_resp) - 1 - used;
    memcpy(g_resp + used, body, blen);
    g_resp[used + blen] = 0;
    g_resp_len = used + blen;
    g_resp_off = 0;
    g_state = 2;
    g_deadline = phone_now_ms() + PHONE_TIMEOUT_MS;
}

static void prepare_result(int status, const char *reason, const char *message)
{
    char body[1024];
    snprintf(body, sizeof(body), "%s%s%s", RESULT_PAGE_HEAD, message,
             RESULT_PAGE_TAIL);
    prepare_response(status, reason, body);
}

static void trim_spaces(char *s)
{
    char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len > 0 &&
           (s[len - 1] == ' ' || s[len - 1] == '\t' ||
            s[len - 1] == '\r' || s[len - 1] == '\n'))
        s[--len] = 0;
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int decode_form_value(const char *src, size_t srclen, char *out,
                             size_t outsz, size_t *out_len)
{
    if (out_len) *out_len = 0;
    size_t o = 0;
    const char *p = src;
    const char *end = src + srclen;
    while (p < end) {
        char c;
        if (*p == '+') {
            c = ' ';
            p++;
        } else if (*p == '%' && p + 2 < end) {
            int hi = hex_val(p[1]);
            int lo = hex_val(p[2]);
            if (hi >= 0 && lo >= 0) {
                c = (char)((hi << 4) | lo);
                p += 3;
            } else {
                c = *p++;
            }
        } else {
            c = *p++;
        }
        if (c == 0) return 0;
        if (o + 1 >= outsz) return 0;
        out[o++] = c;
    }
    out[o] = 0;
    if (out_len) *out_len = o;
    return 1;
}

/* Extracts one application/x-www-form-urlencoded field into out.
   Returns 1 if the field was found and decoded, 0 if missing or too long. */
static int form_get_value(const char *body, const char *key, char *out,
                          size_t outsz, size_t *out_len)
{
    size_t klen = strlen(key);
    const char *p = body;
    while (p && *p) {
        const char *next = strchr(p, '&');
        size_t len = next ? (size_t)(next - p) : strlen(p);
        if (len > klen && strncmp(p, key, klen) == 0 && p[klen] == '=') {
            if (!decode_form_value(p + klen + 1, len - klen - 1, out, outsz,
                                   out_len))
                return 0;
            out[outsz - 1] = 0;
            return 1;
        }
        if (!next) break;
        p = next + 1;
    }
    return 0;
}

static int json_braces_balanced(const char *s)
{
    int depth = 0;
    int in_str = 0;
    int esc = 0;
    for (; *s; ++s) {
        char c = *s;
        if (in_str) {
            if (esc) esc = 0;
            else if (c == '\\') esc = 1;
            else if (c == '"') in_str = 0;
        } else {
            if (c == '"') in_str = 1;
            else if (c == '{') depth++;
            else if (c == '}') {
                depth--;
                if (depth < 0) return 0;
            }
        }
    }
    return depth == 0 && !in_str;
}

static int save_custom_json(int *out_index)
{
    sscu_ensure_dirs();
    char path[512], tmp[600];
    int chosen = 0;
    for (int n = 1; n < 10000; ++n) {
        snprintf(path, sizeof(path), "/data/SecretStash/catalogs/custom-%d.json", n);
        if (!sscu_file_stat(path, NULL, NULL)) {
            chosen = n;
            break;
        }
    }
    if (chosen == 0) return 0;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    remove(tmp);
    size_t len = strlen(g_json);
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    if (fwrite(g_json, 1, len, f) != len || fclose(f) != 0) {
        remove(tmp);
        return 0;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return 0;
    }
    if (!sscu_file_stat(path, NULL, NULL)) {
        remove(path);
        return 0;
    }
    if (out_index) *out_index = chosen;
    {
        char fname[64];
        snprintf(fname, sizeof(fname), "custom-%d.json", chosen);
        sscu_record_catalog_time(fname);
    }
    sscu_log("INFO", "phone json added file=custom-%d.json bytes=%zu", chosen,
             len);
    return 1;
}

/* Returns 1 if a link was added, 3 if a JSON catalog was added, 0 otherwise. */
static int handle_request(char *added_source, size_t added_sz)
{
    char line[256];
    const char *eol = strstr(g_req, "\r\n");
    size_t line_len = eol ? (size_t)(eol - g_req) : strlen(g_req);
    if (line_len >= sizeof(line)) line_len = sizeof(line) - 1;
    memcpy(line, g_req, line_len);
    line[line_len] = 0;

    char method[16] = {0}, path[256] = {0};
    const char *sp1 = strchr(line, ' ');
    if (!sp1) {
        prepare_result(400, "Bad Request", "Invalid URL. Use http:// or https://.");
        return 0;
    }
    size_t mlen = (size_t)(sp1 - line);
    if (mlen >= sizeof(method)) mlen = sizeof(method) - 1;
    memcpy(method, line, mlen);
    const char *ps = sp1 + 1;
    const char *sp2 = strchr(ps, ' ');
    size_t plen = sp2 ? (size_t)(sp2 - ps) : strlen(ps);
    if (plen >= sizeof(path)) plen = sizeof(path) - 1;
    memcpy(path, ps, plen);
    path[plen] = 0;
    char *q = strchr(path, '?');
    if (q) *q = 0;

    if (strcmp(method, "GET") == 0) {
        if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) {
            sscu_log("INFO", "phone server request GET / result=200");
            prepare_response(200, "OK", PHONE_PAGE);
        } else {
            sscu_log("INFO", "phone server request GET %s result=404", path);
            prepare_result(404, "Not Found", "Not found.");
        }
        return 0;
    }

    if (strcmp(method, "POST") == 0) {
        const char *hdr_end = strstr(g_req, "\r\n\r\n");
        const char *body = hdr_end ? hdr_end + 4 : "";
        if (strcmp(path, "/add") == 0) {
            char url[512];
            size_t ulen = 0;
            if (!form_get_value(body, "url", url, sizeof(url), &ulen)) {
                sscu_log("WARN", "phone server request POST /add result=400 reason=missing_url");
                prepare_result(400, "Bad Request", "Invalid URL. Use http:// or https://.");
                return 0;
            }
            trim_spaces(url);
            if (!sscu_validate_source(url)) {
                sscu_log("WARN", "phone server request POST /add result=400 reason=invalid_url");
                prepare_result(400, "Bad Request", "Invalid URL. Use http:// or https://.");
                return 0;
            }
            char raw_name[512];
            char label[SSCU_SOURCE_LABEL_MAX_LEN];
            label[0] = 0;
            if (form_get_value(body, "name", raw_name, sizeof(raw_name), NULL))
                sscu_sanitize_source_label(raw_name, label, sizeof(label));
            SscuSourceList list;
            sscu_load_sources(&list);
            for (int i = 0; i < list.count; ++i) {
                if (strcmp(list.items[i], url) == 0) {
                    sscu_log("INFO", "phone server request POST /add result=200 duplicate=1");
                    prepare_result(200, "OK", "Already added.");
                    return 0;
                }
            }
            if (list.count >= SSCU_MAX_CUSTOM) {
                sscu_log("WARN", "phone server request POST /add result=200 reason=limit");
                prepare_result(200, "OK", "Limit reached (32).");
                return 0;
            }
            snprintf(list.items[list.count], SSCU_SOURCE_MAX_LEN, "%s", url);
            snprintf(list.labels[list.count], SSCU_SOURCE_LABEL_MAX_LEN, "%s",
                     label);
            list.count++;
            if (!sscu_save_sources(&list)) {
                sscu_log("ERROR", "phone server request POST /add save_failed url=%s", url);
                prepare_result(500, "Internal Server Error", "Could not save link.");
                return 0;
            }
            sscu_log("INFO", "phone server added link url=%s", url);
            sscu_log("INFO", "phone server request POST /add result=200 added=1");
            if (added_source && added_sz)
                snprintf(added_source, added_sz, "%s", url);
            prepare_result(200, "OK", "Added. You can close this page.");
            return 1;
        }
        if (strcmp(path, "/addjson") == 0) {
            size_t jlen = 0;
            if (!form_get_value(body, "json", g_json, sizeof(g_json), &jlen)) {
                sscu_log("WARN", "phone server request POST /addjson result=400 reason=missing_json");
                prepare_result(400, "Bad Request", "Invalid JSON catalog.");
                return 0;
            }
            trim_spaces(g_json);
            jlen = strlen(g_json);
            size_t first = 0, last = jlen;
            while (first < last && isspace((unsigned char)g_json[first])) first++;
            while (last > first && isspace((unsigned char)g_json[last - 1])) last--;
            int valid = (last - first >= 100) && (last - first <= PHONE_MAX_JSON) &&
                        g_json[first] == '{' && g_json[last - 1] == '}' &&
                        strstr(g_json, "\"format\"") != NULL &&
                        strstr(g_json, "\"titles\"") != NULL &&
                        json_braces_balanced(g_json + first);
            if (!valid) {
                sscu_log("WARN", "phone server request POST /addjson result=400 reason=invalid_json bytes=%zu", jlen);
                prepare_result(400, "Bad Request", "Invalid JSON catalog.");
                return 0;
            }
            int idx = 0;
            if (!save_custom_json(&idx)) {
                sscu_log("ERROR", "phone server request POST /addjson save_failed");
                prepare_result(500, "Internal Server Error", "Could not save catalog.");
                return 0;
            }
            sscu_log("INFO", "phone server request POST /addjson result=200 file=custom-%d.json", idx);
            if (added_source && added_sz)
                snprintf(added_source, added_sz, "custom-%d.json", idx);
            prepare_result(200, "OK", "Added. You can close this page.");
            return 3;
        }
        sscu_log("INFO", "phone server request POST %s result=404", path);
        prepare_result(404, "Not Found", "Not found.");
        return 0;
    }

    sscu_log("INFO", "phone server request %s %s result=405", method, path);
    prepare_result(405, "Method Not Allowed", "Method not allowed.");
    return 0;
}

static int find_header_end(void)
{
    for (size_t i = 0; i + 4 <= g_req_len; ++i) {
        if (g_req[i] == '\r' && g_req[i + 1] == '\n' &&
            g_req[i + 2] == '\r' && g_req[i + 3] == '\n')
            return (int)i + 4;
    }
    return -1;
}

static int request_content_length(int header_end)
{
    /* Tolerate common header spellings: find Content-Length in header block. */
    for (int i = 0; i + 15 < header_end; ++i) {
        if ((g_req[i] == 'C' || g_req[i] == 'c') &&
            strncasecmp(g_req + i, "Content-Length:", 15) == 0) {
            int v = 0;
            int j = i + 15;
            while (j < header_end && (g_req[j] == ' ' || g_req[j] == '\t')) j++;
            while (j < header_end && g_req[j] >= '0' && g_req[j] <= '9') {
                v = v * 10 + (g_req[j] - '0');
                if (v > PHONE_MAX_BODY) return PHONE_MAX_BODY + 1;
                j++;
            }
            return v;
        }
    }
    return 0;
}

static int request_complete(int *out_hdr_end, int *out_cl)
{
    int header_end = find_header_end();
    if (header_end < 0) return 0;
    int cl = request_content_length(header_end);
    *out_hdr_end = header_end;
    *out_cl = cl;
    if (cl > PHONE_MAX_BODY) return 1; /* caller rejects by length */
    return g_req_len >= (size_t)header_end + (size_t)cl;
}

int phone_server_poll(char *added_source, size_t added_sz)
{
    if (!g_running) return 0;
    int added = 0;
    int ip_updated = 0;

    if (g_lan_ip[0] == 0) {
        uint64_t now = phone_now_ms();
        if (now >= g_next_ip_retry) {
            g_next_ip_retry = now + 2000;
            char ip[32] = "", source[16] = "", target[48] = "";
            if (detect_lan_ip(ip, sizeof(ip), source, sizeof(source), target,
                              sizeof(target))) {
                snprintf(g_lan_ip, sizeof(g_lan_ip), "%s", ip);
                snprintf(g_url, sizeof(g_url), "http://%s:%d/", g_lan_ip, g_port);
                g_error[0] = 0;
                sscu_log("INFO", "lan_ip=%s source=%s detail=%s", g_lan_ip,
                         source, target);
                sscu_log("INFO", "phone server url updated url=%s", g_url);
                ip_updated = 1;
            }
        }
    }

    if (g_conn_fd < 0 && g_listen_fd >= 0 && fd_ready(g_listen_fd, 0)) {
        struct sockaddr_in client;
        socklen_t clen = sizeof(client);
        int fd = accept(g_listen_fd, (struct sockaddr *)&client, &clen);
        if (fd >= 0) {
            set_nonblock(fd);
            g_conn_fd = fd;
            g_state = 1;
            g_req_len = 0;
            g_req[0] = 0;
            g_deadline = phone_now_ms() + PHONE_TIMEOUT_MS;
        }
    }

    if (g_conn_fd >= 0 && g_state == 1) {
        int reads = 0;
        while (reads < 8 && g_conn_fd >= 0 && g_state == 1 &&
               fd_ready(g_conn_fd, 0)) {
            reads++;
            if (g_req_len >= PHONE_MAX_REQUEST) {
                sscu_log("WARN", "phone server request too_large");
                prepare_result(413, "Payload Too Large", "Request too large.");
                break;
            }
            ssize_t n = recv(g_conn_fd, g_req + g_req_len,
                              PHONE_MAX_REQUEST - g_req_len, 0);
            if (n > 0) {
                g_req_len += (size_t)n;
                g_req[g_req_len] = 0;
                int hdr_end = 0, cl = 0;
                if (request_complete(&hdr_end, &cl)) {
                    if (cl > PHONE_MAX_BODY) {
                        sscu_log("WARN", "phone server request body_too_large");
                        prepare_result(413, "Payload Too Large", "Request too large.");
                    } else {
                        added = handle_request(added_source, added_sz);
                    }
                    break;
                }
                continue;
            }
            if (n == 0) {
                close_conn();
                break;
            }
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            close_conn();
            break;
        }
        if (g_conn_fd >= 0 && g_state == 1 &&
            phone_now_ms() > g_deadline) {
            close_conn();
        }
    }

    if (g_conn_fd >= 0 && g_state == 2) {
        int sends = 0;
        while (g_conn_fd >= 0 && g_state == 2 &&
               g_resp_off < g_resp_len && sends < 4 &&
               fd_ready(g_conn_fd, 1)) {
            sends++;
            ssize_t n = send(g_conn_fd, g_resp + g_resp_off,
                             g_resp_len - g_resp_off, MSG_NOSIGNAL);
            if (n > 0) {
                g_resp_off += (size_t)n;
                continue;
            }
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
            close_conn();
            return added;
        }
        if (g_conn_fd >= 0 && g_state == 2 && g_resp_off >= g_resp_len) {
            close_conn();
        } else if (g_conn_fd >= 0 && g_state == 2 &&
                   phone_now_ms() > g_deadline) {
            close_conn();
        }
    }

    if (added) return added;
    return ip_updated ? 2 : 0;
}
