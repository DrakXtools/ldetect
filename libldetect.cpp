#include <iomanip>
#include "common.h"
#include "libldetect.h"

namespace ldetect {

std::ostream& operator<<(std::ostream& os, const entry& e) {
    printModule(os, e.module, e.kmodules);
    return os << e.text;
}

}
