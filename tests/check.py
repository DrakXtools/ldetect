"""Exercise the public library against a temporary procfs, sysfs and policy database."""

import gzip
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
api = root / "tests/api-test"


def put(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(value)


with tempfile.TemporaryDirectory() as tmp:
    base = Path(tmp)
    proc = base / "proc"
    put(proc / "devices", "0000 12345678 0 0 0 0 0 0 0\n")
    config = bytearray(256)
    struct.pack_into("<HH", config, 0, 0x1234, 0x5678)
    config[8] = 7
    config[11] = 2
    struct.pack_into("<HH", config, 0x2c, 0xabcd, 0xef01)
    (proc / "00").mkdir()
    (proc / "00/00.0").write_bytes(config)

    tables = base / "ldetect-lst"
    put(tables / "pcitable", '0x1234\t0x5678\t"generic"\n'
        '0x1234\t0x5678\t0xabcd\t0xef01\t"fixture_driver"')
    put(tables / "dmitable", "sys_vendor: Acme.*\n  product_name: Notebook\n  => Module: test_dmi")
    put(base / "ids", "1234  Database Vendor\n\tffff  Another Product")
    sysfs = base / "sys"
    usb = sysfs / "bus/usb/devices"
    for field, value in {"idVendor": "1234", "idProduct": "5678", "busnum": "10",
                         "devnum": "12", "devpath": "2", "bConfigurationValue": "1",
                         "bNumInterfaces": "1", "product": "Sysfs Product"}.items():
        put(usb / "10-2" / field, value + "\n")
    for field, value in {"bInterfaceClass": "03", "bInterfaceSubClass": "01",
                         "bInterfaceProtocol": "02"}.items():
        put(usb / "10-2:1.4" / field, value + "\n")
    put(sysfs / "class/dmi/id/sys_vendor", "Acme Inc\n")
    put(sysfs / "class/dmi/id/product_name", "Notebook\n")
    env = dict(os.environ, SHARE_PATH=str(base), LDETECT_SYSFS_ROOT=str(sysfs),
               LDETECT_USB_IDS=str(base / "ids"))
    subprocess.run([api, proc], check=True, env=env, timeout=15)
    if os.environ.get("ZLIB") != "0":
        for table in [tables / "pcitable", tables / "dmitable"]:
            table.with_suffix(".gz").write_bytes(gzip.compress(table.read_bytes()))
            table.unlink()
        subprocess.run([api, proc], check=True, env=env, timeout=15)
    if "--cli" in sys.argv:
        cli = subprocess.check_output([root / "lspcidrake", "-v", "-p", proc], env=env,
                                      text=True, timeout=15)
        assert "fixture_driver" in cli and "vendor:1234 device:5678" in cli
        assert len(cli.splitlines()) == 1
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
