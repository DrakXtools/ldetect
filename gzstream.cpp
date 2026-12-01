#ifndef LDETECT_NO_ZLIB
#include "gzstream.h"

namespace ldetect {

std::streambuf::int_type igzstream::buffer::underflow() {
    if (!file) return traits_type::eof();
    int count = gzread(file, bytes, sizeof(bytes));
    if (count <= 0) return traits_type::eof();
    setg(bytes, bytes, bytes + count);
    return traits_type::to_int_type(*gptr());
}

}
#endif
