#ifndef _LDETECT_PCI
#define _LDETECT_PCI

#include <iostream>
#include <iomanip>
#include <string>
#include <ostream>
#include <sstream>

#include "pciusb.h"
#include "interface.h"

#pragma GCC visibility push(default)



namespace ldetect {
    const std::string& pci_class2text(uint16_t class_id) EXPORTED;

    class pciEntry : public pciusbEntry {
	public:
	    pciEntry() : pciusbEntry(),
			//vendor(0xffff), device(0xffff),
			pci_domain(0), /*pci_bus(0xff), pci_device(0xff),*/
			pci_function(0xff), pci_revision(0), is_pciexpress(false) {}



	    uint16_t pci_domain; /* PCI domain id (16 bits wide in libpci) */
	    uint8_t pci_function; /* PCI function id 3 bits wide */
	    uint8_t pci_revision; /* PCI revision 8 bits wide */

	    bool is_pciexpress; /* is it PCI express */

	    std::string verbose() const EXPORTED;
	    std::string rev() const EXPORTED;

	    friend std::ostream& operator<<(std::ostream& os, const pciEntry& e) EXPORTED;
    };

    class pci : public pciusb, public interface<pciEntry> {
	public:
	    pci(std::string proc_pci_path="/proc/bus/pci") EXPORTED;
	    pci(const pci &p) EXPORTED;
	    pci& operator=(const pci &p) EXPORTED;
	    ~pci() EXPORTED;

	    // The reference remains valid until the next lookup or assignment on this object.
	    const std::string& getDescription(uint16_t vendor_id, uint16_t device_id) EXPORTED;
	    void probe(void) EXPORTED;

	protected:
	    void findModules(std::string &&fpciusbtable, bool descr_lookup) EXPORTED;

	
	private:
	    struct state;
	    std::unique_ptr<state> _state;
    };

}

#pragma GCC visibility pop

#endif
