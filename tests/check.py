"""Exercise the public library against a temporary procfs, sysfs and policy database."""

import gzip
import os
from pathlib import Path
import shlex
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
api = root / "tests/api-test"


def put(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(value)


def check_large_pci_class_table(base):
    header = base / "classes.h"
    header.write_text("#define PCI_CLASS_NOT_DEFINED 0x0000\n" + "".join(
        f"#define PCI_CLASS_SYNTHETIC_ENTRY_{i:05d} 0x{i:04x}\n" for i in range(1, 5001)))
    generated = base / "pciclass.cpp"
    subprocess.run([sys.executable, root / "generate_pciclass.py", generated, header], check=True)
    client = base / "lookup.cpp"
    client.write_text('#include "pci.h"\nint main() {\n'
                      '    return ldetect::pci_class2text(5000) != "SYNTHETIC_ENTRY_05000";\n}\n')
    compiler = shlex.split(os.environ.get("CXX", "g++"))
    standard = shlex.split(os.environ.get("CXXSTD", "-std=gnu++26"))
    binary = base / "lookup"
    subprocess.run([*compiler, *standard, "-I", root, generated, client, "-o", binary], check=True)
    subprocess.run([binary], check=True)


with tempfile.TemporaryDirectory() as tmp:
    base = Path(tmp)
    check_large_pci_class_table(base)
    for disable in ("0", "1"):
        subprocess.run([root / "tests/usb-lines", base / "alignment.ids"], check=True,
                       env=dict(os.environ, LDETECT_DISABLE_AVX2=disable), timeout=15)
    proc = base / "proc"
    put(proc / "devices", "".join(f"{slot << 3:04x} 12345678 0 0 0 0 0 0 0\n"
                                  for slot in range(4)))
    config = bytearray(256)
    struct.pack_into("<HH", config, 0, 0x1234, 0x5678)
    config[8] = 7
    config[11] = 2
    struct.pack_into("<HH", config, 0x2c, 0xabcd, 0xef01)
    (proc / "00").mkdir()
    (proc / "00/00.0").write_bytes(config)
    # Type 1 uses 0x2c for a memory window. Only the optional SSVID
    # capability carries the subsystem IDs. Set the multifunction bit too.
    config[0x0e] = 0x81
    config[0x0a:0x0c] = bytes([4, 6])
    (proc / "00/01.0").write_bytes(config)
    config[0x06] = 0x10
    config[0x34] = 0x50
    config[0x50] = 0x0d
    struct.pack_into("<HH", config, 0x54, 0x4321, 0xdcba)
    (proc / "00/02.0").write_bytes(config)
    config[0x0e] = 2
    config[0x0a] = 7
    config[0x06] = 0
    struct.pack_into("<HH", config, 0x40, 0xbeef, 0xcafe)
    (proc / "00/03.0").write_bytes(config)

    tables = base / "ldetect-lst"
    put(tables / "pcitable", '0x1234\t0x5678\t"generic"\n'
        '0x1234\t0x5678\t0xabcd\t0xef01\t"fixture_driver"\n'
        '0x1234\t0x5678\t0x4321\t0xdcba\t"bridge_driver"\n'
        '0x1234\t0x5678\t0xbeef\t0xcafe\t"cardbus_driver"')
    put(tables / "usbtable",
        '0xffff 0x5678 "unrelated_vendor"\n'
        '0x1234 0xffff "unrelated_device"\n'
        '  "0x1234" 0x5678 "usb_driver" "Policy description with spaces"\r\n'
        '0x1234 0x5678 0xffff "incomplete_subsystem"')
    put(tables / "dmitable",
        "System/Manufacturer: Dell .*\n"
        "  System/Product Name: Inspiron.*\n  => Module: i8k\n  => Pkg: i8kutils\n"
        "  System/Product Name: Latitude.*\n  => Module: i8k\n"
        "System/Manufacturer: TOSHIBA\n"
        "  BIOS/Vendor: TOSHIBA\n  => Module: toshiba\n"
        "board_vendor: Acme\n   Base Board/Product Name: Rev A\n"
        "   => Type: laptop\n   => Module:  \r\n   => Module: board_driver")
    # Split the first vendor ID across an 8 KiB read and end the final
    # product at EOF. Include a product name longer than two read blocks.
    ids = base / "ids"
    put(ids, "#" + "x" * 8188 + "\n"
        "1234  Database Vendor\r\n\r\n\tffff  First spelling\n"
        "\tabcd  " + "X" * 17000 + "\r\n"
        "\t\t123  Nested interface\n"
        "abcd  Different vendor\n\t1234  Not ours\n"
        "1234  Database Vendor\n\tffff  Another Product")
    sysfs = base / "sys"
    usb = sysfs / "bus/usb/devices"
    for field, value in {"idVendor": "1234", "idProduct": "5678", "busnum": "10",
                         "devnum": "12", "devpath": "2", "bConfigurationValue": "1",
                         "bDeviceClass": "09", "bDeviceSubClass": "00", "bDeviceProtocol": "01",
                         "bNumInterfaces": "1", "product": "Sysfs Product"}.items():
        put(usb / "10-2" / field, value + "\n")
    for field, value in {"bInterfaceClass": "03", "bInterfaceSubClass": "01",
                         "bInterfaceProtocol": "02"}.items():
        put(usb / "10-2:1.4" / field, value + "\n")
    put(tables / "dkms-modules.alias", "alias ldetect_fixture_hid_* ldetect_fixture_driver\n")
    for device in ("keyboard", "mouse"):
        hid = sysfs / "bus/hid/devices" / device
        put(hid / "modalias", f"ldetect_fixture_hid_{device}\n")
        put(hid / "uevent", f"HID_NAME={device}\n")
    dell = sysfs / "class/dmi/id"
    put(dell / "sys_vendor", "Dell Inc.\n")
    put(dell / "product_name", "Latitude D620\n")
    put(dell / "board_vendor", "Acme\n")
    put(dell / "board_name", "Rev A\n")
    toshiba = sysfs / "class/dmi/other"
    put(toshiba / "sys_vendor", "TOSHIBA\n")
    put(toshiba / "bios_vendor", "TOSHIBA\n")
    env = dict(os.environ, SHARE_PATH=str(base), LDETECT_SYSFS_ROOT=str(sysfs),
               LDETECT_USB_IDS=str(base / "ids"))
    subprocess.run([api, proc], check=True, env=env, timeout=15)
    if os.environ.get("ZLIB") != "0":
        for table in [tables / "pcitable", tables / "dmitable", tables / "usbtable"]:
            table.with_suffix(".gz").write_bytes(gzip.compress(table.read_bytes()))
            table.unlink()
        compressed_ids = ids.with_suffix(".gz")
        compressed_ids.write_bytes(gzip.compress(ids.read_bytes()))
        env["LDETECT_USB_IDS"] = str(compressed_ids)
        subprocess.run([api, proc], check=True, env=env, timeout=15)
    if "--cli" in sys.argv:
        cli = subprocess.check_output([root / "lspcidrake", "-v", "-p", proc], env=env,
                                      text=True, timeout=15)
        assert "fixture_driver" in cli and "vendor:1234 device:5678" in cli
        assert len(cli.splitlines()) == 4
    if "--perl" in sys.argv:
        subprocess.run(["perl", "-Mblib", "-MLDetect", "-e", """
            my ($entry) = LDetect::usb_probe();
            die "USB results" unless $entry->{pci_bus} == 10 && $entry->{pci_device} == 12
                && $entry->{description} eq "Database Vendor|Sysfs Product";
            my @class = LDetect::usb_class2text(0x030102);
            die "USB class" unless @class == 3 && $class[2] eq "Mouse";
            my $name = LDetect::get_pci_description(0xffff, 0xffff);
            LDetect::get_pci_description(0x1234, 0x5678);
            die "PCI description" unless defined($name) && $name =~ /[|]/;
        """], cwd=root / "perl", env=env, check=True, timeout=15)
    if "--python" in sys.argv:
        subprocess.run([sys.executable, root / "tests/python_binding.py"], check=True, timeout=75,
                       env=dict(env, PYTHONPATH=str(root / "python")))
