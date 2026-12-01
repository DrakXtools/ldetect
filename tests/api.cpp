#include "dmi.h"
#include "hid.h"
#include "pci.h"
#include "usb.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <typeinfo>
#include <type_traits>

static_assert(std::is_nothrow_move_constructible_v<ldetect::entry>);
static_assert(std::is_nothrow_move_constructible_v<ldetect::pciEntry>);
static_assert(std::is_nothrow_move_constructible_v<ldetect::usbEntry>);

static void require(bool condition, const char *message) {
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}

int main(int argc, char **argv) {
    require(argc == 2, "expected PCI fixture path");
    ldetect::pci devices(argv[1]);
    devices.probe();
    require(devices.size() == 4, "PCI fixture");
    const char *drivers[] = {"fixture_driver", "generic", "bridge_driver", "cardbus_driver"};
    const uint16_t subvendors[] = {0xabcd, 0xffff, 0x4321, 0xbeef};
    const uint16_t subdevices[] = {0xef01, 0xffff, 0xdcba, 0xcafe};
    for (std::size_t i = 0; i < devices.size(); ++i) {
        const auto &entry = devices[i];
        require(entry.vendor == 0x1234 && entry.device == 0x5678 && entry.pci_revision == 7, "PCI config");
        auto slot = entry.pciusb_device;
        require(slot < 4 && entry.subvendor == subvendors[slot] && entry.subdevice == subdevices[slot],
                "PCI subsystem IDs follow the header layout");
        require(entry.module == drivers[slot], "subsystem-specific module selection");
    }
    ldetect::pci copy(devices), assigned(argv[1]);
    assigned = copy;
    assigned = assigned;
    copy.probe();
    devices.probe();
    require(copy.size() == 4 && devices.size() == 4 && assigned.size() == 4, "repeat probes and copies");
    const auto &name = assigned.getDescription(0x1234, 0x5678);
    require(name.find('|') != name.npos, "PCI description");
    auto before = name;
    copy.getDescription(0xffff, 0xffff);
    require(name == before, "independent PCI description references");
    require(ldetect::pci_class2text(0x0200) == "NETWORK_ETHERNET", "known PCI class");
    require(ldetect::pci_class2text(0xdead) == "NOT_DEFINED", "unknown PCI class");

    ldetect::usbNames names{std::string(std::getenv("LDETECT_USB_IDS"))};
    require(names.getVendor(0x1234) == "Database Vendor", "split vendor ID and CRLF");
    require(names.getProduct(0x1234, 0xabcd) == std::string(17000, 'X'), "multi-block USB name");
    require(names.getProduct(0x1234, 0xffff) == "Another Product", "last duplicate at EOF");
    require(names.getProduct(0x1234, 0x0123).empty(), "nested interface is not a product");
    require(names.getProduct(0xabcd, 0x1234) == "Not ours", "different vendor section");

    // An external subclass needs the base vtable and the inherited virtual functions.
    struct usbClient : ldetect::usb { using ldetect::usb::findModules; };
    usbClient usb;
    for (int scan = 0; scan < 3; ++scan) {
        usb.probe();
        require(usb.size() == 1, "USB refresh");
        const auto &device = usb[0];
        require(device.bus == 10 && device.pciusb_device == 12, "decimal USB numbering");
        require(device.text == "Database Vendor|Sysfs Product", "USB database and sysfs fallback");
        require(device.class_id == 0x030102, "sparse USB interface");
        require(device.module == "usb_driver", "USB module table ignores unrelated or incomplete rules");
    }
    usb.findModules("usbtable", true);
    require(usb[0].text == "Policy description with spaces", "requested USB policy description");
    auto configuration = std::string(std::getenv("LDETECT_SYSFS_ROOT")) +
                         "/bus/usb/devices/10-2/bConfigurationValue";
    std::ofstream(configuration) << "0\n";
    usb.probe();
    require(usb.size() == 1 && usb[0].class_id == 0x090001, "USB class without an active interface");
    std::ofstream(configuration) << "1\n";
    require(ldetect::usb_class2text(0x030102).prot_text == "Mouse", "USB protocol lookup");
    require(ldetect::usb_class2text(0xff0102).class_text.empty(), "vendor-specific USB class");
    ldetect::dmi dmi;
    dmi.probe();
    require(dmi.size() == 3, "DMI rules match both machines");
    bool foundDell = false, foundBoard = false, foundToshiba = false;
    for (std::size_t i = 0; i < dmi.size(); ++i) {
        const auto &machine = dmi[i];
        if (machine.module == "i8k" && machine.text == "Dell Inc.|Latitude D620") foundDell = true;
        if (machine.module == "board_driver" && machine.text == "Acme|Rev A") {
            require(foundDell, "DMI table order within a machine");
            foundBoard = true;
        }
        if (machine.module == "toshiba" && machine.text == "TOSHIBA|TOSHIBA") foundToshiba = true;
    }
    require(foundDell && foundBoard && foundToshiba, "DMI labels, sysfs names and descriptions");
    auto productPath = std::string(std::getenv("LDETECT_SYSFS_ROOT")) + "/class/dmi/id/product_name";
    std::ofstream(productPath) << "Other model\n";
    dmi.probe();
    require(dmi.size() == 2, "DMI reads attributes again on refresh");
    for (std::size_t i = 0; i < dmi.size(); ++i) require(dmi[i].module != "i8k", "DMI drops stale product");
    std::ofstream(productPath) << "Latitude D620\n";
    ldetect::hid hid;
    hid.probe();
    require(hid.size() == 2, "HID devices sharing a driver");
    require(hid[0].module == "ldetect_fixture_driver" && hid[1].module == hid[0].module,
            "shared HID driver");
    require((hid[0].text == "keyboard" && hid[1].text == "mouse") ||
            (hid[1].text == "keyboard" && hid[0].text == "mouse"), "distinct HID device names");
#ifdef __cpp_rtti
    ldetect::bus *buses[] = {&devices, &usb, &hid, &dmi};
    require(typeid(*buses[0]) == typeid(ldetect::pci) && dynamic_cast<ldetect::usb *>(buses[1]) == &usb
         && typeid(*buses[2]) == typeid(ldetect::hid) && typeid(*buses[3]) == typeid(ldetect::dmi),
         "exported bus RTTI");
#endif
}
