#include "common.h"
#include "dmi.h"

namespace ldetect {

dmi::dmi() = default;
dmi::~dmi() = default;

namespace {
struct attribute {
    std::string file, pattern;
    bool matches(const std::string &value) const {
        if (value.empty() || file.empty()) return false;
        std::string_view prefix(pattern);
        if (prefix.ends_with(".*")) {
            prefix.remove_suffix(2);
            return value.starts_with(prefix);
        }
        return value == pattern;
    }
};
struct rule {
    attribute first, second;
    std::string module;
};

std::vector<rule> readRules() {
    std::vector<rule> rules;
    auto stream = fh_open("dmitable");
    attribute first, second;
    std::string line;
    while (std::getline(*stream, line)) {
        if (line.empty() || line.front() == '#') continue;
        auto colon = line.find(':');
        if (colon == line.npos) continue;
        auto start = line.find_first_not_of(" \t", colon + 1);
        if (start == line.npos) continue;
        auto key = std::string_view(line).substr(0, colon);
        auto value = line.substr(start);
        if (value.ends_with('\r')) value.pop_back();
        if (key == "  => Module") {
            if (!first.file.empty() && !second.file.empty()) rules.push_back({first, second, value});
        } else if (key.starts_with("  ")) {
            second = {std::string(key.substr(2)), value};
        } else {
            first = {std::string(key), value};
            second = {};
        }
    }
    return rules;
}
}

void dmi::probe() {
    _entries.clear();
    auto root = sysPath("/class/dmi/");
    directory dir(opendir(root.c_str()));
    if (!dir) return;
    auto rules = readRules();
    moduleResolver resolver;
    while (const auto *item = readdir(dir.get())) {
        if (item->d_name[0] == '.') continue;
        auto path = root + item->d_name + "/";
        for (const auto &r : rules) {
            auto first = readLine(path + r.first.file);
            if (!r.first.matches(first)) continue;
            auto second = readLine(path + r.second.file);
            if (r.second.matches(second)) _entries.emplace_back(r.module, first + "|" + second);
        }
        auto modules = resolver.lookup(readLine(path + "modalias"));
        if (modules.empty()) continue;
        auto name = readLine(path + "sys_vendor");
        auto product = readLine(path + "product_name");
        if (!product.empty()) {
            if (!name.empty()) name += '|';
            name += product;
        }
        _entries.emplace_back(modules.front(), name);
    }
}
}
