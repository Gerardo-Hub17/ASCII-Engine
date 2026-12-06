#include "FileSystem.hpp"

#include <cstdio>

namespace ASCIIEngine {

bool DirectoryFileSystem::read(const std::string& path, std::string& out) const {
    std::string full = root_;

    if (!full.empty() && full.back() != '/')
        full += '/';

    full += path;

    std::FILE* f = std::fopen(full.c_str(), "rb");
    if (!f)
        return false;

    out.clear();
    char buffer[4096];
    size_t n;

    while ((n = std::fread(buffer, 1, sizeof(buffer), f)) > 0)
        out.append(buffer, n);

    bool ok = std::ferror(f) == 0;
    std::fclose(f);
    return ok;
}

bool OverlayFileSystem::read(const std::string& path, std::string& out) const {
    for (const FileSystem* fs : layers_)
        if (fs->read(path, out))
            return true;

    return false;
}

}
