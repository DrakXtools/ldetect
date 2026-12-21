headers = common.h gzstream.h lspcidrake.h
headers_api = dmi.h hid.h libldetect.h pci.h pciusb.h usb.h usbnames.h interface.h
lib_src = common.cpp modalias.cpp pciusb.cpp pci.cpp usb.cpp pciclass.cpp usbclass.cpp dmi.cpp hid.cpp usbnames.cpp gzstream.cpp libldetect.cpp
lib_objs = $(subst .cpp,.o,$(lib_src))
lib_major = libldetect.so.$(LIB_MAJOR)
libraries = libldetect.so $(lib_major) $(lib_major).$(LIB_MINOR) libldetect.a
ldetect_srcdir ?= .
PKG_CONFIG ?= pkg-config
PYTHON ?= python3
CXXSTD ?= -std=gnu++26
WHOLE_PROGRAM ?= 1
ifeq ($(LIBC),uclibc)
ifeq ($(origin CXX),default)
CXX = uclibc-g++
endif
CXXFLAGS += -fno-exceptions -fno-rtti
endif

WARNFLAGS += -Wall -Wextra -pedantic
OPTFLAGS ?= -Oz -fno-plt
ifeq (,$(findstring clang,$(CXX)))
FLTO ?= -flto -fuse-linker-plugin
ifneq ($(WHOLE_PROGRAM),0)
WHOLE_FLAGS = -fwhole-program
# GCC internalizes even default-visible C++ type metadata under -fwhole-program.
# Keep the Itanium ABI symbols external clients need for RTTI and subclassing.
bus_types = 3pci 3usb 3dmi 3hid
abi_tables = $(foreach t,$(bus_types),-Wl,-u,_ZTVN7ldetect$(t)E)
ifeq (,$(findstring -fno-rtti,$(CXXFLAGS)))
abi_types = $(foreach t,$(bus_types),-Wl,-u,_ZTIN7ldetect$(t)E)
endif
endif
endif
DEBUGFLAGS ?= -g
CXXFLAGS += $(DEBUGFLAGS) $(WARNFLAGS) $(OPTFLAGS) $(FLTO)
override CXXFLAGS += $(CXXSTD) -fPIC -fvisibility=hidden
LDFLAGS += -Wl,--no-undefined
packages = libkmod libpci
ifneq ($(ZLIB),0)
packages += zlib
else
ldetect_cppflags += -DLDETECT_NO_ZLIB
endif
ldetect_cppflags += $(shell $(PKG_CONFIG) --cflags $(packages))
LIBS += $(shell $(PKG_CONFIG) --libs $(packages))

pci_inc = $(shell $(PKG_CONFIG) --variable=includedir libpci)
multiarch = $(shell $(CXX) -print-multiarch 2>/dev/null)
PCI_HEADERS ?= $(firstword $(foreach d,$(pci_inc) $(pci_inc)/$(multiarch) /usr/include/$(multiarch) /usr/include,$(wildcard $(d)/pci/header.h)))
USB_IDS ?= $(firstword $(wildcard /usr/share/usb.ids /usr/share/hwdata/usb.ids /usr/share/misc/usb.ids /var/lib/usbutils/usb.ids))
USB_IDS_PATH ?= $(USB_IDS)
ifneq ($(USB_IDS_PATH),)
ldetect_cppflags += -DLDETECT_USB_IDS='"$(USB_IDS_PATH)"'
endif

# Preserve packager flags and allow including makefiles to append their own.
ifeq ($(origin CPPFLAGS),command line)
override CPPFLAGS += $(ldetect_cppflags)
else
CPPFLAGS += $(ldetect_cppflags)
endif

ifndef MDK_STAGE_ONE
NAME = ldetect
LIB_MAJOR = 0.13
LIB_MINOR = 11
VERSION=$(LIB_MAJOR).$(LIB_MINOR)

lib = lib
prefix = /usr
bindir = $(prefix)/bin
libdir = $(prefix)/$(lib)
includedir = $(prefix)/include

binaries = lspcidrake

all: $(binaries) $(libraries)

%.o: %.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c -o $@ $<

-include $(lib_objs:.o=.d)

lspcidrake.static: lspcidrake.cpp libldetect.a $(headers_api)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(WHOLE_FLAGS) -Wl,-O1 -o $@ $< libldetect.a $(LIBS)

lspcidrake: lspcidrake.cpp libldetect.so $(headers_api)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(WHOLE_FLAGS) -Wl,-z,relro -Wl,-O1 -o $@ $< ./libldetect.so

# LTO objects carry the implementation into the final GCC link. Reuse the
# same objects for the archive and shared object, applying whole-program
# optimization only at the final link where the ABI roots are known.
$(lib_major).$(LIB_MINOR): $(lib_objs) Makefile
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(WHOLE_FLAGS) $(abi_tables) $(abi_types) -shared -Wl,-z,relro -Wl,-O1,-soname,$(lib_major) -o $@ $(lib_objs) $(LIBS)

$(lib_major): $(lib_major).$(LIB_MINOR)
	ln -sf $< $@
libldetect.so: $(lib_major)
	ln -sf $< $@

libldetect.a: $(lib_objs)
	$(AR) rcs $@ $^

.PHONY: all check check-cxx clean install python-binding install-python

python-binding install-python: libldetect.so
	$(MAKE) -C python $(if $(filter install-python,$@),install,all) PYTHON="$(PYTHON)" CXX="$(CXX)" CXXSTD="$(CXXSTD)" prefix="$(prefix)"

tests/api-test: tests/api.cpp
tests/usb-lines: tests/usb-lines.cpp
tests/api-test tests/usb-lines: libldetect.so $(headers_api)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) -I. -o $@ $(filter %.cpp,$^) -L. -lldetect

check-cxx: tests/api-test tests/usb-lines
	LD_LIBRARY_PATH="$(CURDIR):$$LD_LIBRARY_PATH" $(PYTHON) tests/check.py

check: tests/api-test tests/usb-lines lspcidrake python-binding
	cd perl && CXX="$(CXX)" CXXSTD="$(CXXSTD)" perl Makefile.PL && $(MAKE)
	LD_LIBRARY_PATH="$(CURDIR):$$LD_LIBRARY_PATH" $(PYTHON) tests/check.py --cli --perl --python

clean:
	@if test -f perl/Makefile; then $(MAKE) -C perl realclean; fi
	rm -f *~ *.o *.d python/ldetect*.so tests/api-test tests/usb-lines lspcidrake.static pciclass.cpp usbclass.cpp $(binaries) $(libraries)

install: $(binaries) $(libraries)
	install -d "$(DESTDIR)$(bindir)" "$(DESTDIR)$(libdir)/pkgconfig" "$(DESTDIR)$(includedir)/ldetect"
	install -m755 $(binaries) "$(DESTDIR)$(bindir)"
	cp -a $(libraries) "$(DESTDIR)$(libdir)"
	install -m644 $(headers_api) "$(DESTDIR)$(includedir)/ldetect"
	sed	-e "s#@PREFIX@#$(prefix)#g" \
	  	-e "s#@LIBDIR@#$(libdir)#g" \
		-e "s#@INCLUDEDIR@#$(includedir)#g" \
		-e "s#@REQUIRES@#$(packages)#g" -e "s#@VERSION@#$(VERSION)#g" \
		ldetect.pc.in > "$(DESTDIR)$(libdir)/pkgconfig/ldetect.pc"

dist: dist-git
	git tag $(NAME)-$(VERSION)
	$(info $(NAME)-$(VERSION).tar.xz is ready)


tar:
	@if [ -e ".svn" ]; then \
		$(MAKE) dist-svn; \
	elif [ -e ".git" ]; then \
		$(MAKE) dist-git; \
	else \
		echo "Unknown SCM (not SVN nor GIT)";\
		exit 1; \
	fi;

dist-svn:
	svn export -q -rBASE . $(NAME)-$(VERSION)
	tar cfa ../$(NAME)-$(VERSION).tar.xz $(NAME)-$(VERSION)
	rm -rf $(NAME)-$(VERSION)

dist-git:
	@archive="$(NAME)-$(VERSION).tar.xz"; tmp="$$archive.$$$$.tmp"; \
		trap 'rm -f "$$tmp"' 0; \
		git -c tar.tar.xz.command='xz -vc' archive --format=tar.xz \
			--prefix="$(NAME)-$(VERSION)/" HEAD > "$$tmp" && mv -f "$$tmp" "$$archive"


log:
	svn2cl --authors ../common/username.xml --accum

gdb: lspcidrake
	LD_LIBRARY_PATH=$(PWD) gdb -q ./lspcidrake

run: lspcidrake
	LD_LIBRARY_PATH=$(PWD)  ./lspcidrake
endif

# Make parses spaces in prerequisites before the shell sees the quoted path.
ldetect_space := $(subst ,, )
ldetect_prerequisite = $(subst $(ldetect_space),\$(ldetect_space),$(1))
pci_api_header := $(if $(PCI_HEADERS),$(shell dirname -- "$(PCI_HEADERS)")/pci.h)

$(ldetect_srcdir)/pciclass.cpp: $(ldetect_srcdir)/generate_pciclass.py $(call ldetect_prerequisite,$(PCI_HEADERS)) $(call ldetect_prerequisite,$(pci_api_header))
	@test -n "$(PCI_HEADERS)" || { echo "Set PCI_HEADERS to pci/header.h from libpci-dev" >&2; exit 1; }
	@tmp="$@.$$$$.tmp"; trap 'rm -f "$$tmp"' 0; \
		$(PYTHON) "$<" "$$tmp" "$(pci_api_header)" "$(PCI_HEADERS)" && mv -f "$$tmp" "$@"

$(ldetect_srcdir)/usbclass.cpp: $(ldetect_srcdir)/generate_usbclass.pl $(call ldetect_prerequisite,$(USB_IDS))
	@test -f "$(USB_IDS)" || { echo "Set USB_IDS to the usb.ids database" >&2; exit 1; }
	@tmp="$@.$$$$.tmp"; trap 'rm -f "$$tmp"' 0; \
		perl "$<" "$(USB_IDS)" > "$$tmp" && mv -f "$$tmp" "$@"
