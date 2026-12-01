/*****************************************************************************/

/*
 *      names.h  --  USB name database manipulation routines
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

#ifndef LDETECT_USBNAMES_H
#define LDETECT_USBNAMES_H

#include "libldetect.h"
#include <map>

#pragma GCC visibility push(default)
namespace ldetect {
class usbEntry;

class usbNames {
public:
    explicit usbNames(std::string &&path) EXPORTED;
    ~usbNames() EXPORTED;
    const std::string &getVendor(uint16_t id) EXPORTED;
    const std::string &getProduct(uint16_t vendor, uint16_t product) EXPORTED;
private:
    friend class usb;
    usbNames() = default;
    void select(const std::vector<usbEntry> &devices, const char *path);
    void load(const std::string &path, bool selectedOnly);
    std::map<uint16_t, std::string> _vendors;
    std::map<std::pair<uint16_t, uint16_t>, std::string> _products;
};
}
#pragma GCC visibility pop
#endif
