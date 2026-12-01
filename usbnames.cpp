/*****************************************************************************/
/*
 *      names.c  --  USB name database manipulation routines
 *
 *      Copyright (C) 1999, 2000  Thomas Sailer (sailer@ife.ee.ethz.ch)
 *
 *      This program is free software; you can redistribute it and/or modify
 *      it under the terms of the GNU General Public License as published by
 *      the Free Software Foundation; either version 2 of the License, or
 *      (at your option) any later version.
 *
 *      This program is distributed in the hope that it will be useful,
 *      but WITHOUT ANY WARRANTY; without even the implied warranty of
 *      MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *      GNU General Public License for more details.
 *
 *
 */

/*****************************************************************************/

#include "usb.h"
#include "common.h"

namespace ldetect {

static const std::string empty;

const std::string &usbNames::getVendor(uint16_t id) {
    auto it = _vendors.find(id);
    return it == _vendors.end() ? empty : it->second;
}

const std::string &usbNames::getProduct(uint16_t vendor, uint16_t product) {
    auto it = _products.find({vendor, product});
    return it == _products.end() ? empty : it->second;
}

usbNames::usbNames(std::string &&path) { load(path, false); }
usbNames::~usbNames() = default;

void usbNames::select(const std::vector<usbEntry> &devices, const char *path) {
    _vendors.clear();
    _products.clear();
    for (const auto &device : devices) {
        _vendors.try_emplace(device.vendor);
        _products.try_emplace({device.vendor, device.device});
    }
    if (!devices.empty()) load(path, true);
}

void usbNames::load(const std::string &path, bool selectedOnly) {
    auto file = i_open(path);
    uint16_t vendor = 0;
    bool haveVendor = false;
    auto parseLine = [&](std::string_view line) {
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.empty() || line.front() == '#') return;
        const bool product = line.front() == '\t';
        if (product) {
            if (!haveVendor) return;
            line.remove_prefix(1);
        } else {
            haveVendor = false;
        }

        if (line.size() < 6 || (line[4] != ' ' && line[4] != '\t')) return;
        uint16_t id;
        auto [end, error] = std::from_chars(line.data(), line.data() + 4, id, 16);
        if (error != std::errc{} || end != line.data() + 4) return;
        auto first = line.find_first_not_of(" \t", 4);
        if (first == line.npos) return;
        auto name = line.substr(first);
        if (product) {
            const auto key = std::pair(vendor, id);
            if (!selectedOnly || _products.contains(key)) _products[key] = name;
        } else {
            vendor = id;
            haveVendor = !selectedOnly || _vendors.contains(id);
            if (haveVendor) _vendors[id] = name;
        }
    };

    // Parse views into the input block. Only lines crossing a block boundary
    // need a temporary string. Preserve the last line even without a newline.
    char block[8192];
    std::string partial;
    while (file->read(block, sizeof(block)) || file->gcount()) {
        std::string_view data(block, file->gcount());
        for (auto newline = data.find('\n'); newline != data.npos; newline = data.find('\n')) {
            auto line = data.substr(0, newline);
            if (partial.empty()) {
                parseLine(line);
            } else {
                partial.append(line);
                parseLine(partial);
                partial.clear();
            }
            data.remove_prefix(newline + 1);
        }
        partial.append(data);
    }
    if (!partial.empty()) parseLine(partial);
}
}
