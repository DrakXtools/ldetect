// Exercise the production USB names reader with newlines at every SIMD lane,
// partial final vectors and lines spanning multiple 8 KiB input blocks.
#include "usbnames.h"
#include <fstream>
#include <iostream>

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const std::string longName(17000, 'x');
    for (unsigned lane = 0; lane < 32; ++lane) {
        {
            std::ofstream ids(argv[1], std::ios::binary);
            ids << '#' << std::string(8190 + lane, '.') << "\n\n\n"
                << "1234  Vendor\r\n\t0001  " << longName << "\n"
                << std::string(64, '\n') << "\t0002  Tail" << std::string(lane, '!');
            ids.close();
            if (!ids) return 2;
        }
        ldetect::usbNames names{std::string(argv[1])};
        if (names.getVendor(0x1234) != "Vendor" ||
            names.getProduct(0x1234, 1) != longName ||
            names.getProduct(0x1234, 2) != "Tail" + std::string(lane, '!')) {
            std::cerr << "USB names mismatch at alignment " << lane << '\n';
            return 1;
        }
    }
}
