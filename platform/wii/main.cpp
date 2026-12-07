// Nintendo Wii: GX dibuja las celdas como cuadrados texturizados.
#include <asndlib.h>
#include <fat.h>
#include <gccore.h>
#include <malloc.h>
#include <ogc/conf.h>
#include <ogc/lwp_watchdog.h>
#include <wiiuse/wpad.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "assets/EmbeddedFileSystem.hpp"
#include "core/Engine.hpp"
#include "core/Settings.hpp"

using namespace ASCIIEngine;

extern const EmbeddedFile gEmbeddedFiles[];
extern const unsigned int gEmbeddedFileCount;

namespace {

constexpr u32 FIFO_SIZE = 256 * 1024;

GXRModeObj* video = nullptr;
void* xfb[2] = {nullptr, nullptr};
int currentXfb = 0;
GXTexObj atlasTexture;
int atlasW = 0, atlasH = 0;

// Modo graficos: la imagen del mundo se sube cada cuadro como textura RGB565.
GXTexObj imageTexture;
u8* imageData = nullptr;
int imageW = 0, imageH = 0;
volatile bool running = true;

void onReset(u32, void*) { running = false; }

void initVideo() {
    VIDEO_Init();
    video = VIDEO_GetPreferredMode(nullptr);

    for (int i = 0; i < 2; ++i)
        xfb[i] = MEM_K0_TO_K1(SYS_AllocateFramebuffer(video));

    VIDEO_Configure(video);
    VIDEO_SetNextFramebuffer(xfb[0]);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
    VIDEO_WaitVSync();

    if (video->viTVMode & VI_NON_INTERLACE)
        VIDEO_WaitVSync();
}

void initGX() {
    void* fifo = memalign(32, FIFO_SIZE);
    std::memset(fifo, 0, FIFO_SIZE);
    GX_Init(fifo, FIFO_SIZE);

    GXColor black = {0, 0, 0, 255};
    GX_SetCopyClear(black, GX_MAX_Z24);
    GX_SetViewport(0, 0, video->fbWidth, video->efbHeight, 0, 1);

    f32 yScale = GX_GetYScaleFactor(video->efbHeight, video->xfbHeight);
    u32 xfbHeight = GX_SetDispCopyYScale(yScale);
    GX_SetScissor(0, 0, video->fbWidth, video->efbHeight);
    GX_SetDispCopySrc(0, 0, video->fbWidth, video->efbHeight);
    GX_SetDispCopyDst(video->fbWidth, xfbHeight);
    GX_SetCopyFilter(video->aa, video->sample_pattern, GX_TRUE, video->vfilter);
    GX_SetFieldMode(video->field_rendering,
                    (video->viHeight == 2 * video->xfbHeight) ? GX_ENABLE : GX_DISABLE);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);
    GX_SetDispCopyGamma(GX_GM_1_0);
    GX_SetCullMode(GX_CULL_NONE);
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GX_SetColorUpdate(GX_TRUE);

    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XY, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);

    GX_SetNumChans(1);
    GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_VTX, GX_SRC_VTX,
                   GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
    GX_SetNumTevStages(1);

    Mtx model;
    guMtxIdentity(model);
    guMtxTransApply(model, model, 0.0f, 0.0f, -0.5f);
    GX_LoadPosMtxImm(model, GX_PNMTX0);
}

// El atlas se convierte al formato I8 de GX (bloques de 8x4).
void uploadAtlas(const FontLibrary& fonts) {
    std::vector<uint8_t> linear = fonts.buildAtlas();
    atlasW = fonts.atlasWidth();
    atlasH = fonts.atlasHeight();

    u32 size = static_cast<u32>(atlasW) * atlasH;
    u8* tiled = static_cast<u8*>(memalign(32, size));
    u8* dst = tiled;

    for (int ty = 0; ty < atlasH; ty += 4)
        for (int tx = 0; tx < atlasW; tx += 8)
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 8; ++x)
                    *dst++ = linear[(ty + y) * atlasW + tx + x];

    DCFlushRange(tiled, size);
    GX_InitTexObj(&atlasTexture, tiled, atlasW, atlasH, GX_TF_I8,
                  GX_CLAMP, GX_CLAMP, GX_FALSE);
    GX_InitTexObjFilterMode(&atlasTexture, GX_NEAR, GX_NEAR);
    GX_InvalidateTexAll();
    GX_LoadTexObj(&atlasTexture, GX_TEXMAP0);
}

inline void vertex(f32 x, f32 y, const Pixel& c, u8 alpha = 255) {
    GX_Position2f32(x, y);
    GX_Color4u8(c.r, c.g, c.b, alpha);
}

// RGB565 en bloques de 4x4 (el formato de textura de GX). El ancho y el alto del
// framebuffer del motor son multiplos de 4 en modo graficos.
void uploadImage(const Framebuffer& fb) {
    if (!imageData || fb.width != imageW || fb.height != imageH) {
        if (imageData)
            free(imageData);

        imageW = fb.width;
        imageH = fb.height;
        imageData = static_cast<u8*>(memalign(32, static_cast<size_t>(imageW) * imageH * 2));
    }

    u16* dst = reinterpret_cast<u16*>(imageData);

    for (int ty = 0; ty < imageH; ty += 4)
        for (int tx = 0; tx < imageW; tx += 4)
            for (int y = 0; y < 4; ++y) {
                const Pixel* row = &fb.pixels[static_cast<size_t>(ty + y) * imageW + tx];

                for (int x = 0; x < 4; ++x)
                    *dst++ = static_cast<u16>(((row[x].r >> 3) << 11) | ((row[x].g >> 2) << 5) |
                                              (row[x].b >> 3));
            }

    DCFlushRange(imageData, static_cast<u32>(imageW) * imageH * 2);
    GX_InitTexObj(&imageTexture, imageData, static_cast<u16>(imageW), static_cast<u16>(imageH),
                  GX_TF_RGB565, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GX_InitTexObjFilterMode(&imageTexture, GX_LINEAR, GX_LINEAR);
    GX_InvalidateTexAll();
    GX_LoadTexObj(&imageTexture, GX_TEXMAP1);
}

// `image` es nulo en modo caracteres; en modo graficos las celdas son solo el HUD encima.
void present(const CellBuffer& cells, const Framebuffer* image) {
    const f32 width = static_cast<f32>(cells.cols * GLYPH_W);
    const f32 height = static_cast<f32>(cells.rows * GLYPH_H);

    // Margen de seguridad: muchos televisores recortan los bordes.
    Mtx44 projection;
    guOrtho(projection, -height * 0.03f, height * 1.03f,
            -width * 0.03f, width * 1.03f, 0.0f, 1.0f);
    GX_LoadProjectionMtx(projection, GX_ORTHOGRAPHIC);

    // --- Pasada 0 (modo graficos): la imagen del mundo a pantalla completa ---
    if (image) {
        uploadImage(*image);
        GX_ClearVtxDesc();
        GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
        GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
        GX_SetNumTexGens(1);
        GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
        GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP1, GX_COLORNULL);
        GX_SetTevOp(GX_TEVSTAGE0, GX_REPLACE);
        GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);

        GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
        GX_Position2f32(0, 0);
        GX_TexCoord2f32(0, 0);
        GX_Position2f32(width, 0);
        GX_TexCoord2f32(1, 0);
        GX_Position2f32(width, height);
        GX_TexCoord2f32(1, 1);
        GX_Position2f32(0, height);
        GX_TexCoord2f32(0, 1);
        GX_End();
    }

    // --- Pasada 1: fondos de color (sobre la imagen solo los que tienen opacidad) ---
    u32 backgrounds = 0;

    for (const Cell& c : cells.cells)
        if (!image || c.bgAlpha > 0)
            ++backgrounds;

    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetNumTexGens(0);
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);

    if (image)
        GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    else
        GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);

    if (backgrounds > 0) {
        GX_Begin(GX_QUADS, GX_VTXFMT0, static_cast<u16>(backgrounds * 4));

        for (int y = 0; y < cells.rows; ++y) {
            for (int x = 0; x < cells.cols; ++x) {
                const Cell& c = cells.cells[y * cells.cols + x];

                if (image && c.bgAlpha == 0)
                    continue;

                const u8 a = image ? c.bgAlpha : 255;
                f32 x0 = x * GLYPH_W, y0 = y * GLYPH_H;
                vertex(x0, y0, c.bg, a);
                vertex(x0 + GLYPH_W, y0, c.bg, a);
                vertex(x0 + GLYPH_W, y0 + GLYPH_H, c.bg, a);
                vertex(x0, y0 + GLYPH_H, c.bg, a);
            }
        }

        GX_End();
    }

    // --- Pasada 2: caracteres ---
    u32 visible = 0;

    for (const Cell& c : cells.cells)
        if (c.glyph != 0)
            ++visible;

    if (visible > 0) {
        GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
        GX_SetNumTexGens(1);
        GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
        GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
        GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
        GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1,
                         GX_TRUE, GX_TEVPREV);
        GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA);
        GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1,
                         GX_TRUE, GX_TEVPREV);
        GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);

        GX_Begin(GX_QUADS, GX_VTXFMT0, static_cast<u16>(visible * 4));

        const f32 du = static_cast<f32>(GLYPH_W) / atlasW;
        const f32 dv = static_cast<f32>(GLYPH_H) / atlasH;

        for (int y = 0; y < cells.rows; ++y) {
            for (int x = 0; x < cells.cols; ++x) {
                const Cell& c = cells.cells[y * cells.cols + x];

                if (c.glyph == 0)
                    continue;

                f32 x0 = x * GLYPH_W, y0 = y * GLYPH_H;
                f32 u = (c.glyph % ATLAS_COLUMNS) * du;
                f32 v = (c.glyph / ATLAS_COLUMNS) * dv;

                vertex(x0, y0, c.fg);
                GX_TexCoord2f32(u, v);
                vertex(x0 + GLYPH_W, y0, c.fg);
                GX_TexCoord2f32(u + du, v);
                vertex(x0 + GLYPH_W, y0 + GLYPH_H, c.fg);
                GX_TexCoord2f32(u + du, v + dv);
                vertex(x0, y0 + GLYPH_H, c.fg);
                GX_TexCoord2f32(u, v + dv);
            }
        }

        GX_End();
    }

    GX_DrawDone();
    currentXfb ^= 1;
    GX_CopyDisp(xfb[currentXfb], GX_TRUE);
    GX_DrawDone();
    VIDEO_SetNextFramebuffer(xfb[currentXfb]);
    VIDEO_Flush();
    VIDEO_WaitVSync();
}

float deadZone(float v, float zone) {
    float a = std::fabs(v);

    if (a < zone)
        return 0.0f;

    float out = (a - zone) / (1.0f - zone);
    return std::copysign(out > 1.0f ? 1.0f : out, v);
}

float axis(int pos, int min, int center, int max) {
    int range = pos >= center ? max - center : center - min;

    if (range <= 0)
        return 0.0f;

    return deadZone(static_cast<float>(pos - center) / range, 0.18f);
}

// ---- Sonido -------------------------------------------------------------
// ASND reproduce bloques en una voz estereo. Sin hilos propios: cada vuelta del
// bucle principal rellena el bloque libre (el motor genera el PCM en Audio::render).
const int AUDIO_RATE = 32000;
const int AUDIO_FRAMES = 1600;                    // 50 ms por bloque (multiplo de 8 para DMA)
const int AUDIO_BUFFERS = 3;
const int AUDIO_BYTES = AUDIO_FRAMES * 2 * static_cast<int>(sizeof(s16));
s16 audioBuffer[AUDIO_BUFFERS][AUDIO_FRAMES * 2] __attribute__((aligned(32)));
int audioNext = 0;
bool audioOn = false;

void audioFill(Audio& audio, int index) {
    audio.render(audioBuffer[index], AUDIO_FRAMES);
    DCFlushRange(audioBuffer[index], AUDIO_BYTES);
}

void audioStart(Audio& audio) {
    if (!audio.ready())
        return;

    ASND_Init();
    ASND_Pause(0);
    audioFill(audio, 0);
    audioFill(audio, 1);
    ASND_SetVoice(0, VOICE_STEREO_16BIT, AUDIO_RATE, 0, audioBuffer[0], AUDIO_BYTES, 255, 255, NULL);
    ASND_AddVoice(0, audioBuffer[1], AUDIO_BYTES);
    audioNext = 2;
    audioOn = true;
}

// Se llama varias veces por cuadro: si la voz espera un bloque, se le da.
void audioPump(Audio& audio) {
    if (!audioOn)
        return;

    for (int i = 0; i < 2 && ASND_StatusVoice(0) == SND_WAITING; ++i) {
        audioFill(audio, audioNext);

        if (ASND_AddVoice(0, audioBuffer[audioNext], AUDIO_BYTES) != SND_OK)
            break;

        audioNext = (audioNext + 1) % AUDIO_BUFFERS;
    }
}

void audioStop() {
    if (audioOn) {
        ASND_Pause(1);
        ASND_End();
        audioOn = false;
    }
}

// Mando en uso: decide como se llaman los controles en el tutorial.
enum PadMode { MODE_GAMECUBE, MODE_CLASSIC, MODE_NUNCHUK, MODE_WIIMOTE };

ControlLabels labelsFor(PadMode mode) {
    ControlLabels l;

    switch (mode) {
    case MODE_CLASSIC:
        l.move = "STICK IZQ"; l.look = "STICK DER"; l.fire = "ZR"; l.jump = "B";
        l.dash = "ZL"; l.slide = "Y"; l.swap = "X"; l.reload = "A"; l.skip = "+ y -";
        break;
    case MODE_NUNCHUK:
        l.move = "STICK"; l.look = "PUNTERO"; l.fire = "B"; l.jump = "A";
        l.dash = "Z"; l.slide = "C"; l.swap = "+"; l.reload = "-"; l.skip = "+ y -";
        break;
    case MODE_WIIMOTE:
        l.move = "CRUCETA"; l.look = "PUNTERO"; l.fire = "B"; l.jump = "A";
        l.dash = "1"; l.slide = "2"; l.swap = "+"; l.reload = "-"; l.skip = "+ y -";
        break;
    default:
        l.move = "STICK"; l.look = "STICK C"; l.fire = "R"; l.jump = "A";
        l.dash = "B"; l.slide = "L"; l.swap = "Y"; l.reload = "X"; l.skip = "Z";
        break;
    }

    return l;
}

// Ajustes de imagen pedidos este cuadro.
struct MenuInput {
    int detailStep = 0;        // -1 / +1
    bool detailCycle = false;  // sube y, al llegar al maximo, vuelve al minimo
    bool toggleView = false;   // caracteres <-> graficos
};

PadMode readInput(InputState& in, float dt, MenuInput* menu = nullptr) {
    in = InputState{};
    PadMode mode = MODE_GAMECUBE;
    const float turnSpeed = 3.0f * dt;
    const float lookSpeed = 2.0f * dt;

    // --- Mando de GameCube ---
    PAD_ScanPads();
    u16 pad = PAD_ButtonsHeld(0);

    in.moveX = deadZone(PAD_StickX(0) / 90.0f, 0.2f);
    in.moveY = deadZone(PAD_StickY(0) / 90.0f, 0.2f);
    in.turn = deadZone(PAD_SubStickX(0) / 80.0f, 0.2f) * turnSpeed;
    in.lookUp = deadZone(PAD_SubStickY(0) / 80.0f, 0.2f) * lookSpeed;
    in.fire = pad & PAD_TRIGGER_R;
    in.jump = pad & PAD_BUTTON_A;
    in.dash = pad & PAD_BUTTON_B;
    in.slide = pad & PAD_TRIGGER_L;
    in.swap = pad & PAD_BUTTON_Y;
    in.reload = pad & PAD_BUTTON_X;
    in.skip = pad & PAD_TRIGGER_Z;

    if (pad & PAD_BUTTON_START)
        running = false;

    // Cruceta del GameCube: izquierda/derecha = detalle, arriba = caracteres/graficos.
    if (menu) {
        const u16 down = PAD_ButtonsDown(0);

        if (down & PAD_BUTTON_LEFT) menu->detailStep -= 1;
        if (down & PAD_BUTTON_RIGHT) menu->detailStep += 1;
        if (down & PAD_BUTTON_UP) menu->toggleView = true;
    }

    // --- Wiimote ---
    WPAD_ScanPads();
    u32 held = WPAD_ButtonsHeld(WPAD_CHAN_0);
    u32 pressed = WPAD_ButtonsDown(WPAD_CHAN_0);
    WPADData* data = WPAD_Data(WPAD_CHAN_0);

    if (!data || data->err != WPAD_ERR_NONE)
        return mode;

    if (data->exp.type == WPAD_EXP_CLASSIC) {
        mode = MODE_CLASSIC;
        const classic_ctrl_t& cc = data->exp.classic;

        in.moveX += axis(cc.ljs.pos.x, cc.ljs.min.x, cc.ljs.center.x, cc.ljs.max.x);
        in.moveY += axis(cc.ljs.pos.y, cc.ljs.min.y, cc.ljs.center.y, cc.ljs.max.y);
        in.turn += axis(cc.rjs.pos.x, cc.rjs.min.x, cc.rjs.center.x, cc.rjs.max.x) * turnSpeed;
        in.lookUp += axis(cc.rjs.pos.y, cc.rjs.min.y, cc.rjs.center.y, cc.rjs.max.y) * lookSpeed;
        in.fire |= (held & (WPAD_CLASSIC_BUTTON_ZR | WPAD_CLASSIC_BUTTON_FULL_R)) != 0;
        in.jump |= (held & WPAD_CLASSIC_BUTTON_B) != 0;
        in.dash |= (held & WPAD_CLASSIC_BUTTON_ZL) != 0;
        in.slide |= (held & WPAD_CLASSIC_BUTTON_Y) != 0;
        in.swap |= (held & WPAD_CLASSIC_BUTTON_X) != 0;
        in.reload |= (held & WPAD_CLASSIC_BUTTON_A) != 0;
        in.skip |= (held & WPAD_CLASSIC_BUTTON_PLUS) && (held & WPAD_CLASSIC_BUTTON_MINUS);

        if (held & WPAD_CLASSIC_BUTTON_HOME)
            running = false;

        if (menu) {
            if (pressed & WPAD_CLASSIC_BUTTON_LEFT) menu->detailStep -= 1;
            if (pressed & WPAD_CLASSIC_BUTTON_RIGHT) menu->detailStep += 1;
            if (pressed & WPAD_CLASSIC_BUTTON_UP) menu->toggleView = true;
        }
    } else {
        mode = data->exp.type == WPAD_EXP_NUNCHUK ? MODE_NUNCHUK : MODE_WIIMOTE;

        if (data->exp.type == WPAD_EXP_NUNCHUK) {
            const joystick_t& js = data->exp.nunchuk.js;

            in.moveX += axis(js.pos.x, js.min.x, js.center.x, js.max.x);
            in.moveY += axis(js.pos.y, js.min.y, js.center.y, js.max.y);
            in.dash |= (held & WPAD_NUNCHUK_BUTTON_Z) != 0;
            in.slide |= (held & WPAD_NUNCHUK_BUTTON_C) != 0;

            // Con Nunchuk los botones 1 y 2 estan libres: 1 = detalle, 2 = caracteres/graficos.
            if (menu) {
                if (pressed & WPAD_BUTTON_1) menu->detailCycle = true;
                if (pressed & WPAD_BUTTON_2) menu->toggleView = true;
            }
        } else {
            // Solo Wiimote: la cruceta mueve.
            if (held & WPAD_BUTTON_UP) in.moveY += 1.0f;
            if (held & WPAD_BUTTON_DOWN) in.moveY -= 1.0f;
            in.dash |= (held & WPAD_BUTTON_1) != 0;
            in.slide |= (held & WPAD_BUTTON_2) != 0;
        }

        if (held & WPAD_BUTTON_LEFT) in.turn -= turnSpeed;
        if (held & WPAD_BUTTON_RIGHT) in.turn += turnSpeed;

        // Apuntar con el puntero: cuanto mas lejos del centro, mas rapido gira.
        if (data->ir.valid) {
            in.turn += deadZone((data->ir.x - 320.0f) / 320.0f, 0.12f) * turnSpeed * 1.4f;
            in.lookUp -= deadZone((data->ir.y - 240.0f) / 240.0f, 0.15f) * lookSpeed;
        }

        in.fire |= (held & WPAD_BUTTON_B) != 0;
        in.jump |= (held & WPAD_BUTTON_A) != 0;
        // + y - a la vez omiten el tutorial; por separado cambian de arma y recargan.
        const bool plus = (held & WPAD_BUTTON_PLUS) != 0, minus = (held & WPAD_BUTTON_MINUS) != 0;
        in.skip |= plus && minus;
        in.swap |= plus && !minus;
        in.reload |= minus && !plus;

        if (held & WPAD_BUTTON_HOME)
            running = false;
    }

    if (in.moveX > 1) in.moveX = 1;
    if (in.moveX < -1) in.moveX = -1;
    if (in.moveY > 1) in.moveY = 1;
    if (in.moveY < -1) in.moveY = -1;
    return mode;
}

void showError(const std::string& error) {
    CON_Init(xfb[0], 20, 20, video->fbWidth, video->xfbHeight,
             video->fbWidth * VI_DISPLAY_PIX_SZ);
    VIDEO_SetNextFramebuffer(xfb[0]);
    VIDEO_Flush();
    std::printf("\n\n  ASCII Engine no pudo iniciar:\n  %s\n\n  HOME / START para salir.\n",
                error.c_str());

    while (running) {
        InputState ignored;
        readInput(ignored, 0.0f);
        VIDEO_WaitVSync();
    }
}

}

int main(int, char**) {
    initVideo();
    PAD_Init();
    WPAD_Init();
    WPAD_SetDataFormat(WPAD_CHAN_0, WPAD_FMT_BTNS_ACC_IR);
    WPAD_SetVRes(WPAD_CHAN_0, 640, 480);
    SYS_SetResetCallback(onReset);

    // Los archivos en la SD o USB tienen prioridad sobre los incluidos.
    fatInitDefault();
    DirectoryFileSystem sd("sd:/apps/asciiengine/assets");
    DirectoryFileSystem usb("usb:/apps/asciiengine/assets");
    EmbeddedFileSystem embedded(gEmbeddedFiles, gEmbeddedFileCount);
    OverlayFileSystem files;
    files.add(&sd);
    files.add(&usb);
    files.add(&embedded);

    const bool wide = CONF_GetAspectRatio() == CONF_ASPECT_16_9;
    EngineConfig config;
    config.cols = wide ? 96 : 80;
    config.rows = 40;
    config.samples = 1;
    config.maxCells = 9600;          // GX: 65535 vertices por lote (4 por celda) y CPU justa
    config.maxPixels = 70000;        // tope de pixeles que el rasterizador hace por cuadro
    config.graphicsScale = 3.0f;     // modo graficos: 288x180 con el detalle base
    config.aspect = wide ? 16.0f / 9.0f : 4.0f / 3.0f;
    config.sampleRate = AUDIO_RATE;

    Engine engine;
    std::string error;

    if (!engine.init(files, config, error)) {
        showError(error);
        return 1;
    }

    // Detalle y modo guardados (SD primero, luego USB).
    const std::string sdSettings = "sd:/apps/asciiengine/settings.cfg";
    const std::string usbSettings = "usb:/apps/asciiengine/settings.cfg";

    if (!loadSettings(sdSettings, engine))
        loadSettings(usbSettings, engine);

    initGX();
    uploadAtlas(engine.fonts());
    audioStart(engine.audio);

    u64 last = gettime();
    PadMode shownMode = MODE_GAMECUBE;
    engine.setLabels(labelsFor(shownMode));

    while (running) {
        u64 now = gettime();
        float dt = ticks_to_microsecs(now - last) / 1000000.0f;
        last = now;

        if (dt > 0.05f)
            dt = 0.05f;

        InputState input;
        MenuInput menu;
        PadMode mode = readInput(input, dt, &menu);

        if (menu.detailCycle)
            engine.setDetail((engine.detail() + 1) % engine.detailCount());
        else if (menu.detailStep != 0)
            engine.setDetail(engine.detail() + (menu.detailStep > 0 ? 1 : -1));

        if (menu.toggleView)
            engine.setMode(engine.graphics() ? RenderMode::Characters : RenderMode::Graphics);

        if (engine.settingsChanged() && !saveSettings(sdSettings, engine))
            saveSettings(usbSettings, engine);

        if (mode != shownMode) {
            shownMode = mode;
            engine.setLabels(labelsFor(mode));
        }

        audioPump(engine.audio);
        engine.update(input, dt);
        audioPump(engine.audio);
        const CellBuffer& frame = engine.render();
        present(frame, engine.graphics() ? &engine.image() : nullptr);
        audioPump(engine.audio);
    }

    audioStop();
    VIDEO_SetBlack(TRUE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    return 0;
}
