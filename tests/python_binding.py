"""Check native Python results against Perl XS on the same hardware fixtures."""

import json
import os
from pathlib import Path
import subprocess

import ldetect


sysfs = Path(os.environ["LDETECT_SYSFS_ROOT"])
# These two virtual PCI devices exercise pci_probe() on hosts with or without
# physical PCI devices, without depending on the host's device inventory.
(sysfs / "bus/xen").mkdir(parents=True)
(sysfs / "hypervisor").mkdir()
(sysfs / "hypervisor/uuid").write_text("11111111-1111-1111-1111-111111111111\n")
reference = json.loads(subprocess.check_output([
    "perl", "-Mblib", "-MLDetect", "-MJSON::PP", "-e", """
        print encode_json({
            pci => [grep { $_->{vendor} == 0x1a71 && $_->{driver} =~ /^xen_/ } LDetect::pci_probe()],
            usb => [LDetect::usb_probe()], dmi => [LDetect::dmi_probe()], hid => [LDetect::hid_probe()],
            class => [LDetect::usb_class2text(0x030102)],
            name => scalar LDetect::get_pci_description(0xffff, 0xffff)
        });
    """
], cwd=Path(__file__).resolve().parents[1] / "perl", timeout=30))

pci = [row for row in ldetect.pci_probe()
       if row["vendor"] == 0x1a71 and row["driver"].startswith("xen_")]
assert pci == reference["pci"] and {row["id"] for row in pci} == {0xfffa, 0xfffb}
assert all(type(row["is_pciexpress"]) is bool for row in pci)
for name, probe, count in (("usb", ldetect.usb_probe, 1), ("dmi", ldetect.dmi_probe, 3),
                           ("hid", ldetect.hid_probe, 2)):
    rows = probe()
    assert len(rows) == count and rows == reference[name], name
    rows[0].clear()
    assert probe() == reference[name], name

assert ldetect.usb_class2text(0x030102) == tuple(reference["class"])
assert ldetect.get_pci_description(0xffff, 0xffff) == reference["name"]
for function, args, exception in (
    (ldetect.get_pci_description, (-1, 0), OverflowError),
    (ldetect.get_pci_description, (0, 0x10000), OverflowError),
    (ldetect.usb_class2text, (0x100000000,), OverflowError),
    (ldetect.usb_class2text, ("mouse",), TypeError),
    (ldetect.pci_probe, (1,), TypeError),
):
    try:
        function(*args)
    except exception:
        pass
    else:
        raise AssertionError(f"{function.__name__}{args} should raise {exception.__name__}")

(sysfs / "bus/hid/devices/keyboard/uevent").write_bytes(b"HID_NAME=keyboard-\xff\n")
assert b"keyboard-\xff" in [row["description"].encode("utf-8", "surrogateescape")
                            for row in ldetect.hid_probe()]
os.environ["LDETECT_SYSFS_ROOT"] = str(sysfs / "empty")
assert ldetect.hid_probe() == [] and ldetect.usb_probe() == []
