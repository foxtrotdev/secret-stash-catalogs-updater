#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <algorithm>
#include <string>
#include <vector>
#include <orbis/libkernel.h>

#include "packages.h"
#include "sscu_core.h"

static uint64_t pkg_now_ms(void)
{
    static uint64_t freq = 0;
    if (freq == 0) freq = sceKernelGetProcessTimeCounterFrequency();
    uint64_t cnt = sceKernelGetProcessTimeCounter();
    if (freq == 0) return cnt;
    return (cnt / freq) * 1000ull + ((cnt % freq) * 1000ull) / freq;
}

/* ------------------------------------------------------------------ */
/* Lightweight tolerant JSON tokenizer/parser for catalog format       */
/* ------------------------------------------------------------------ */

class JP {
public:
    const char *s;
    size_t n;
    size_t p;
    int error;

    JP(const char *data, size_t len) : s(data), n(len), p(0), error(0) {}

    void ws()
    {
        while (p < n) {
            char c = s[p];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') p++;
            else break;
        }
    }

    bool peek(char c)
    {
        ws();
        return p < n && s[p] == c;
    }

    bool eat(char c)
    {
        ws();
        if (p < n && s[p] == c) {
            p++;
            return true;
        }
        return false;
    }

    bool skipString()
    {
        ws();
        if (p >= n || s[p] != '"') return false;
        p++;
        while (p < n) {
            char c = s[p++];
            if (c == '"') return true;
            if (c == '\\') {
                if (p >= n) return false;
                char e = s[p++];
                if (e == 'u') {
                    for (int i = 0; i < 4 && p < n; ++i) p++;
                }
            }
        }
        return false;
    }

    static void append_utf8(std::string &out, unsigned cp)
    {
        if (cp < 0x80) {
            out += (char)cp;
        } else if (cp < 0x800) {
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xF0 | (cp >> 18));
            out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
    }

    bool parseString(std::string &out, size_t maxLen = 0)
    {
        ws();
        if (p >= n || s[p] != '"') return false;
        p++;
        out.clear();
        while (p < n) {
            char c = s[p++];
            if (c == '"') return true;
            if (c == '\\') {
                if (p >= n) return false;
                char e = s[p++];
                switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    unsigned cp = 0;
                    for (int i = 0; i < 4 && p < n; ++i) {
                        char h = s[p++];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp += (unsigned)(h - '0');
                        else if (h >= 'a' && h <= 'f') cp += (unsigned)(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp += (unsigned)(h - 'A' + 10);
                    }
                    if (cp >= 0xD800 && cp <= 0xDBFF && p + 6 <= n &&
                        s[p] == '\\' && s[p + 1] == 'u') {
                        p += 2;
                        unsigned lo = 0;
                        for (int i = 0; i < 4 && p < n; ++i) {
                            char h = s[p++];
                            lo <<= 4;
                            if (h >= '0' && h <= '9') lo += (unsigned)(h - '0');
                            else if (h >= 'a' && h <= 'f') lo += (unsigned)(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') lo += (unsigned)(h - 'A' + 10);
                        }
                        if (lo >= 0xDC00 && lo <= 0xDFFF)
                            cp = 0x10000u + ((cp - 0xD800u) << 10) + (lo - 0xDC00u);
                    }
                    append_utf8(out, cp);
                    break;
                }
                default: out += e; break;
                }
            } else {
                out += c;
            }
            if (maxLen > 0 && out.size() > maxLen) out.resize(maxLen);
        }
        return false;
    }

    bool parseNumberULL(unsigned long long &out)
    {
        ws();
        size_t start = p;
        unsigned long long v = 0;
        while (p < n && s[p] >= '0' && s[p] <= '9') {
            v = v * 10ull + (unsigned long long)(s[p] - '0');
            p++;
        }
        if (p == start) return false;
        /* tolerate fractional/exponent: consume and truncate */
        while (p < n && (s[p] == '.' || s[p] == 'e' || s[p] == 'E' ||
                         s[p] == '+' || s[p] == '-')) {
            p++;
            while (p < n && s[p] >= '0' && s[p] <= '9') p++;
        }
        out = v;
        return true;
    }

    bool skipValue(int depth = 0)
    {
        if (depth > 64) return false;
        ws();
        if (p >= n) return false;
        char c = s[p];
        if (c == '"') return skipString();
        if (c == '{') {
            p++;
            ws();
            if (p < n && s[p] == '}') {
                p++;
                return true;
            }
            while (p < n) {
                if (!skipString()) return false;
                if (!eat(':')) return false;
                if (!skipValue(depth + 1)) return false;
                if (eat(',')) continue;
                ws();
                if (p < n && s[p] == '}') {
                    p++;
                    return true;
                }
                return false;
            }
            return false;
        }
        if (c == '[') {
            p++;
            ws();
            if (p < n && s[p] == ']') {
                p++;
                return true;
            }
            while (p < n) {
                if (!skipValue(depth + 1)) return false;
                if (eat(',')) continue;
                ws();
                if (p < n && s[p] == ']') {
                    p++;
                    return true;
                }
                return false;
            }
            return false;
        }
        while (p < n && s[p] != ',' && s[p] != '}' && s[p] != ']' &&
               s[p] != ' ' && s[p] != '\t' && s[p] != '\r' && s[p] != '\n')
            p++;
        return true;
    }
};

static std::string host_of_url(const std::string &url)
{
    size_t pos = url.find("://");
    if (pos == std::string::npos) return "";
    size_t start = pos + 3;
    size_t end = url.find('/', start);
    std::string host = (end == std::string::npos) ? url.substr(start)
                                                  : url.substr(start, end - start);
    size_t at = host.find('@');
    if (at != std::string::npos) host = host.substr(at + 1);
    size_t colon = host.find(':');
    if (colon != std::string::npos) host = host.substr(0, colon);
    if (host.compare(0, 4, "www.") == 0) host = host.substr(4);
    return host;
}

std::string packages_host_of(const std::string &url)
{
    return host_of_url(url);
}

std::string packages_host_display(const std::string &url)
{
    std::string host = host_of_url(url);
    if (host.empty()) return "host";
    return host;
}

struct TitleTmp {
    std::string name;
    std::string type;
    std::string region;
    std::vector<PackageEntry> pkgs;
};

static bool parseNumberOrSkip(JP &jp, unsigned long long &out)
{
    if (jp.peek('"')) {
        std::string s;
        if (!jp.parseString(s)) return false;
        out = strtoull(s.c_str(), NULL, 10);
        return true;
    }
    if (jp.peek('-') || jp.peek('0') || (jp.p < jp.n && jp.s[jp.p] >= '1' &&
                                         jp.s[jp.p] <= '9')) {
        if (jp.peek('-')) {
            jp.p++;
            unsigned long long dummy;
            jp.parseNumberULL(dummy);
            out = 0;
            return true;
        }
        return jp.parseNumberULL(out);
    }
    return jp.skipValue();
}

static bool readStringOrSkip(JP &jp, std::string &out, size_t maxLen = 256)
{
    if (jp.peek('"')) return jp.parseString(out, maxLen);
    out.clear();
    return jp.skipValue();
}

static bool parseSources(JP &jp, std::vector<PkgSource> &out)
{
    if (!jp.eat('[')) return false;
    if (jp.eat(']')) return true;
    while (jp.p < jp.n) {
        if (!jp.peek('{')) {
            if (!jp.skipValue()) return false;
        } else {
            jp.eat('{');
            std::vector<std::string> urls;
            std::string access;
            if (!jp.eat('}')) {
                for (;;) {
                    std::string key;
                    if (!jp.parseString(key, 64)) return false;
                    if (!jp.eat(':')) return false;
                    if (key == "access") {
                        if (!readStringOrSkip(jp, access, 32)) return false;
                    } else if (key == "urls") {
                        if (!jp.eat('[')) return false;
                        if (!jp.eat(']')) {
                            for (;;) {
                                std::string u;
                                if (!jp.peek('"')) {
                                    if (!jp.skipValue()) return false;
                                } else {
                                    if (!jp.parseString(u, 512)) return false;
                                    if (!u.empty()) urls.push_back(u);
                                }
                                if (jp.eat(',')) continue;
                                if (!jp.eat(']')) return false;
                                break;
                            }
                        }
                    } else if (key == "url") {
                        std::string u;
                        if (!readStringOrSkip(jp, u, 512)) return false;
                        if (!u.empty()) urls.push_back(u);
                    } else if (!jp.skipValue()) {
                        return false;
                    }
                    if (jp.eat(',')) continue;
                    if (!jp.eat('}')) return false;
                    break;
                }
            }
            for (size_t i = 0; i < urls.size(); ++i) {
                PkgSource src;
                src.access = access;
                src.url = urls[i];
                src.host = host_of_url(urls[i]);
                if (out.size() < 12) out.push_back(src);
            }
        }
        if (jp.eat(',')) continue;
        if (!jp.eat(']')) return false;
        break;
    }
    return true;
}

static bool parsePackageObj(JP &jp, PackageEntry &e)
{
    if (!jp.eat('{')) return false;
    if (jp.eat('}')) return true;
    for (;;) {
        std::string key;
        if (!jp.parseString(key, 64)) return false;
        if (!jp.eat(':')) return false;
        if (key == "version") {
            if (!readStringOrSkip(jp, e.version, 32)) return false;
        } else if (key == "min_fw") {
            if (!readStringOrSkip(jp, e.min_fw, 32)) return false;
        } else if (key == "size") {
            if (!parseNumberOrSkip(jp, e.size)) return false;
        } else if (key == "sources") {
            if (!parseSources(jp, e.sources)) return false;
        } else if (!jp.skipValue()) {
            return false;
        }
        if (jp.eat(',')) continue;
        if (!jp.eat('}')) return false;
        break;
    }
    return true;
}

static bool parsePackageArray(JP &jp, const std::string &kind,
                              std::vector<PackageEntry> &out)
{
    if (!jp.eat('[')) return false;
    if (jp.eat(']')) return true;
    for (;;) {
        if (jp.peek('{')) {
            PackageEntry e;
            e.kind = kind;
            if (!parsePackageObj(jp, e)) return false;
            out.push_back(std::move(e));
        } else {
            if (!jp.skipValue()) return false;
        }
        if (jp.eat(',')) continue;
        if (!jp.eat(']')) return false;
        break;
    }
    return true;
}

static bool parseInfoObj(JP &jp, TitleTmp &t)
{
    if (!jp.eat('{')) return false;
    if (jp.eat('}')) return true;
    for (;;) {
        std::string key;
        if (!jp.parseString(key, 64)) return false;
        if (!jp.eat(':')) return false;
        if (key == "name") {
            if (!readStringOrSkip(jp, t.name, 160)) return false;
        } else if (key == "type") {
            if (!readStringOrSkip(jp, t.type, 32)) return false;
        } else if (!jp.skipValue()) {
            return false;
        }
        if (jp.eat(',')) continue;
        if (!jp.eat('}')) return false;
        break;
    }
    return true;
}

static bool parseTitleObj(JP &jp, const std::string &tid,
                          const std::string &catalog,
                          std::vector<PackageEntry> &all)
{
    TitleTmp t;
    if (!jp.eat('{')) return false;
    if (!jp.eat('}')) {
        for (;;) {
            std::string key;
            if (!jp.parseString(key, 64)) return false;
            if (!jp.eat(':')) return false;
            if (key == "info") {
                if (!parseInfoObj(jp, t)) return false;
            } else if (key == "region") {
                if (!readStringOrSkip(jp, t.region, 32)) return false;
            } else if (key == "game" || key == "updates" || key == "dlc" ||
                       key == "app" || key == "update" || key == "extra") {
                if (!parsePackageArray(jp, key, t.pkgs)) return false;
            } else if (!jp.skipValue()) {
                return false;
            }
            if (jp.eat(',')) continue;
            if (!jp.eat('}')) return false;
            break;
        }
    }
    for (size_t i = 0; i < t.pkgs.size(); ++i) {
        PackageEntry &e = t.pkgs[i];
        e.title_id = tid;
        e.name = t.name.empty() ? tid : t.name;
        e.type = t.type;
        e.region = t.region;
        e.catalog = catalog;
        all.push_back(std::move(e));
    }
    return true;
}

static bool parseTitlesObj(JP &jp, const std::string &catalog,
                           std::vector<PackageEntry> &all, int &title_count)
{
    if (!jp.eat('{')) return false;
    if (jp.eat('}')) return true;
    for (;;) {
        std::string tid;
        if (!jp.parseString(tid, 32)) return false;
        if (!jp.eat(':')) return false;
        if (!parseTitleObj(jp, tid, catalog, all)) return false;
        title_count++;
        if (jp.eat(',')) continue;
        if (!jp.eat('}')) return false;
        break;
    }
    return true;
}

static bool parseCatalogDocument(const char *data, size_t len,
                                 const std::string &catalog,
                                 std::vector<PackageEntry> &out,
                                 int &title_count)
{
    JP jp(data, len);
    title_count = 0;
    if (!jp.eat('{')) return false;
    if (!jp.eat('}')) {
        for (;;) {
            std::string key;
            if (!jp.parseString(key, 64)) return false;
            if (!jp.eat(':')) return false;
            if (key == "titles") {
                if (!parseTitlesObj(jp, catalog, out, title_count)) return false;
            } else if (!jp.skipValue()) {
                return false;
            }
            if (jp.eat(',')) continue;
            if (!jp.eat('}')) return false;
            break;
        }
    }
    jp.ws();
    return jp.p == jp.n && jp.error == 0;
}

/* ------------------------------------------------------------------ */
/* Catalog scan                                                        */
/* ------------------------------------------------------------------ */

void packages_clear(PackageIndex &idx)
{
    idx.catalogs.clear();
    idx.packages.clear();
    idx.parse_ms = 0;
    idx.errors = 0;
    idx.error_file[0] = 0;
}

bool packages_scan(PackageIndex &idx)
{
    packages_clear(idx);
    uint64_t t0 = pkg_now_ms();
    sscu_ensure_dirs();

    std::vector<std::string> files;
    DIR *d = opendir("/data/SecretStash/catalogs");
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            size_t len = strlen(de->d_name);
            if (len < 6) continue;
            if (strcmp(de->d_name + len - 5, ".json") != 0) continue;
            files.push_back(de->d_name);
        }
        closedir(d);
    }
    std::sort(files.begin(), files.end());
    if (files.empty()) {
        sscu_log("WARN", "packages scan: no catalog files in /data/SecretStash/catalogs");
    }

    int errors = 0;
    for (size_t fi = 0; fi < files.size(); ++fi) {
        char full[512];
        snprintf(full, sizeof(full), "/data/SecretStash/catalogs/%s",
                 files[fi].c_str());
        unsigned long long fsz64 = 0;
        if (!sscu_file_stat(full, &fsz64, NULL)) continue;
        if (fsz64 < 100 || fsz64 > 8ull * 1024ull * 1024ull) {
            sscu_log("WARN", "packages scan skip file=%s reason=size size=%llu",
                     files[fi].c_str(), fsz64);
            errors++;
            snprintf(idx.error_file, sizeof(idx.error_file), "%s", files[fi].c_str());
            continue;
        }
        size_t fsz = (size_t)fsz64;
        FILE *f = fopen(full, "rb");
        if (!f) {
            errors++;
            snprintf(idx.error_file, sizeof(idx.error_file), "%s", files[fi].c_str());
            continue;
        }
        char *buf = (char *)malloc(fsz + 1);
        if (!buf) {
            fclose(f);
            errors++;
            snprintf(idx.error_file, sizeof(idx.error_file), "%s", files[fi].c_str());
            continue;
        }
        size_t got = fread(buf, 1, fsz, f);
        int read_err = ferror(f);
        fclose(f);
        buf[got] = 0;
        if (read_err || got != fsz || got < 100) {
            sscu_log("WARN",
                     "packages scan file=%s read=FAIL expected=%zu got=%zu err=%d",
                     files[fi].c_str(), fsz, got, read_err);
            errors++;
            snprintf(idx.error_file, sizeof(idx.error_file), "%s", files[fi].c_str());
            free(buf);
            continue;
        }
        /* strip UTF-8 BOM if present */
        char *start = buf;
        size_t blen = got;
        if (blen >= 3 && (unsigned char)start[0] == 0xEF &&
            (unsigned char)start[1] == 0xBB && (unsigned char)start[2] == 0xBF) {
            start += 3;
            blen -= 3;
        }
        std::vector<PackageEntry> parsed;
        int title_count = 0;
        uint64_t tf0 = pkg_now_ms();
        bool ok = parseCatalogDocument(start, blen, files[fi], parsed,
                                       title_count);
        free(buf);
        if (!ok) {
            sscu_log("WARN", "packages scan file=%s parse=FAIL time_ms=%llu",
                     files[fi].c_str(),
                     (unsigned long long)(pkg_now_ms() - tf0));
            errors++;
            snprintf(idx.error_file, sizeof(idx.error_file), "%s", files[fi].c_str());
            continue;
        }
        CatalogInfo ci;
        ci.filename = files[fi];
        ci.file_size = fsz;
        ci.packages = (int)parsed.size();
        ci.titles = title_count;
        ci.error = 0;
        idx.catalogs.push_back(ci);
        for (size_t i = 0; i < parsed.size(); ++i)
            idx.packages.push_back(std::move(parsed[i]));
        sscu_log("INFO",
                 "packages scan file=%s titles=%d packages=%d bytes=%zu time_ms=%llu result=OK",
                 files[fi].c_str(), title_count, ci.packages, fsz,
                 (unsigned long long)(pkg_now_ms() - tf0));
    }

    idx.parse_ms = (int)(pkg_now_ms() - t0);
    idx.errors = errors;
    sscu_log("INFO",
             "packages scan done files=%d packages=%d errors=%d parse_ms=%d",
             (int)idx.catalogs.size(), (int)idx.packages.size(), errors,
             idx.parse_ms);
    return !idx.catalogs.empty();
}
