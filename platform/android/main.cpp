// Android: NativeActivity + OpenGL ES 2.0, sin codigo Java.
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <android/asset_manager.h>
#include <android/log.h>
#include <aaudio/AAudio.h>
#include <android/window.h>
#include <android_native_app_glue.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "Game.hpp"
#include "core/Engine.hpp"
#include "core/Settings.hpp"

using namespace ASCIIEngine;

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "ASCIIEngine", __VA_ARGS__)

namespace {

class AssetFileSystem : public FileSystem {
public:
    explicit AssetFileSystem(AAssetManager* m) : manager_(m) {}

    bool read(const std::string& path, std::string& out) const override {
        AAsset* asset = AAssetManager_open(manager_, path.c_str(), AASSET_MODE_STREAMING);

        if (!asset)
            return false;

        out.clear();
        char buffer[4096];
        int n;

        while ((n = AAsset_read(asset, buffer, sizeof(buffer))) > 0)
            out.append(buffer, static_cast<size_t>(n));

        AAsset_close(asset);
        return n == 0;
    }

private:
    AAssetManager* manager_;
};

struct Button {
    const char* label;
    float x, y;       // centro, fraccion de la pantalla
    float radius;     // fraccion del alto
    bool InputState::*action;
    Pixel color;
    ActionId id;      // para resaltarlo cuando el tutorial lo explica
};

const Button BUTTONS[] = {
    {"FUEGO",   0.88f, 0.66f, 0.13f, &InputState::fire,   {255, 80, 60},   ActionId::Fire},
    {"SALTO",   0.76f, 0.84f, 0.11f, &InputState::jump,   {90, 255, 130},  ActionId::Jump},
    {"DASH",    0.64f, 0.88f, 0.10f, &InputState::dash,   {70, 220, 255},  ActionId::Dash},
    {"BAJA",    0.93f, 0.43f, 0.09f, &InputState::slide,  {200, 140, 255}, ActionId::Slide},
    {"ARMA",    0.91f, 0.19f, 0.09f, &InputState::swap,   {255, 210, 80},  ActionId::Swap},
    {"RECARGA", 0.70f, 0.60f, 0.09f, &InputState::reload, {120, 210, 255}, ActionId::Reload},
    {"OMITIR",  0.50f, 0.90f, 0.07f, &InputState::skip,   {170, 150, 150}, ActionId::None},
};
constexpr int BUTTON_COUNT = sizeof(BUTTONS) / sizeof(BUTTONS[0]);

// Ajustes de imagen, arriba a la derecha: detalle -/+ y caracteres <-> graficos.
struct MenuButton {
    float x, y, radius;
};

const MenuButton MENU[] = {
    {0.64f, 0.055f, 0.050f},   // DET -
    {0.75f, 0.055f, 0.050f},   // DET +
    {0.87f, 0.055f, 0.058f},   // VISTA
};
constexpr int MENU_COUNT = sizeof(MENU) / sizeof(MENU[0]);

enum class Role { None, Move, Look, Button, Menu };

struct Touch {
    Role role = Role::None;
    int button = -1;
    float startX = 0, startY = 0, x = 0, y = 0;
};

struct Vertex {
    float x, y, u, v;
    uint8_t fg[4];
    uint8_t bg[4];
};

const int AUDIO_RATE = 48000;

struct App {
    android_app* android = nullptr;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    int width = 0, height = 0;
    bool focused = false;

    GLuint program = 0, texture = 0, buffer = 0;
    GLint sizeLocation = -1;

    // Modo graficos: la imagen del mundo es una textura RGB a pantalla completa.
    GLuint imageProgram = 0, imageTexture = 0;
    int imageWidth = 0, imageHeight = 0;
    std::string settingsPath;
    std::vector<Vertex> vertices;

    Engine engine;
    bool engineReady = false;
    AAudioStream* audioStream = nullptr;

    Touch touches[10];
    float turn = 0, lookUp = 0;
    float clock = 0;
    bool latched[BUTTON_COUNT] = {};   // toques mas cortos que un cuadro
};

GLuint compile(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);

    if (!ok) {
        char log[512];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        LOGE("shader: %s", log);
    }

    return shader;
}

void createResources(App& app) {
    const char* vs =
        "attribute vec2 aPos; attribute vec2 aUv;\n"
        "attribute vec4 aFg; attribute vec4 aBg;\n"
        "uniform vec2 uSize;\n"
        "varying vec2 vUv; varying vec3 vFg; varying vec4 vBg;\n"
        "void main() {\n"
        "  vUv = aUv; vFg = aFg.rgb; vBg = aBg;\n"
        "  gl_Position = vec4(aPos.x / uSize.x * 2.0 - 1.0,\n"
        "                     1.0 - aPos.y / uSize.y * 2.0, 0.0, 1.0);\n"
        "}\n";
    const char* fs =
        "precision mediump float;\n"
        "uniform sampler2D uAtlas;\n"
        "varying vec2 vUv; varying vec3 vFg; varying vec4 vBg;\n"
        "void main() {\n"
        "  float a = texture2D(uAtlas, vUv).a;\n"
        "  float outA = a + (1.0 - a) * vBg.a;\n"        // fondo opaco: igual que antes
        "  vec3 color = (vFg * a + vBg.rgb * vBg.a * (1.0 - a)) / max(outA, 0.001);\n"
        "  gl_FragColor = vec4(color, outA);\n"
        "}\n";

    app.program = glCreateProgram();
    glAttachShader(app.program, compile(GL_VERTEX_SHADER, vs));
    glAttachShader(app.program, compile(GL_FRAGMENT_SHADER, fs));
    glBindAttribLocation(app.program, 0, "aPos");
    glBindAttribLocation(app.program, 1, "aUv");
    glBindAttribLocation(app.program, 2, "aFg");
    glBindAttribLocation(app.program, 3, "aBg");
    glLinkProgram(app.program);
    app.sizeLocation = glGetUniformLocation(app.program, "uSize");

    const FontLibrary& fonts = app.engine.fonts();
    std::vector<uint8_t> atlas = fonts.buildAtlas();

    glGenTextures(1, &app.texture);
    glBindTexture(GL_TEXTURE_2D, app.texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, fonts.atlasWidth(), fonts.atlasHeight(), 0,
                 GL_ALPHA, GL_UNSIGNED_BYTE, atlas.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenBuffers(1, &app.buffer);

    // Programa de la imagen (modo graficos): un rectangulo con la textura.
    const char* ivs =
        "attribute vec2 aPos; attribute vec2 aUv;\n"
        "varying vec2 vUv;\n"
        "void main() { vUv = aUv; gl_Position = vec4(aPos, 0.0, 1.0); }\n";
    const char* ifs =
        "precision mediump float;\n"
        "uniform sampler2D uImage;\n"
        "varying vec2 vUv;\n"
        "void main() { gl_FragColor = vec4(texture2D(uImage, vUv).rgb, 1.0); }\n";
    app.imageProgram = glCreateProgram();
    glAttachShader(app.imageProgram, compile(GL_VERTEX_SHADER, ivs));
    glAttachShader(app.imageProgram, compile(GL_FRAGMENT_SHADER, ifs));
    glBindAttribLocation(app.imageProgram, 0, "aPos");
    glBindAttribLocation(app.imageProgram, 1, "aUv");
    glLinkProgram(app.imageProgram);

    glGenTextures(1, &app.imageTexture);
    glBindTexture(GL_TEXTURE_2D, app.imageTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    app.imageWidth = app.imageHeight = 0;
    glBindTexture(GL_TEXTURE_2D, app.texture);
}

void resizeEngine(App& app) {
    // 40 filas; las columnas siguen la forma de la pantalla.
    float aspect = static_cast<float>(app.width) / std::max(1, app.height);
    int rows = 40;
    int cols = static_cast<int>(rows * GLYPH_H * aspect / GLYPH_W + 0.5f);
    app.engine.resize(cols, rows, aspect);
}

bool initDisplay(App& app) {
    app.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(app.display, nullptr, nullptr);

    const EGLint attributes[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
        EGL_NONE
    };
    EGLConfig config;
    EGLint count = 0;

    if (!eglChooseConfig(app.display, attributes, &config, 1, &count) || count < 1)
        return false;

    EGLint format = 0;
    eglGetConfigAttrib(app.display, config, EGL_NATIVE_VISUAL_ID, &format);
    ANativeWindow_setBuffersGeometry(app.android->window, 0, 0, format);

    const EGLint contextAttributes[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    app.surface = eglCreateWindowSurface(app.display, config, app.android->window, nullptr);
    app.context = eglCreateContext(app.display, config, EGL_NO_CONTEXT, contextAttributes);

    if (!eglMakeCurrent(app.display, app.surface, app.surface, app.context))
        return false;

    app.width = app.height = 0;

    if (app.engineReady)
        createResources(app);

    return true;
}

void closeDisplay(App& app) {
    if (app.display != EGL_NO_DISPLAY) {
        eglMakeCurrent(app.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);

        if (app.context != EGL_NO_CONTEXT)
            eglDestroyContext(app.display, app.context);

        if (app.surface != EGL_NO_SURFACE)
            eglDestroySurface(app.display, app.surface);

        eglTerminate(app.display);
    }

    // Los objetos GL mueren con el contexto.
    app.display = EGL_NO_DISPLAY;
    app.surface = EGL_NO_SURFACE;
    app.context = EGL_NO_CONTEXT;
    app.program = app.texture = app.buffer = 0;
    app.imageProgram = app.imageTexture = 0;
    app.imageWidth = app.imageHeight = 0;
}

void drawControls(App& app, CellBuffer& cells) {
    const FontLibrary& fonts = app.engine.fonts();
    const float aspect = static_cast<float>(app.width) / std::max(1, app.height);

    const Game& game = app.engine.game();
    const ActionId highlight = game.tutorialHighlight();
    const float pulse = 0.5f + 0.5f * std::sin(app.clock * 8.0f);

    for (int i = 0; i < BUTTON_COUNT; ++i) {
        const Button& b = BUTTONS[i];

        // "Omitir" solo existe mientras dura el tutorial.
        if (b.action == &InputState::skip && !game.tutorialActive())
            continue;

        int cx = static_cast<int>(b.x * cells.cols);
        int cy = static_cast<int>(b.y * cells.rows);
        const bool lit = highlight != ActionId::None && b.id == highlight;
        Pixel color = b.color;

        if (lit) {
            color = {static_cast<uint8_t>(b.color.r + (255 - b.color.r) * pulse),
                     static_cast<uint8_t>(b.color.g + (255 - b.color.g) * pulse),
                     static_cast<uint8_t>(b.color.b + (255 - b.color.b) * pulse)};

            // Segundo aro mas grande que late para llamar la atencion.
            for (int a = 0; a < 28; ++a) {
                float t = a * 6.2831853f / 28.0f;
                float r = b.radius * (1.25f + 0.15f * pulse);
                cells.put(cx + static_cast<int>(std::lround(std::cos(t) * r * cells.cols / aspect)),
                          cy + static_cast<int>(std::lround(std::sin(t) * r * cells.rows)),
                          fonts.textGlyph(0, '*'), color);
            }
        }

        for (int a = 0; a < 20; ++a) {
            float t = a * 6.2831853f / 20.0f;
            int x = cx + static_cast<int>(std::lround(std::cos(t) * b.radius * cells.cols / aspect));
            int y = cy + static_cast<int>(std::lround(std::sin(t) * b.radius * cells.rows));
            cells.put(x, y, fonts.textGlyph(0, 'o'), color);
        }

        std::string label = b.label;
        cells.print(fonts, 0, cx - static_cast<int>(label.size()) / 2, cy, label, color);
    }

    // Botones de ajustes (arriba a la derecha).
    {
        const bool gfx = app.engine.graphics();
        const std::string labels[MENU_COUNT] = {"DET -", "DET +", gfx ? "LETRAS" : "GRAFICOS"};
        const bool disabled[MENU_COUNT] = {app.engine.detail() <= 0,
                                           app.engine.detail() >= app.engine.detailCount() - 1,
                                           false};

        for (int i = 0; i < MENU_COUNT; ++i) {
            const MenuButton& m = MENU[i];
            const Pixel color = disabled[i] ? Pixel{90, 90, 100} : Pixel{235, 235, 245};
            const int cx = static_cast<int>(m.x * cells.cols);
            const int cy = static_cast<int>(m.y * cells.rows);

            for (int a = 0; a < 16; ++a) {
                float t = a * 6.2831853f / 16.0f;
                cells.put(cx + static_cast<int>(std::lround(std::cos(t) * m.radius * cells.cols / aspect)),
                          cy + static_cast<int>(std::lround(std::sin(t) * m.radius * cells.rows)),
                          fonts.textGlyph(0, 'o'), color);
            }

            cells.print(fonts, 0, cx - static_cast<int>(labels[i].size()) / 2, cy, labels[i], color);
        }
    }

    for (const Touch& t : app.touches) {
        if (t.role != Role::Move)
            continue;

        cells.put(static_cast<int>(t.startX / app.width * cells.cols),
                  static_cast<int>(t.startY / app.height * cells.rows),
                  fonts.textGlyph(0, '+'), {255, 255, 255});
        cells.put(static_cast<int>(t.x / app.width * cells.cols),
                  static_cast<int>(t.y / app.height * cells.rows),
                  fonts.textGlyph(0, '@'), {255, 255, 255});
    }
}

InputState readInput(App& app) {
    InputState in;
    float stick = std::max(1.0f, app.height * 0.13f);

    for (const Touch& t : app.touches) {
        if (t.role == Role::Move) {
            float x = (t.x - t.startX) / stick;
            float y = (t.startY - t.y) / stick;
            float length = std::sqrt(x * x + y * y);

            if (length > 1.0f) {
                x /= length;
                y /= length;
            }

            in.moveX = x;
            in.moveY = y;
        } else if (t.role == Role::Button) {
            in.*(BUTTONS[t.button].action) = true;
        }
    }

    for (int i = 0; i < BUTTON_COUNT; ++i) {
        if (app.latched[i])
            in.*(BUTTONS[i].action) = true;

        app.latched[i] = false;
    }

    in.turn = app.turn;
    in.lookUp = app.lookUp;
    app.turn = app.lookUp = 0;
    return in;
}

void touchDown(App& app, Touch& t, float x, float y) {
    t = Touch{};
    t.startX = t.x = x;
    t.startY = t.y = y;

    // Ajustes de imagen: se aplican al tocar, una sola vez.
    for (int i = 0; i < MENU_COUNT; ++i) {
        float dx = x - MENU[i].x * app.width;
        float dy = y - MENU[i].y * app.height;
        float r = MENU[i].radius * app.height * 1.2f;

        if (dx * dx + dy * dy <= r * r) {
            t.role = Role::Menu;

            if (app.engineReady) {
                if (i == 0) app.engine.setDetail(app.engine.detail() - 1);
                else if (i == 1) app.engine.setDetail(app.engine.detail() + 1);
                else app.engine.setMode(app.engine.graphics() ? RenderMode::Characters
                                                              : RenderMode::Graphics);
            }

            return;
        }
    }

    for (int i = 0; i < BUTTON_COUNT; ++i) {
        float dx = x - BUTTONS[i].x * app.width;
        float dy = y - BUTTONS[i].y * app.height;
        float r = BUTTONS[i].radius * app.height * 1.15f;

        if (dx * dx + dy * dy <= r * r) {
            t.role = Role::Button;
            t.button = i;
            app.latched[i] = true;
            return;
        }
    }

    t.role = x < app.width * 0.45f ? Role::Move : Role::Look;
}

int32_t onInput(android_app* android, AInputEvent* event) {
    App& app = *static_cast<App*>(android->userData);

    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION || app.width == 0)
        return 0;

    int32_t action = AMotionEvent_getAction(event);
    int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
    size_t index = static_cast<size_t>((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                                       AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);

    auto slot = [&](size_t i) -> Touch* {
        int32_t id = AMotionEvent_getPointerId(event, i);
        return id >= 0 && id < 10 ? &app.touches[id] : nullptr;
    };

    if (masked == AMOTION_EVENT_ACTION_DOWN || masked == AMOTION_EVENT_ACTION_POINTER_DOWN) {
        if (Touch* t = slot(index))
            touchDown(app, *t, AMotionEvent_getX(event, index), AMotionEvent_getY(event, index));
    } else if (masked == AMOTION_EVENT_ACTION_UP || masked == AMOTION_EVENT_ACTION_POINTER_UP) {
        if (Touch* t = slot(index))
            *t = Touch{};
    } else if (masked == AMOTION_EVENT_ACTION_CANCEL) {
        for (Touch& t : app.touches)
            t = Touch{};
    } else if (masked == AMOTION_EVENT_ACTION_MOVE) {
        for (size_t i = 0; i < AMotionEvent_getPointerCount(event); ++i) {
            Touch* t = slot(i);

            if (!t || t->role == Role::None)
                continue;

            float x = AMotionEvent_getX(event, i);
            float y = AMotionEvent_getY(event, i);

            // Arrastrar sobre FUEGO tambien apunta.
            if (t->role == Role::Look ||
                (t->role == Role::Button && BUTTONS[t->button].action == &InputState::fire)) {
                app.turn += (x - t->x) / app.width * 3.8f;
                app.lookUp -= (y - t->y) / app.height * 2.2f;
            }

            t->x = x;
            t->y = y;
        }
    }

    return 1;
}

// ---- Sonido (AAudio) -----------------------------------------------------
// AAudio llama a este callback desde su propio hilo de baja latencia; el motor
// mezcla ahi mismo (Audio es seguro entre el hilo del juego y este hilo).
aaudio_data_callback_result_t audioCallback(AAudioStream*, void* user, void* data,
                                            int32_t frames) {
    static_cast<Audio*>(user)->render(static_cast<int16_t*>(data), frames);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void startAudio(App& app, int sampleRate) {
    if (app.audioStream || !app.engine.audio.ready())
        return;

    AAudioStreamBuilder* builder = nullptr;

    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK)
        return;

    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setSampleRate(builder, sampleRate);
    AAudioStreamBuilder_setDataCallback(builder, audioCallback, &app.engine.audio);

    AAudioStream* stream = nullptr;
    aaudio_result_t result = AAudioStreamBuilder_openStream(builder, &stream);
    AAudioStreamBuilder_delete(builder);

    if (result != AAUDIO_OK) {
        LOGE("AAudio no abrio: %s", AAudio_convertResultToText(result));
        return;
    }

    app.audioStream = stream;
    AAudioStream_requestStart(stream);
}

void pauseAudio(App& app) {
    if (app.audioStream)
        AAudioStream_requestPause(app.audioStream);
}

void resumeAudio(App& app) {
    if (app.audioStream)
        AAudioStream_requestStart(app.audioStream);
}

void stopAudio(App& app) {
    if (app.audioStream) {
        AAudioStream_requestStop(app.audioStream);
        AAudioStream_close(app.audioStream);
        app.audioStream = nullptr;
    }
}

void onCommand(android_app* android, int32_t command) {
    App& app = *static_cast<App*>(android->userData);

    switch (command) {
    case APP_CMD_INIT_WINDOW:
        if (android->window && !initDisplay(app))
            LOGE("no se pudo iniciar OpenGL ES");
        break;
    case APP_CMD_TERM_WINDOW:
        closeDisplay(app);
        break;
    case APP_CMD_GAINED_FOCUS:
        app.focused = true;
        resumeAudio(app);
        break;
    case APP_CMD_LOST_FOCUS:
        app.focused = false;
        pauseAudio(app);
        for (Touch& t : app.touches)
            t = Touch{};
        break;
    default:
        break;
    }
}

void drawFrame(App& app) {
    EGLint width = 0, height = 0;
    eglQuerySurface(app.display, app.surface, EGL_WIDTH, &width);
    eglQuerySurface(app.display, app.surface, EGL_HEIGHT, &height);

    if (width != app.width || height != app.height) {
        app.width = width;
        app.height = height;

        if (app.engineReady)
            resizeEngine(app);
    }

    glViewport(0, 0, width, height);

    if (!app.engineReady) {
        glClearColor(0.5f, 0.0f, 0.0f, 1.0f);   // rojo: revisa logcat
        glClear(GL_COLOR_BUFFER_BIT);
        eglSwapBuffers(app.display, app.surface);
        return;
    }

    app.engine.render();
    CellBuffer& cells = app.engine.cells();
    drawControls(app, cells);

    if (app.engine.settingsChanged() && !app.settingsPath.empty())
        saveSettings(app.settingsPath, app.engine);

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    auto offset = [](size_t n) { return reinterpret_cast<const void*>(n); };

    // --- Modo graficos: la imagen del mundo ocupa toda la pantalla ---
    const bool graphics = app.engine.graphics();

    if (graphics) {
        const Framebuffer& image = app.engine.image();
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, app.imageTexture);

        if (image.width != app.imageWidth || image.height != app.imageHeight) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, image.width, image.height, 0, GL_RGB,
                         GL_UNSIGNED_BYTE, image.pixels.data());
            app.imageWidth = image.width;
            app.imageHeight = image.height;
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, image.width, image.height, GL_RGB,
                            GL_UNSIGNED_BYTE, image.pixels.data());
        }

        // x, y (pantalla -1..1), u, v (la fila 0 de la imagen es la de arriba)
        static const float quad[16] = {-1, 1, 0, 0,   1, 1, 1, 0,   -1, -1, 0, 1,   1, -1, 1, 1};
        glUseProgram(app.imageProgram);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glDisableVertexAttribArray(2);
        glDisableVertexAttribArray(3);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), quad);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), quad + 2);
        glDisable(GL_BLEND);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glEnable(GL_BLEND);
        glBindTexture(GL_TEXTURE_2D, app.texture);
    }

    // --- Caracteres: el mundo (modo caracteres) o solo el HUD (modo graficos) ---
    const FontLibrary& fonts = app.engine.fonts();
    const float du = static_cast<float>(GLYPH_W) / fonts.atlasWidth();
    const float dv = static_cast<float>(GLYPH_H) / fonts.atlasHeight();

    app.vertices.clear();

    for (int y = 0; y < cells.rows; ++y) {
        for (int x = 0; x < cells.cols; ++x) {
            const Cell& c = cells.cells[y * cells.cols + x];

            if (graphics && c.glyph == 0 && c.bgAlpha == 0)
                continue;   // transparente: se ve la imagen

            float x0 = x * GLYPH_W, y0 = y * GLYPH_H;
            float x1 = x0 + GLYPH_W, y1 = y0 + GLYPH_H;
            float u0 = (c.glyph % ATLAS_COLUMNS) * du;
            float v0 = (c.glyph / ATLAS_COLUMNS) * dv;
            float u1 = u0 + du, v1 = v0 + dv;

            Vertex q[4] = {
                {x0, y0, u0, v0, {c.fg.r, c.fg.g, c.fg.b, 255}, {c.bg.r, c.bg.g, c.bg.b, c.bgAlpha}},
                {x1, y0, u1, v0, {c.fg.r, c.fg.g, c.fg.b, 255}, {c.bg.r, c.bg.g, c.bg.b, c.bgAlpha}},
                {x1, y1, u1, v1, {c.fg.r, c.fg.g, c.fg.b, 255}, {c.bg.r, c.bg.g, c.bg.b, c.bgAlpha}},
                {x0, y1, u0, v1, {c.fg.r, c.fg.g, c.fg.b, 255}, {c.bg.r, c.bg.g, c.bg.b, c.bgAlpha}},
            };

            for (int i : {0, 1, 2, 0, 2, 3})
                app.vertices.push_back(q[i]);
        }
    }

    if (!app.vertices.empty()) {
        glUseProgram(app.program);
        glUniform2f(app.sizeLocation, static_cast<float>(cells.cols * GLYPH_W),
                    static_cast<float>(cells.rows * GLYPH_H));
        glBindTexture(GL_TEXTURE_2D, app.texture);
        glBindBuffer(GL_ARRAY_BUFFER, app.buffer);
        glBufferData(GL_ARRAY_BUFFER, app.vertices.size() * sizeof(Vertex),
                     app.vertices.data(), GL_STREAM_DRAW);

        for (GLuint i = 0; i < 4; ++i)
            glEnableVertexAttribArray(i);

        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), offset(offsetof(Vertex, x)));
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), offset(offsetof(Vertex, u)));
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), offset(offsetof(Vertex, fg)));
        glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), offset(offsetof(Vertex, bg)));
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(app.vertices.size()));
    }

    eglSwapBuffers(app.display, app.surface);
}

}

void android_main(android_app* android) {
    App app;
    app.android = android;
    android->userData = &app;
    android->onAppCmd = onCommand;
    android->onInputEvent = onInput;

    ANativeActivity_setWindowFlags(android->activity,
                                   AWINDOW_FLAG_FULLSCREEN | AWINDOW_FLAG_KEEP_SCREEN_ON, 0);

    // Archivos en Android/data/<app>/files/assets reemplazan a los del APK.
    const char* external = android->activity->externalDataPath;
    DirectoryFileSystem user(std::string(external ? external : "/nonexistent") + "/assets");
    AssetFileSystem packaged(android->activity->assetManager);
    OverlayFileSystem files;
    files.add(&user);
    files.add(&packaged);

    EngineConfig config;
    config.samples = 2;
    config.sampleRate = AUDIO_RATE;
    config.detail = 3;               // el movil aguanta mas definicion que la base
    config.maxPixels = 400000;       // tope de pixeles por cuadro (el rasterizador va en CPU)
    config.graphicsScale = 6.0f;     // modo graficos: unos 640x360 con el detalle base
    config.labels.move = "PALANCA IZQ";
    config.labels.look = "DEDO DERECHO";
    config.labels.fire = "FUEGO";
    config.labels.jump = "SALTO";
    config.labels.dash = "DASH";
    config.labels.slide = "BAJA";
    config.labels.swap = "ARMA";
    config.labels.reload = "RECARGA";
    config.labels.skip = "OMITIR";
    std::string error;
    app.engineReady = app.engine.init(files, config, error);

    if (!app.engineReady) {
        LOGE("%s", error.c_str());
    } else {
        startAudio(app, AUDIO_RATE);

        // Detalle y modo guardados de la vez anterior.
        const char* internal = android->activity->internalDataPath;

        if (internal) {
            app.settingsPath = std::string(internal) + "/settings.cfg";
            loadSettings(app.settingsPath, app.engine);
        }
    }

    auto last = std::chrono::steady_clock::now();

    while (true) {
        int events = 0;
        android_poll_source* source = nullptr;
        bool active = app.focused && app.display != EGL_NO_DISPLAY;

        // Sin foco se espera sin gastar bateria.
        while (ALooper_pollOnce(active ? 0 : -1, nullptr, &events,
                                reinterpret_cast<void**>(&source)) >= 0) {
            if (source)
                source->process(android, source);

            if (android->destroyRequested) {
                stopAudio(app);
                closeDisplay(app);
                return;
            }

            active = app.focused && app.display != EGL_NO_DISPLAY;
        }

        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;

        if (!active)
            continue;

        app.clock += std::min(dt, 0.05f);

        if (app.engineReady)
            app.engine.update(readInput(app), std::min(dt, 0.05f));

        drawFrame(app);
    }
}
