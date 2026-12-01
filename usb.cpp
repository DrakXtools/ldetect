#include "common.h"
#include "usb.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

#ifndef LDETECT_USB_IDS
#define LDETECT_USB_IDS "/usr/share/usb.ids"
#endif

namespace ldetect {

std::ostream& operator<<(std::ostream& os, const usbEntry& e) {
    os << static_cast<const pciusbEntry&>(e);
    const auto s = usb_class2text(e.class_id);
    if (!s.class_text.empty()) {
        os << " [" << s.class_text;
        if (!s.sub_text.empty()) os << "|" << s.sub_text;
        if (!s.prot_text.empty()) os << "|" << s.prot_text;
        os << "]";
    }
    return os;
}

usb::usb() = default;
usb::~usb() = default;

void usb::probe() {
    _entries.clear();
    const auto root = sysPath("/bus/usb/devices/");
    directory dir(opendir(root.c_str()));
    if (!dir) return;
    std::vector<std::string> paths;
    while (const auto *item = readdir(dir.get())) {
        std::string_view name(item->d_name);
        if (name.starts_with('.') || name.contains(':')) continue;
        auto path = root + item->d_name + "/";
        uint16_t vendor;
        if (!parseNumber(readLine(path + "idVendor"), vendor, 16)) continue;
        auto &e = _entries.emplace_back();
        e.vendor = vendor;
        parseNumber(readLine(path + "idProduct"), e.device, 16);
        parseNumber(readLine(path + "busnum"), e.bus, 10);
        parseNumber(readLine(path + "devnum"), e.pciusb_device, 10);
        parseNumber(readLine(path + "bConfigurationValue"), e.usb_port, 10);
        parseNumber(readLine(path + "bNumInterfaces"), e.interfaces, 10);
        e.devpath = readLine(path + "devpath");
        paths.push_back(std::move(path));
    }

    const char *ids = secure_getenv("LDETECT_USB_IDS");
    _names.select(_entries, ids && *ids ? ids : LDETECT_USB_IDS);
    for (std::size_t i = 0; i < _entries.size(); ++i) {
        auto &e = _entries[i];
        const auto &vendor = _names.getVendor(e.vendor);
        const auto &product = _names.getProduct(e.vendor, e.device);
        e.text = vendor.empty() ? readLine(paths[i] + "manufacturer") : vendor;
        e.text += '|';
        e.text += product.empty() ? readLine(paths[i] + "product") : product;
    }
    findModules("usbtable", false);
    // Unconfigured devices can expose a device class before any interface exists.
    for (std::size_t i = 0; i < _entries.size(); ++i) {
        if (_entries[i].class_id) continue;
        uint8_t cls, sub = 0, proto = 0;
        if (!parseNumber(readLine(paths[i] + "bDeviceClass"), cls, 16) || !cls) continue;
        parseNumber(readLine(paths[i] + "bDeviceSubClass"), sub, 16);
        parseNumber(readLine(paths[i] + "bDeviceProtocol"), proto, 16);
        _entries[i].class_id = (uint32_t(cls) << 16) | (sub << 8) | proto;
    }
}

namespace {
struct interfaceList {
    dirent **names = nullptr;
    int count;
    explicit interfaceList(const char *root) :
        count(scandir(root, &names, [](const dirent *e) {
            return std::strchr(e->d_name, ':') != nullptr ? 1 : 0;
        }, versionsort)) {}
    interfaceList(const interfaceList &) = delete;
    interfaceList &operator=(const interfaceList &) = delete;
    ~interfaceList() {
        for (int i = 0; i < count; ++i) std::free(names[i]);
        std::free(names);
    }
};
}

void usb::findModules(std::string &&table, bool descriptions) {
    if (_entries.empty()) return;
    ldetect::findModules(table, descriptions, _entries);
    const auto root = sysPath("/bus/usb/devices/");
    // Kernel interface numbers can be sparse. Scan actual interface names in numeric order.
    interfaceList interfaces(root.c_str());
    if (interfaces.count <= 0) return;
    auto end = interfaces.names + interfaces.count;
    moduleResolver resolver;
    for (auto &e : _entries) {
        auto prefix = std::to_string(e.bus) + "-" + e.devpath + ":" + std::to_string(e.usb_port) + ".";
        const bool lookup = e.module.empty() || e.module == "unknown" || !e.card.empty();
        auto it = std::lower_bound(interfaces.names, end, prefix, [](const dirent *entry, const auto &key) {
            return strverscmp(entry->d_name, key.c_str()) < 0;
        });
        for (; it != end && std::string_view((*it)->d_name).starts_with(prefix); ++it) {
            auto path = root + (*it)->d_name + "/";
            if (lookup) {
                for (auto &name : resolver.lookup(readLine(path + "modalias"))) {
                    if (std::find(e.kmodules.begin(), e.kmodules.end(), name) == e.kmodules.end())
                        e.kmodules.emplace_back(std::move(name));
                }
            }
            if (e.class_id) continue;
            unsigned cls = 0, sub = 0, proto = 0;
            if (parseNumber(readLine(path + "bInterfaceClass"), cls, 16)) {
                parseNumber(readLine(path + "bInterfaceSubClass"), sub, 16);
                parseNumber(readLine(path + "bInterfaceProtocol"), proto, 16);
                e.class_id = (cls << 16) | (sub << 8) | proto;
            }
        }
        if (lookup && !e.kmodules.empty()) e.module = e.kmodules.front();
    }
}
}
