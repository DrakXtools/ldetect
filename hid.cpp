#include "common.h"
#include "hid.h"

namespace ldetect {

hid::hid() = default;
hid::~hid() = default;

void hid::probe() {
    _entries.clear();
    const auto root = sysPath("/bus/hid/devices/");
    directory dir(opendir(root.c_str()));
    if (!dir) return;
    moduleResolver resolver;
    while (const auto *item = readdir(dir.get())) {
        if (item->d_name[0] == '.') continue;
        auto path = root + item->d_name + "/";
        auto modules = resolver.lookup(readLine(path + "modalias"));
        if (modules.empty() || (!_entries.empty() && _entries.back().module == modules.front())) continue;
        std::ifstream events(path + "uevent");
        std::string name = "HID Device", line;
        while (std::getline(events, line)) {
            constexpr std::string_view key = "HID_NAME=";
            if (line.starts_with(key)) {
                name = line.substr(key.size());
                break;
            }
        }
        _entries.emplace_back(modules.front(), name);
    }
}

}
