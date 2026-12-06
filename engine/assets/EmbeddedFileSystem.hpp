#pragma once

#include <cstring>

#include "FileSystem.hpp"

namespace ASCIIEngine {

struct EmbeddedFile {
    const char* path;
    const unsigned char* data;
    unsigned int size;
};

// Archivos incluidos dentro del ejecutable (generados por tools/embed.sh).
class EmbeddedFileSystem : public FileSystem {
public:
    EmbeddedFileSystem(const EmbeddedFile* files, unsigned int count)
        : files_(files), count_(count) {}

    bool read(const std::string& path, std::string& out) const override {
        for (unsigned int i = 0; i < count_; ++i) {
            if (path == files_[i].path) {
                out.assign(reinterpret_cast<const char*>(files_[i].data), files_[i].size);
                return true;
            }
        }

        return false;
    }

private:
    const EmbeddedFile* files_;
    unsigned int count_;
};

}
