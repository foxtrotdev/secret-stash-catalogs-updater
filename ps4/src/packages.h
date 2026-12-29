#ifndef SSCU_PACKAGES_H
#define SSCU_PACKAGES_H

#include <stddef.h>
#include <string>
#include <vector>

struct PkgSource {
    std::string access;
    std::string host;
    std::string url;
};

struct PackageEntry {
    std::string title_id;
    std::string name;
    std::string kind;      /* game, update, dlc, app */
    std::string version;
    std::string min_fw;
    unsigned long long size = 0;
    std::string region;
    std::string type;
    std::string catalog;   /* catalog file name */
    std::vector<PkgSource> sources;
};

struct CatalogInfo {
    std::string filename;
    size_t file_size = 0;
    int packages = 0;
    int titles = 0;
    int error = 0;
};

struct PackageIndex {
    std::vector<CatalogInfo> catalogs;
    std::vector<PackageEntry> packages;
    int parse_ms = 0;
    int errors = 0;
    char error_file[128] = "";
};

bool packages_scan(PackageIndex &idx);
void packages_clear(PackageIndex &idx);
std::string packages_host_display(const std::string &url);
std::string packages_host_of(const std::string &url);

#endif
