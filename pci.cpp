extern "C" {
#include <pci/pci.h>
}
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <pci/header.h>
#include <cstdio>
#include <string_view>
#include <unistd.h>

#include "common.h"
#include "pci.h"

/* /proc files're 256 bytes but we only need first 64 bytes*/
constexpr unsigned configSpaceSize = 64;

namespace ldetect {

std::string pciEntry::verbose() const {
    const bool subsystem = subvendor != 0xffff || subdevice != 0xffff;
    std::string result;
    result.reserve(subsystem ? sizeof(" (vendor:ffff device:ffff subv:ffff subd:ffff)") - 1
                             : sizeof(" (vendor:ffff device:ffff)") - 1);
    result.append(" (vendor:").append(hexFmt(vendor, 4, false));
    result.append(" device:").append(hexFmt(device, 4, false));
    if (subsystem) {
        result.append(" subv:").append(hexFmt(subvendor, 4, false));
        result.append(" subd:").append(hexFmt(subdevice, 4, false));
    }
    result.push_back(')');
    return result;
}

std::string pciEntry::rev() const {
    return pci_revision ? " (rev: " + hexFmt(pci_revision, 2, false) + ")" : "";
}

std::ostream& operator<<(std::ostream& os, const pciEntry& e) {
    os << static_cast<const pciusbEntry&>(e);
    if (e.class_id) {
	const std::string &s = pci_class2text(e.class_id);
	if (s != "NOT_DEFINED")
	    os << " [" << s << "]";
    }

    return os;
}

struct pci::state {
    struct release {
        void operator()(pci_access *p) const { pci_cleanup(p); }
    };
    std::string path;
    std::unique_ptr<pci_access, release> access;
    std::string description;

    explicit state(const std::string &path) : path(path) { reset(); }
    void reset() {
        access.reset(pci_alloc());
        pci_set_param(access.get(), const_cast<char *>("proc.path"), path.data());
        if (path != "/proc/bus/pci") access->method = PCI_ACCESS_PROC_BUS_PCI;
        pci_init(access.get());
        access->numeric_ids = 0;
    }
};

pci::pci(std::string path) : _state(std::make_unique<state>(path)) {}

pci::pci(const pci &other) : interface<pciEntry>(other),
    _state(std::make_unique<state>(other._state->path)) {}

pci& pci::operator=(const pci &other) {
    if (this != &other) {
        pci copy(other);
        _entries.swap(copy._entries);
        _state.swap(copy._state);
    }
    return *this;
}

pci::~pci() = default;

static void describe(pci_access *access, uint16_t vendor, uint16_t device, int flags, std::string &out) {
    char vendorBuf[128], deviceBuf[128];
    const char *vendorName = pci_lookup_name(access, vendorBuf, sizeof(vendorBuf), PCI_LOOKUP_VENDOR | flags, vendor);
    const char *deviceName = pci_lookup_name(access, deviceBuf, sizeof(deviceBuf), PCI_LOOKUP_DEVICE, vendor, device);
    out.assign(vendorName ? vendorName : "").append("|").append(deviceName ? deviceName : "");
}

const std::string& pci::getDescription(uint16_t vendor, uint16_t device) {
    describe(_state->access.get(), vendor, device, PCI_LOOKUP_NO_NUMBERS, _state->description);
    return _state->description;
}

static void readSubsystem(pci_dev *dev, pciEntry &entry) {
    const auto header = pci_read_byte(dev, PCI_HEADER_TYPE) & 0x7f;
    int offset = PCI_SUBSYSTEM_VENDOR_ID;
    if (header != PCI_HEADER_TYPE_NORMAL) {
#ifdef PCI_FILL_SUBSYS
        // Some backends can supply these IDs even with restricted config access.
        if (pci_fill_info(dev, PCI_FILL_SUBSYS) & PCI_FILL_SUBSYS) {
            entry.subvendor = dev->subsys_vendor_id;
            entry.subdevice = dev->subsys_id;
            return;
        }
#endif
        if (header == PCI_HEADER_TYPE_CARDBUS) {
            offset = PCI_CB_SUBSYSTEM_VENDOR_ID;
        } else if (header == PCI_HEADER_TYPE_BRIDGE) {
            auto *cap = pci_find_cap(dev, PCI_CAP_ID_SSVID, PCI_CAP_NORMAL);
            if (!cap) return;
            offset = cap->addr + PCI_SSVID_VENDOR;
        } else {
            return;
        }
    }
    const auto ids = pci_read_long(dev, offset);
    entry.subvendor = ids & 0xffff;
    entry.subdevice = ids >> 16;
}

void pci::probe() {
    _entries.clear();
    if (_state->access->devices) _state->reset();
    auto *access = _state->access.get();
    pci_scan_bus(access);

    for (auto *dev = access->devices; dev; dev = dev->next) {
        auto &e = _entries.emplace_back();
        uint8_t buf[configSpaceSize];
        if (pci_read_block(dev, 0, buf, sizeof(buf)))
            pci_setup_cache(dev, buf, sizeof(buf));
        pci_fill_info(dev, PCI_FILL_IDENT | PCI_FILL_CLASS | PCI_FILL_CAPS);
        describe(access, dev->vendor_id, dev->device_id, 0, e.text);
	e.vendor =     dev->vendor_id;
	e.device =     dev->device_id;
	e.pci_domain = dev->domain;
	e.bus =        dev->bus;
	e.pciusb_device = dev->dev;
	e.pci_function = dev->func;

	e.class_id = dev->device_class;
        readSubsystem(dev, e);
	e.pci_revision = pci_read_byte(dev, PCI_REVISION_ID);

	if ((e.subvendor == 0 && e.subdevice == 0) ||
		(e.subvendor == e.vendor && e.subdevice == e.device)) {
	    e.subvendor = 0xffff;
	    e.subdevice = 0xffff;
	}

	e.is_pciexpress = pci_find_cap(dev, PCI_CAP_ID_EXP, PCI_CAP_NORMAL) != nullptr;
        pci_setup_cache(dev, nullptr, 0);

	/* special case for realtek 8139 that has two drivers */
	if (e.vendor == 0x10ec && e.device == 0x8139) {
	    if (e.pci_revision < 0x20)
		e.module = "8139too";
	    else
		e.module = "8139cp";
	}
    }

    if (::access(sysPath("/bus/xen").c_str(), F_OK) == 0) {
        auto uuid = readLine(sysPath("/hypervisor/uuid"));
        if (!uuid.empty() && uuid != "00000000-0000-0000-0000-000000000000") {
            auto xen = [&](uint16_t device, uint16_t cls, const char *name, const char *module) {
                auto &e = _entries.emplace_back();
                e.vendor = 0x1a71;
                e.device = device;
                e.subvendor = e.subdevice = 0;
                e.class_id = cls;
                e.text = std::string("XenSource, Inc.|") + name;
                e.module = module;
            };
            xen(0xfffa, 0x0106, "Block Frontend", "xen_blkfront");
            xen(0xfffb, 0x0200, "Network Frontend", "xen_netfront");
        }
    }
    findModules("pcitable", false);
}

void pci::findModules(std::string &&fpciusbtable, bool descr_lookup) {
    ldetect::findModules(fpciusbtable, descr_lookup, _entries);
    moduleResolver resolver;
    const auto devices = sysPath("/bus/pci/devices/");
    for (auto &e : _entries) {
        if (!e.module.empty() && e.module != "unknown" && e.card.empty()) continue;
        char address[32];
        std::snprintf(address, sizeof(address), "%04x:%02x:%02x.%x",
                      unsigned(e.pci_domain), unsigned(e.bus), unsigned(e.pciusb_device), unsigned(e.pci_function));
        auto path = devices + address;
        char target[4096];
        const auto length = readlink((path + "/driver").c_str(), target, sizeof(target));
        if (length > 0 && static_cast<size_t>(length) < sizeof(target)) {
            std::string_view driver(target, length);
            e.module = driver.substr(driver.find_last_of('/') + 1);
        }
        e.kmodules = resolver.lookup(readLine(path + "/modalias"));
    }
}

}
