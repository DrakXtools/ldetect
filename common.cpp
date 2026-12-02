#include "common.h"
#include "pciusb.h"
#ifndef LDETECT_NO_ZLIB
#include "gzstream.h"
#endif

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <iomanip>
#include <unistd.h>

namespace ldetect {

static std::string rooted(const char *variable, const char *fallback, const char *suffix) {
    const char *root = secure_getenv(variable);
    return std::string(root && *root ? root : fallback) + suffix;
}

std::string sysPath(const char *suffix) {
    return rooted("LDETECT_SYSFS_ROOT", "/sys", suffix);
}

std::string tablePath(const std::string &name) {
    return rooted("SHARE_PATH", "/usr/share", "/ldetect-lst/") + name;
}

std::string readLine(const std::string &path) {
    struct fdOwner {
        int fd;
        ~fdOwner() { if (fd >= 0) close(fd); }
    } file{open(path.c_str(), O_RDONLY | O_CLOEXEC)};
    std::string value;
    if (file.fd < 0) return value;
    char buf[256];
    for (;;) {
        auto n = read(file.fd, buf, sizeof(buf));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        const auto *end = std::find(buf, buf + n, '\n');
        value.append(buf, end - buf);
        if (end != buf + n) break;
    }
    return value;
}

std::string hexFmt(uint32_t value, unsigned width, bool prefix) {
    char digits[8];
    auto end = std::to_chars(digits, digits + sizeof(digits), value, 16).ptr;
    std::string result = prefix ? "0x" : "";
    unsigned length = end - digits;
    if (width > length) result.append(width - length, '0');
    result.append(digits, end);
    return result;
}

instream i_open(const std::string &path) {
#ifndef LDETECT_NO_ZLIB
    if (path.ends_with(".gz")) return std::make_unique<igzstream>(path.c_str());
#endif
    return std::make_unique<std::ifstream>(path);
}

instream fh_open(const std::string &name) {
    auto path = tablePath(name);
#ifndef LDETECT_NO_ZLIB
    if (access(path.c_str(), R_OK) != 0) path += ".gz";
#endif
    return i_open(path);
}

void printModule(std::ostream &out, const std::string &module, const std::vector<std::string> &modules) {
    std::string joined;
    std::string_view label = module;
    if (modules.size() == 1) {
        if (!modules.front().empty()) label = modules.front();
    } else if (modules.size() > 1) {
        for (const auto &name : modules) {
            if (!joined.empty()) joined += ',';
            joined += name;
        }
        if (!joined.empty()) label = joined;
    }
    out << std::setw(16) << std::left << (label.empty() ? "unknown" : label) << ": ";
}

static std::string_view nextField(std::string_view &line) {
    auto first = line.find_first_not_of(" \t");
    if (first == line.npos) { line = {}; return {}; }
    line.remove_prefix(first);
    auto end = line.find_first_of(" \t");
    if (line.front() == '"') {
        end = line.find('"', 1);
        if (end != line.npos) ++end;
    }
    auto field = line.substr(0, end);
    line.remove_prefix(field.size());
    if (field.size() >= 2 && field.front() == '"' && field.back() == '"')
        return field.substr(1, field.size() - 2);
    return field;
}

static bool tableId(std::string_view field, uint16_t &id) {
    return field.starts_with("0x") && parseNumber(field.substr(2), id, 16);
}

void applyModuleTable(const std::string &name, bool descriptions,
                      std::vector<pciusbEntry *> &entries) {
    auto key = [](const pciusbEntry *e) { return (uint32_t(e->vendor) << 16) | e->device; };
    std::sort(entries.begin(), entries.end(), [&](auto *a, auto *b) { return key(a) < key(b); });
    auto file = fh_open(name);
    std::string text;
    while (std::getline(*file, text)) {
        if (!text.empty() && text.back() == '\r') text.pop_back();
        std::string_view line(text);
        uint16_t vendor, device;
        if (!tableId(nextField(line), vendor)) continue;
        auto first = std::lower_bound(entries.begin(), entries.end(), vendor,
            [](auto *e, auto id) { return e->vendor < id; });
        if (first == entries.end() || (*first)->vendor != vendor) continue;
        if (!tableId(nextField(line), device)) continue;
        const auto wanted = (uint32_t(vendor) << 16) | device;
        auto it = std::lower_bound(first, entries.end(), wanted,
            [&](auto *e, auto id) { return key(e) < id; });
        if (it == entries.end() || key(*it) != wanted) continue;

        uint16_t subvendor, subdevice;
        auto field = nextField(line);
        const bool specific = tableId(field, subvendor);
        if (specific) {
            if (!tableId(nextField(line), subdevice)) continue;
            field = nextField(line);
        }
        if (field.empty()) continue;
        auto description = descriptions ? nextField(line) : std::string_view{};
        for (; it != entries.end() && key(*it) == wanted; ++it) {
            auto *e = *it;
            if (e->already_found) continue;
            if (specific && (e->subvendor != subvendor || e->subdevice != subdevice)) continue;
            if (field != "unknown") {
                if (field.contains(':')) e->card = field;
                else e->module = field;
            }
            if (!description.empty() && vendor && device && e->class_id != 0x90000d)
                e->text = description;
            e->already_found = specific;
        }
    }
}

}
