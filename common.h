#ifndef LIBLDETECT_COMMON
#define LIBLDETECT_COMMON

#include <charconv>
#include <dirent.h>
#include <fstream>
#include <memory>
#include <string_view>
#include "libldetect.h"

struct kmod_ctx;

#pragma GCC visibility push(hidden)
namespace ldetect {

using instream = std::unique_ptr<std::istream>;
instream i_open(const std::string &path);
instream fh_open(const std::string &name);
std::string tablePath(const std::string &name);
std::string sysPath(const char *suffix);
std::string readLine(const std::string &path);
std::string hexFmt(uint32_t value, unsigned width = 4, bool prefix = true);
void printModule(std::ostream &, const std::string &, const std::vector<std::string> &);

struct closeDirectory {
    void operator()(DIR *dir) const noexcept { closedir(dir); }
};
using directory = std::unique_ptr<DIR, closeDirectory>;

class moduleResolver {
public:
    std::vector<std::string> lookup(const std::string &alias);
    moduleResolver() = default;
    moduleResolver(const moduleResolver &) = delete;
    moduleResolver &operator=(const moduleResolver &) = delete;
    ~moduleResolver();
private:
    kmod_ctx *ctx = nullptr;
};

template<class T>
bool parseNumber(std::string_view text, T &value, int base) {
    auto first = text.find_first_not_of(" \t");
    if (first == text.npos) return false;
    text.remove_prefix(first);
    text = text.substr(0, text.find_last_not_of(" \t\r\n") + 1);
    T parsed{};
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), parsed, base);
    if (error != std::errc{} || end != text.data() + text.size()) return false;
    value = parsed;
    return true;
}

class pciusbEntry;
void applyModuleTable(const std::string &name, bool descriptions,
                      std::vector<pciusbEntry *> &entries);

template<class T>
void findModules(const std::string &name, bool descriptions, std::vector<T> &entries) {
    if (entries.empty()) return;
    std::vector<pciusbEntry *> pointers;
    pointers.reserve(entries.size());
    for (auto &entry : entries) pointers.push_back(&entry);
    applyModuleTable(name, descriptions, pointers);
}

}
#pragma GCC visibility pop
#endif
