#pragma once

#include <memory>
#include <string>
#include <vector>

namespace ASCIIEngine {

// Acceso a archivos del juego. Las rutas son relativas a assets/,
// por ejemplo "maps/arena.aemap". Cada plataforma decide de donde salen.
class FileSystem {
public:
    virtual ~FileSystem() = default;
    virtual bool read(const std::string& path, std::string& out) const = 0;
};

// Carpeta normal (PC, Termux, SD de la Wii, almacenamiento de Android).
class DirectoryFileSystem : public FileSystem {
public:
    explicit DirectoryFileSystem(std::string root) : root_(std::move(root)) {}
    bool read(const std::string& path, std::string& out) const override;

private:
    std::string root_;
};

// Prueba cada origen en orden: asi un archivo en la SD reemplaza
// al que viene empaquetado dentro del juego.
class OverlayFileSystem : public FileSystem {
public:
    void add(const FileSystem* fs) { layers_.push_back(fs); }
    bool read(const std::string& path, std::string& out) const override;

private:
    std::vector<const FileSystem*> layers_;
};

}
