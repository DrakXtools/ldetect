#include <cstdio>
#include <getopt.h>
#include <unistd.h>
#include "dmi.h"
#include "hid.h"
#include "pci.h"
#include "usb.h"
#ifdef DRAKX_ONE_BINARY
#include "lspcidrake.h"
#endif

namespace {

template<class Bus>
void listBus() {
    Bus bus;
    bus.probe();
    for (std::size_t i = 0; i < bus.size(); ++i)
        std::cout << bus[i] << '\n';
}

}

#ifdef DRAKX_ONE_BINARY
int ldetect::lspcidrake_main(int argc, char *argv[]) {
#else
int main(int argc, char *argv[]) {
#endif
    bool verbose = false;
    const char *alternate = nullptr;
    const option options[] = {{"verbose", no_argument, nullptr, 'v'},
                              {"pci-file", required_argument, nullptr, 'p'}, {}};
    optind = 0;
    int opt;
    while ((opt = getopt_long(argc, argv, "vp:", options, nullptr)) != -1) {
        switch (opt) {
        case 'v': verbose = true; break;
        case 'p': alternate = optarg; break;
        default:
            std::cerr << "Usage: lspcidrake [-v|--verbose] [-p|--pci-file PROC_PCI_DIRECTORY]\n";
            return 1;
        }
    }

    const char *proc = alternate ? alternate : "/proc/bus/pci";
    if (alternate && access((std::string(proc) + "/devices").c_str(), R_OK) != 0) {
        std::perror(proc);
        return 1;
    }
    if (alternate || access(proc, F_OK) == 0 || access("/sys/bus/pci/devices", F_OK) == 0) {
        ldetect::pci pci(proc);
        pci.probe();
        for (std::size_t i = 0; i < pci.size(); ++i) {
            const auto &device = pci[i];
            std::cout << device;
            if (verbose) std::cout << device.verbose();
            std::cout << device.rev() << '\n';
        }
    }
    if (!alternate) {
        listBus<ldetect::usb>();
        listBus<ldetect::dmi>();
        listBus<ldetect::hid>();
    }
    return 0;
}
