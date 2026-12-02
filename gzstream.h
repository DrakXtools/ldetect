#ifndef GZSTREAM_H
#define GZSTREAM_H

#include <istream>
#include <zlib.h>

namespace ldetect {

class igzstream final : public std::istream {
    class buffer final : public std::streambuf {
    public:
        explicit buffer(const char *path) : file(gzopen(path, "rbe")) {}
        buffer(const buffer &) = delete;
        buffer &operator=(const buffer &) = delete;
        ~buffer() override { if (file) gzclose(file); }
        bool isOpen() const { return file != nullptr; }
    private:
        int_type underflow() override;
        gzFile file;
        char bytes[4096];
    };
    buffer data;
public:
    explicit igzstream(const char *path) : std::istream(nullptr), data(path) {
        rdbuf(&data);
        if (!data.isOpen()) setstate(badbit);
    }
};

}
#endif
