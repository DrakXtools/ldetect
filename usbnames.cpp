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

#if (defined(__i386__) || defined(__x86_64__)) && (defined(__GNUC__) || defined(__clang__))
#define LDETECT_X86_AVX2_SCANNER
#include <bit>
#include <cstdlib>
#include <immintrin.h>
#if __has_include(<sys/platform/x86.h>)
#include <sys/platform/x86.h>
#endif
#endif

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

// Emit complete lines as views into this block and return the unfinished tail.
template<class Consumer>
static std::string_view portableLines(std::string_view data, const Consumer &consume) {
    for (auto end = data.find('\n'); end != data.npos; end = data.find('\n')) {
        consume(data.substr(0, end));
        data.remove_prefix(end + 1);
    }
    return data;
}

#ifdef LDETECT_X86_AVX2_SCANNER
static bool avx2Available() {
#ifdef CPU_FEATURE_ACTIVE
    // Reuse glibc's CPU/OS feature check without embedding another detector.
    return CPU_FEATURE_ACTIVE(AVX2);
#else
    return __builtin_cpu_supports("avx2");
#endif
}

template<class Consumer>
__attribute__((target("avx2")))
static std::string_view avx2Lines(std::string_view data, const Consumer &consume) {
    const auto newline = _mm256_set1_epi8('\n');
    std::size_t start = 0, offset = 0;
    for (; offset + 32 <= data.size(); offset += 32) {
        auto bytes = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(data.data() + offset));
        unsigned mask = _mm256_movemask_epi8(_mm256_cmpeq_epi8(bytes, newline));
        while (mask) {
            auto end = offset + std::countr_zero(mask);
            consume(data.substr(start, end - start));
            start = end + 1;
            mask &= mask - 1;
        }
    }
    for (; offset < data.size(); ++offset) {
        if (data[offset] == '\n') {
            consume(data.substr(start, offset - start));
            start = offset + 1;
        }
    }
    return data.substr(start);
}
#endif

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
    const auto consume = [&](std::string_view line) {
        if (partial.empty()) {
            parseLine(line);
        } else {
            partial.append(line);
            parseLine(partial);
            partial.clear();
        }
    };
    auto scan = portableLines<decltype(consume)>;
#ifdef LDETECT_X86_AVX2_SCANNER
    const char *disable = secure_getenv("LDETECT_DISABLE_AVX2");
    if (avx2Available() && !(disable && std::string_view(disable) == "1"))
        scan = avx2Lines<decltype(consume)>;
#endif
    while (file->read(block, sizeof(block)) || file->gcount()) {
        partial.append(scan({block, static_cast<std::size_t>(file->gcount())}, consume));
    }
    if (!partial.empty()) parseLine(partial);
}
}
