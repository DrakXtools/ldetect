# ldetect

Linux hardware detection for DrakX. The C++ library, Perl XS and CPython bindings, and
`lspcidrake` identify PCI, USB, DMI and HID devices and resolve kernel modules.

## Build and test

Use a GNU C++26 compiler (GCC 14 or later), GNU make, pkg-config, libpci,
libkmod, zlib, Python 3, Perl and a copy of `usb.ids`. The Perl binding also
requires the Perl development headers and ExtUtils::MakeMaker.

```sh
make -j4
make check
make install DESTDIR="$PWD/stage"
```

The default GCC shared build uses LTO and `-fwhole-program`. Public entry
points and the type information used by external C++ clients remain available.
For a conventional build use `make clean` followed by `make WHOLE_PROGRAM=0`.
Set `ZLIB=0` to read plain policy tables only.

The build finds PCI headers via pkg-config and common multiarch paths. For a
cross build, set `PCI_HEADERS` to the target pciutils `pci/header.h`,
`USB_IDS` to the build-time database and `USB_IDS_PATH` to its installed
location. Use `make check-cxx` to run the C++ regression tests alone.

For an alternate sysfs tree, set `LDETECT_SYSFS_ROOT`. `LDETECT_USB_IDS`
overrides the USB names file at runtime. `SHARE_PATH` selects the directory
containing the distribution's `ldetect-lst/` policy tables. PCI enumeration
uses libpci, or a procfs PCI directory supplied to `lspcidrake -p`.

On x86, the USB names reader selects AVX2 at runtime when available.
Other CPUs, including MIPSel, use the portable scanner. Set
`LDETECT_DISABLE_AVX2=1` to exercise the portable path on an AVX2 host.

## Python binding

Install the CPython development headers for the interpreter you select with
`PYTHON` (default `python3`). Build with `make python-binding`. For a staged
installation run `make install install-python DESTDIR="$PWD/stage"`.
`install-python` installs the extension into the interpreter's platform package
directory under `prefix`; packagers can override `PYTHON_PLATLIB`. The module
links to the installed shared libldetect.

```python
import ldetect

for device in ldetect.usb_probe():
    print(device["description"], device["driver"])
```

`pci_probe()`, `usb_probe()`, `dmi_probe()` and `hid_probe()` return fresh lists
of dictionaries using the Perl field names. IDs are integers, `is_pciexpress`
is a boolean, and text uses UTF-8 with surrogateescape for non-UTF-8 device
names. `get_pci_description(vendor_id, device_id)` takes two unsigned 16-bit IDs
and returns a string. `usb_class2text(class_id)` takes an unsigned 32-bit ID
and returns a tuple of class, subclass and protocol names.

To try the build before installation:

```sh
PYTHONPATH="$PWD/python" LD_LIBRARY_PATH="$PWD" python3 -c 'import ldetect; print(ldetect.hid_probe())'
```
