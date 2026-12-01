#!/usr/bin/env python3
"""Generate a sorted PCI class index without per-class dynamic relocations."""

import re
import sys
from pathlib import Path

classes = {}
pattern = re.compile(r"^#define\s+PCI_CLASS_(\w+)\s+(0x[\da-fA-F]{4})\b")
for header in sys.argv[2:]:
    for line in Path(header).read_text().splitlines():
        match = pattern.match(line)
        if match:
            name, value = match.groups()
            classes.setdefault(int(value, 16), name)

if not classes or 0 not in classes:
    sys.exit("PCI_CLASS_NOT_DEFINED missing from pci headers")

with Path(sys.argv[1]).open("w") as out:
    out.write('''// Generated from pciutils headers.
#include "pci.h"
#include <algorithm>
#include <array>
#include <iterator>

namespace ldetect {
namespace {
constexpr char names[] =
''')
    offset = 0
    rows = []
    for ident, name in sorted(classes.items()):
        out.write(f'    "{name}\\0"\n')
        rows.append(f"    {{0x{ident:04x}, {offset}}},\n")
        offset += len(name) + 1
    offset_type = "uint16_t" if offset <= 65536 else "uint32_t"
    out.write(f";\nstruct pciClass {{ uint16_t id; {offset_type} offset; }};\n")
    out.write("constexpr pciClass classes[] = {\n" + "".join(rows))
    out.write('''};
}

const std::string& pci_class2text(uint16_t id) {
    static const auto labels = [] {
        std::array<std::string, std::size(classes)> result;
        for (size_t i = 0; i < result.size(); ++i)
            result[i] = names + classes[i].offset;
        return result;
    }();
    auto it = std::lower_bound(std::begin(classes), std::end(classes), id,
        [](auto cls, auto key) { return cls.id < key; });
    return labels[it != std::end(classes) && it->id == id ? it - classes : 0];
}
}
''')
