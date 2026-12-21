PYTHON ?= python3
CXXSTD ?= -std=gnu++26
CXXFLAGS ?= -Os -Wall -Wextra
prefix ?= /usr

# Query the interpreter that will actually import the module (including venvs).
EXT_SUFFIX ?= $(shell $(PYTHON) -c 'import sysconfig as s; print(s.get_config_var("EXT_SUFFIX"))')
PYTHON_INCLUDES ?= $(shell $(PYTHON) -c 'import shlex, sysconfig as s; print(" ".join("-I" + shlex.quote(p) for p in dict.fromkeys(s.get_path(k) for k in ("include", "platinclude"))))')
PYTHON_PLATLIB ?= $(shell $(PYTHON) -c 'import sys, sysconfig as s; print(s.get_path("platlib", vars={"base": sys.argv[1], "platbase": sys.argv[1]}))' "$(prefix)")
module = ldetect$(EXT_SUFFIX)

.PHONY: all install
all: $(module)

$(module): ldetect.cpp ../libldetect.so $(wildcard ../*.h) Makefile
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(CXXSTD) -fPIC -fvisibility=hidden -I.. $(PYTHON_INCLUDES) \
		-shared $(LDFLAGS) -o $@ $< -L.. -lldetect

install: $(module)
	install -Dm755 $(module) "$(DESTDIR)$(PYTHON_PLATLIB)/$(module)"
