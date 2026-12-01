#include "common.h"
#include "dmi.h"
#include <forward_list>
#include <utility>

namespace ldetect {

dmi::dmi() = default;
dmi::~dmi() = default;

namespace {
std::string_view sysfsField(std::string_view field) {
    static constexpr std::pair<std::string_view, std::string_view> names[] = {
        {"System/Manufacturer", "sys_vendor"}, {"System/Product Name", "product_name"},
        {"System/Version", "product_version"}, {"BIOS/Vendor", "bios_vendor"},
        {"Base Board/Manufacturer", "board_vendor"}, {"Base Board/Product Name", "board_name"}
    };
    for (auto [label, file] : names)
        if (field == label) return file;
    return field;
}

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
        auto indent = line.find_first_not_of(" \t");
        if (indent == line.npos || line[indent] == '#') continue;
        auto colon = line.find(':', indent);
        if (colon == line.npos) continue;
        auto key = std::string_view(line).substr(indent, colon - indent);
        if (key.starts_with("=>") && key != "=> Module") continue;
        auto start = line.find_first_not_of(" \t", colon + 1);
        if (start == line.npos) continue;
        auto value = std::string_view(line).substr(start);
        if (value.ends_with('\r')) value.remove_suffix(1);
        if (key == "=> Module") {
            if (indent && !first.file.empty() && !second.file.empty())
                rules.push_back({first, second, std::string(value)});
        } else {
            auto &condition = indent ? second : first;
            condition.file = sysfsField(key);
            condition.pattern = value;
            if (!indent) second = {};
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
        // Rules and literal field names outlive the cache. References to the
        // values stay valid while another field is inserted for the same rule.
        std::forward_list<std::pair<std::string_view, std::string>> fields;
        auto readField = [&](std::string_view file) -> const std::string & {
            for (const auto &[name, value] : fields)
                if (name == file) return value;
            return fields.emplace_front(file, readLine(std::string(path).append(file))).second;
        };
        for (const auto &r : rules) {
            const auto &first = readField(r.first.file);
            if (!r.first.matches(first)) continue;
            const auto &second = readField(r.second.file);
            if (r.second.matches(second)) _entries.emplace_back(r.module, first + "|" + second);
        }
        auto modules = resolver.lookup(readLine(path + "modalias"));
        if (modules.empty()) continue;
        auto name = readField("sys_vendor");
        const auto &product = readField("product_name");
        if (!product.empty()) {
            if (!name.empty()) name += '|';
            name += product;
        }
        _entries.emplace_back(modules.front(), name);
    }
}
}
