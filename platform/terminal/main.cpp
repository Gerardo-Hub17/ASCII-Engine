// Version de terminal: sirve para probar en Termux o en PC sin compilar APK.
//   ascii_terminal [--assets DIR] [--shot imagen.ppm] [--cols N] [--rows N] [--sound 0|1]
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include "core/Engine.hpp"

using namespace ASCIIEngine;

namespace {

volatile std::sig_atomic_t quit = 0;

void onSignal(int) { quit = 1; }

void appendUtf8(std::string& out, uint32_t c) {
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

void present(const CellBuffer& cells, const FontLibrary& fonts, std::string& out) {
    out = "\x1b[H";
    char escape[64];

    for (int y = 0; y < cells.rows; ++y) {
        uint32_t lastFg = 0xFFFFFFFF, lastBg = 0xFFFFFFFF;

        for (int x = 0; x < cells.cols; ++x) {
            const Cell& c = cells.cells[y * cells.cols + x];
            uint32_t fg = (c.fg.r << 16) | (c.fg.g << 8) | c.fg.b;
            uint32_t bg = (c.bg.r << 16) | (c.bg.g << 8) | c.bg.b;

            if (fg != lastFg) {
                std::snprintf(escape, sizeof(escape), "\x1b[38;2;%d;%d;%dm", c.fg.r, c.fg.g, c.fg.b);
                out += escape;
                lastFg = fg;
            }

            if (bg != lastBg) {
                std::snprintf(escape, sizeof(escape), "\x1b[48;2;%d;%d;%dm", c.bg.r, c.bg.g, c.bg.b);
                out += escape;
                lastBg = bg;
            }

            appendUtf8(out, fonts.glyph(c.glyph).codepoint);
        }

        out += "\x1b[0m";

        if (y + 1 < cells.rows)
            out += "\r\n";
    }

    size_t done = 0;

    while (done < out.size()) {
        ssize_t n = write(STDOUT_FILENO, out.data() + done, out.size() - done);

        if (n <= 0)
            break;

        done += static_cast<size_t>(n);
    }
}

// Sonido: la terminal no tiene audio propio, asi que se manda el PCM a un
// reproductor externo (paplay, aplay, sox o ffplay) por una tuberia. Un hilo
// aparte llena la tuberia; como escribir bloquea, el propio reproductor marca el ritmo.
class AudioPipe {
public:
    ~AudioPipe() { stop(); }

    bool start(Audio& audio, int rate, std::string& player) {
        char command[256];
        const char* options[4][2] = {
            {"paplay", "paplay --raw --rate=%d --format=s16le --channels=2 --latency-msec=80 2>/dev/null"},
            {"aplay", "aplay -q -t raw -f S16_LE -c 2 -r %d 2>/dev/null"},
            {"play", "play -q -t raw -r %d -e signed -b 16 -c 2 - 2>/dev/null"},
            {"ffplay", "ffplay -loglevel quiet -nodisp -f s16le -ar %d -ac 2 -i - 2>/dev/null"},
        };

        for (int i = 0; i < 4 && !pipe_; ++i) {
            std::snprintf(command, sizeof(command), "command -v %s >/dev/null 2>&1", options[i][0]);

            if (std::system(command) != 0)
                continue;

            std::snprintf(command, sizeof(command), options[i][1], rate);
            pipe_ = popen(command, "w");
            player = options[i][0];
        }

        if (!pipe_)
            return false;

        std::signal(SIGPIPE, SIG_IGN);
        running_ = true;
        thread_ = std::thread([this, &audio]() {
            int16_t block[1024 * 2];

            while (running_) {
                audio.render(block, 1024);

                if (std::fwrite(block, sizeof(int16_t) * 2, 1024, pipe_) != 1024)
                    break;

                std::fflush(pipe_);
            }
        });
        return true;
    }

    void stop() {
        running_ = false;

        // Primero termina el hilo (sale en cuanto acaba el bloque actual) y luego se cierra.
        if (thread_.joinable())
            thread_.join();

        if (pipe_) {
            pclose(pipe_);
            pipe_ = nullptr;
        }
    }

private:
    FILE* pipe_ = nullptr;
    std::atomic<bool> running_{false};
    std::thread thread_;
};

bool terminalSize(int& cols, int& rows) {
    winsize w{};

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) != 0 || w.ws_col == 0)
        return false;

    cols = w.ws_col;
    rows = w.ws_row;
    return true;
}

}

int main(int argc, char** argv) {
    std::string assets = "assets";
    std::string shot;
    EngineConfig config;
    int cols = 0, rows = 0;
    bool sound = true;

    for (int i = 1; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--assets")) assets = argv[i + 1];
        else if (!std::strcmp(argv[i], "--shot")) shot = argv[i + 1];
        else if (!std::strcmp(argv[i], "--cols")) cols = std::atoi(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--rows")) rows = std::atoi(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--map")) config.map = argv[i + 1];
        else if (!std::strcmp(argv[i], "--tutorial")) config.tutorial = std::atoi(argv[i + 1]) != 0;
        else if (!std::strcmp(argv[i], "--sound")) sound = std::atoi(argv[i + 1]) != 0;
    }

    DirectoryFileSystem files(assets);
    config.cols = cols > 0 ? cols : (shot.empty() ? 80 : 128);
    config.rows = rows > 0 ? rows : (shot.empty() ? 30 : 48);

    if (shot.empty()) {
        int c, r;

        if (terminalSize(c, r)) {
            if (cols <= 0) config.cols = c;
            if (rows <= 0) config.rows = r;
        }
    }

    // En terminal cada celda mide aproximadamente 1:2.
    config.aspect = shot.empty() ? config.cols / (config.rows * 2.0f)
                                 : (config.cols * 8.0f) / (config.rows * 12.0f);
    config.samples = 2;
    config.sampleRate = (sound && shot.empty()) ? 22050 : 0;

    Engine engine;
    std::string error;

    if (!engine.init(files, config, error)) {
        std::fprintf(stderr, "Error: %s\n(ejecuta desde la raiz del repo o usa --assets)\n",
                     error.c_str());
        return 1;
    }

    if (!shot.empty()) {
        InputState idle;

        for (int i = 0; i < 75; ++i)
            engine.update(idle, 1.0f / 60.0f);

        const CellBuffer& cells = engine.render();
        int w, h;
        std::vector<uint8_t> image = cells.toRGB(engine.fonts(), w, h);
        std::FILE* f = std::fopen(shot.c_str(), "wb");

        if (!f)
            return 1;

        std::fprintf(f, "P6\n%d %d\n255\n", w, h);
        std::fwrite(image.data(), 1, image.size(), f);
        std::fclose(f);
        return 0;
    }

    AudioPipe audioPipe;
    std::string player;

    if (config.sampleRate > 0 && !audioPipe.start(engine.audio, config.sampleRate, player))
        std::fprintf(stderr,
                     "Sin sonido: no encontre paplay, aplay, play (sox) ni ffplay.\n"
                     "En Termux: pkg install pulseaudio (y ejecuta: pulseaudio --start)\n"
                     "o pkg install sox. Para silenciar este aviso: --sound 0\n");

    termios original{};

    if (tcgetattr(STDIN_FILENO, &original) != 0) {
        std::fprintf(stderr, "Se necesita una terminal interactiva.\n");
        return 1;
    }

    termios raw = original;
    raw.c_lflag &= ~(ICANON | ECHO);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    std::fputs("\x1b[?1049h\x1b[?25l\x1b[2J", stdout);
    std::fflush(stdout);

    // La terminal no avisa cuando se suelta una tecla: cada pulsacion
    // se considera mantenida durante un instante.
    float held[256] = {};
    std::string buffer;
    auto last = std::chrono::steady_clock::now();

    while (!quit) {
        char keys[64];
        ssize_t n = read(STDIN_FILENO, keys, sizeof(keys));

        for (ssize_t i = 0; i < n; ++i) {
            unsigned char k = static_cast<unsigned char>(keys[i]);

            // Flechas: ESC [ A/B/C/D
            if (k == 27 && i + 2 < n && keys[i + 1] == '[') {
                const char arrow = keys[i + 2];
                if (arrow == 'A') k = 'i';
                else if (arrow == 'B') k = 'k';
                else if (arrow == 'C') k = 'l';
                else if (arrow == 'D') k = 'j';
                i += 2;
            }

            if (k >= 'A' && k <= 'Z')
                k = static_cast<unsigned char>(k + 32);

            if (k == 'x')
                quit = 1;

            bool tap = k == ' ' || k == 'e' || k == 'q' || k == 'c' || k == 'r' || k == 'p';
            held[k] = tap ? 0.06f : 0.18f;
        }

        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;

        auto down = [&](char k) { return held[static_cast<unsigned char>(k)] > 0; };

        InputState in;
        in.moveY = (down('w') ? 1.0f : 0.0f) - (down('s') ? 1.0f : 0.0f);
        in.moveX = (down('d') ? 1.0f : 0.0f) - (down('a') ? 1.0f : 0.0f);
        in.turn = ((down('l') ? 1.0f : 0.0f) - (down('j') ? 1.0f : 0.0f)) * 2.6f * dt;
        in.lookUp = ((down('i') ? 1.0f : 0.0f) - (down('k') ? 1.0f : 0.0f)) * 1.8f * dt;
        in.jump = down(' ');
        in.fire = down('f') || down('\n');
        in.dash = down('e');
        in.slide = down('c');
        in.swap = down('q');
        in.reload = down('r');
        in.skip = down('p');

        for (float& h : held)
            h -= dt;

        engine.update(in, dt);

        int c, r;

        if (cols <= 0 && rows <= 0 && terminalSize(c, r) &&
            (c != config.cols || r != config.rows)) {
            config.cols = c;
            config.rows = r;
            engine.resize(c, r, c / (r * 2.0f));
            std::fputs("\x1b[2J", stdout);
            std::fflush(stdout);
        }

        present(engine.render(), engine.fonts(), buffer);
        std::this_thread::sleep_until(now + std::chrono::milliseconds(33));
    }

    tcsetattr(STDIN_FILENO, TCSANOW, &original);
    std::fputs("\x1b[0m\x1b[?25h\x1b[?1049l", stdout);
    return 0;
}
