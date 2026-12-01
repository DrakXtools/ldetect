#include <iomanip>
#include "common.h"
#include "pciusb.h"

namespace ldetect {

std::ostream& operator<<(std::ostream& os, const pciusbEntry& e) {
    printModule(os, e.module, e.kmodules);


    if (!e.text.empty())
	os << e.text;
    else
	os << "unknown (" << hexFmt(e.vendor) << "/" << hexFmt(e.device) << "/" << hexFmt(e.subvendor) << "/" << hexFmt(e.subdevice) << ")";

    return os;
}

}
