#include "common.h"
#include <libkmod.h>
#include <sys/stat.h>
#include <sys/utsname.h>

namespace ldetect {

static kmod_ctx *openContext() {
    struct utsname system{};
    if (uname(&system) != 0) return nullptr;
    std::string directory = std::string("/lib/modules/") + system.release;
    std::string alias = directory + "/modules.alias";
    auto fallback = tablePath("fallback-modules.alias");
    struct stat current{}, alternative{};
    if (stat(alias.c_str(), &current) || (!stat(fallback.c_str(), &alternative) && alternative.st_mtime > current.st_mtime))
        alias = std::move(fallback);
    auto dkms = tablePath("dkms-modules.alias");
    const char *files[] = {"/run/modprobe.d", "/etc/modprobe.d", "/lib/modprobe.d",
        "/lib/module-init-tools/ldetect-lst-modules.alias", alias.c_str(), dkms.c_str(), nullptr};
    auto *ctx = kmod_new(directory.c_str(), files);
    if (ctx) kmod_load_resources(ctx);
    return ctx;
}

moduleResolver::~moduleResolver() {
    if (ctx) kmod_unref(ctx);
}

std::vector<std::string> moduleResolver::lookup(const std::string &alias) {
    std::vector<std::string> modules;
    if (alias.empty()) return modules;
    if (!ctx) ctx = openContext();
    if (!ctx) return modules;
    kmod_list *list = nullptr, *filtered = nullptr;
    if (kmod_module_new_from_lookup(ctx, alias.c_str(), &list) < 0 || !list) return modules;
    int status = kmod_module_apply_filter(ctx, KMOD_FILTER_BLACKLIST, list, &filtered);
    kmod_module_unref_list(list);
    if (status < 0) return modules;
    std::unique_ptr<kmod_list, decltype(&kmod_module_unref_list)> owner(filtered, kmod_module_unref_list);
    kmod_list *item;
    kmod_list_foreach(item, filtered) {
        std::unique_ptr<kmod_module, decltype(&kmod_module_unref)> mod(kmod_module_get_module(item), kmod_module_unref);
        const char *name = kmod_module_get_name(mod.get());
        if (modules.empty() || modules.back() != name) modules.emplace_back(name);
    }
    return modules;
}

}
