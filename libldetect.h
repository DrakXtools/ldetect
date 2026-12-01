#ifndef LIBLDETECT
#define LIBLDETECT

#include <cstdint>
#include <vector>
#include <string>
#include <iostream>
#include <memory>

#pragma GCC visibility push(default)
#if defined(__has_attribute) && __has_attribute(externally_visible)
#define EXPORTED __attribute__((externally_visible, visibility("default")))
#else
#define EXPORTED __attribute__((visibility("default")))
#endif
#define NON_EXPORTED __attribute__((visibility("hidden")))

namespace ldetect {

    class entry {
	public:
	    entry(const std::string &module, const std::string &text) EXPORTED :
		module(module), kmodules(), text(text) {}
	    entry() : module(), kmodules(), text() {}
	    entry(const entry &) = default;
	    entry &operator=(const entry &) = default;
	    entry(entry &&) = default;
	    entry &operator=(entry &&) = default;
	    virtual ~entry() {}

	    std::string module;
	    std::vector<std::string> kmodules;
	    std::string text;

	    friend std::ostream& operator<<(std::ostream& os, const entry& e) EXPORTED;
    };

    class bus {
	public:
	    bus() {}
	    virtual ~bus() {}

	    virtual void probe(void) = 0;
    };

}
#pragma GCC visibility pop

#endif
