#include "common.h"
#include "hid.h"
#include <utility>

namespace ldetect {

hid::hid() = default;
hid::~hid() = default;

void hid::probe() {
    _entries.clear();
    const auto root = sysPath("/bus/hid/devices/");
    directory dir(opendir(root.c_str()));
    if (!dir) return;
    moduleResolver resolver;
    char eventBuffer[1024];
    std::string line;
    while (const auto *item = readdir(dir.get())) {
        if (item->d_name[0] == '.') continue;
        auto path = root + item->d_name + "/";
        auto modules = resolver.lookup(readLine(path + "modalias"));
        if (modules.empty()) continue;
        auto &entry = _entries.emplace_back();
        entry.module = std::move(modules.front());
        entry.text = "HID Device";
        std::ifstream events;
        events.rdbuf()->pubsetbuf(eventBuffer, sizeof(eventBuffer));
        events.open(path + "uevent");
        constexpr std::string_view key = "HID_NAME=";
        while (std::getline(events, line)) {
            if (line.starts_with(key)) {
                line.erase(0, key.size());
                entry.text = std::move(line);
                break;
            }
        }
    }
}

}
