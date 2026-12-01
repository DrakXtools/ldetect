# ldetect

Linux hardware detection for DrakX. The C++ library, Perl XS binding and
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
