#!/usr/bin/perl
use strict;
use warnings;

# The bottom two bits distinguish a class from its subclass 00 or protocol 00.
my (%names, $class, $subclass);
while (<>) {
    chomp;
    s/\r$//;
    if (/^C\s+([0-9a-fA-F]{2})\s+(.+)/) {
        $class = hex($1) << 16;
        $names{$class << 2} //= $2;
        undef $subclass;
    } elsif (defined $class && /^\t([0-9a-fA-F]{2})\s+(.+)/) {
        $subclass = $class | (hex($1) << 8);
        $names{($subclass << 2) | 1} //= $2;
    } elsif (defined $subclass && /^\t\t([0-9a-fA-F]{2})\s+(.+)/) {
        $names{(($subclass | hex($1)) << 2) | 2} //= $2;
    } elsif (/^\S/ && !/^#/) {
        undef $class;
        undef $subclass;
    }
}
die "No USB classes found\n" unless keys %names;

print <<'CPP';
// Generated from usb.ids.
#include "usb.h"
#include <algorithm>
#include <iterator>
namespace ldetect {
namespace {
constexpr char names[] =
CPP
my (%offset, $size);
$size = 0;
my @keys = sort { $a <=> $b } keys %names;
for my $key (@keys) {
    my $name = $names{$key};
    next if exists $offset{$name};
    $offset{$name} = $size;
    $size += length($name) + 1;
    $name =~ s/([\\"])/\\$1/g;
    print qq{    "$name\\0"\n};
}
print ";\nstruct usbClass { uint32_t key, offset; };\nconstexpr usbClass classes[] = {\n";
for my $key (@keys) {
    printf "    {0x%x, %d},\n", $key, $offset{$names{$key}};
}
print <<'CPP';
};
const char *lookup(uint32_t key) {
    auto it = std::lower_bound(std::begin(classes), std::end(classes), key,
        [](auto cls, auto value) { return cls.key < value; });
    return it != std::end(classes) && it->key == key ? names + it->offset : "";
}
}

usb_class_text usb_class2text(uint32_t id) {
    id &= 0xffffff;
    if ((id >> 16) == 0xff) return {};
    return {lookup((id & 0xff0000) << 2),
            lookup(((id & 0xffff00) << 2) | 1),
            lookup((id << 2) | 2)};
}
}
CPP
