#include <stdio.h>
#include <time.h>
#include <cmath>
#include <cerrno>
#include <string>
#include <fstream>
#include <nds.h>
#include <maxmod9.h>
#include <filesystem.h>
#include <fat.h>
#include "soundbank.h"
#include "Minecraft.hpp"
#include "Renderer.hpp"
#include "SoundSYS.hpp"
#include "save.hpp"

#include "atlas.h"
#include "earthbg.h"
#include "mainhud.h"
#include "textdf.h"

#define OutputStateTF(b) ((b) ? "true" : "false")
#define TEXT_COLOR_WHITE 15
#define TEXT_SHADOW_GRAY 14

enum class STATE { IM, GAME };
STATE cState = STATE::IM;
STATE pState = STATE::IM;
bool crouch = false;
extern int gfxPolys, gfxVerts;
int noshot = 0;
int noworlds = 0;
u16* subTextVram = nullptr;
static std::string promptWorldPath(const std::string& initial = "minecraft/", const char* title = "Import World - enter path");
static int promptExportMode();

int lastTouchX = 0;
int lastTouchY = 0;
bool wasTouched = false;
float cameraAngleY = 0.0f;
float cameraAngleX = 0.0f;
bool running_p = false;
float vel = 0.08f;
uint8_t bs = 3;
bool hudDirty = false;         // selected block changed -> redraw the top-screen HUD

std::string worldtype = "flat";
uint8_t choaaa = 0;
uint8_t maa = 0xFF;            // last drawn menu entry (0xFF = force redraw)
bool readyaaa = true;          // true = world still needs to be generated
const char* statusMsg = nullptr;

#define MENU_COUNT 6
static const char* const MENU_LABELS[MENU_COUNT] = {
    "Flat World", "Default World", "Exit Game",
    "Screenshot", "Export World", "Import World"
};
static const int MENU_Y[MENU_COUNT] = { 47, 57, 67, 87, 107, 117 };

bool ingame = true;
int frame_count = 0;
int current_fps = 0;
volatile bool spas = false;

void timer_handler(void) {
    current_fps = frame_count;
    frame_count = 0;
    spas = true;
}

#define MUSIC_COUNT 2
#define MUSIC_SILENCE_SECONDS 60
static const mm_word MUSIC_IDS[MUSIC_COUNT] = { MOD_MINECRAFT, MOD_SWEDEN };
static volatile bool musicFinished = false;
static int musicLoaded  = -1;
static int musicSilence = 0; 

static mm_word musicEventHandler(mm_word msg, mm_word param) {
    (void)param;
    if (msg == MMCB_SONGFINISHED) musicFinished = true;
    return 0;
}

static void musicPlayRandom() {
    const mm_word id = MUSIC_IDS[rand() % MUSIC_COUNT];
    mmLoad(id);
    mmStart(id, MM_PLAY_ONCE);
    musicLoaded = (int)id;
}

static void musicUpdate(bool secondTick) {
    if (musicFinished) {
        musicFinished = false;
        if (musicLoaded >= 0) {
            mmStop();
            mmUnload((mm_word)musicLoaded);
            musicLoaded = -1;
        }
        musicSilence = MUSIC_SILENCE_SECONDS;
    } else if (musicLoaded < 0 && secondTick) {
        if (--musicSilence <= 0) musicPlayRandom();
    }
}

static bool takeScreenshot() {
    mkdir(saveDir(), 0777);

    char path[96];
    struct stat st;
    while (noshot < 100) {
        snprintf(path, sizeof(path), "%s/screenshot-%02d.bmp", saveDir(), noshot);
        if (stat(path, &st) != 0) break;
        noshot++;
    }
    if (noshot >= 100) return false;

    FILE* imgOut = fopen(path, "wb");
    if (imgOut == NULL) return false;

    const u8 oldVramB = VRAM_B_CR;
    vramSetBankB(VRAM_B_LCD);

    REG_DISPCAPCNT = DCAP_BANK(1) |
        DCAP_SIZE(DCAP_SIZE_256x192) |
        DCAP_MODE(DCAP_MODE_A) |
        DCAP_SRC_A(DCAP_SRC_A_COMPOSITED) |
        DCAP_ENABLE;

    while (REG_DISPCAPCNT & DCAP_ENABLE) { swiWaitForVBlank(); }

    uint8_t bmpHeader[54] = {
        'B', 'M',
        0x36, 0x40, 0x02, 0x00,
        0, 0, 0, 0,
        0x36, 0, 0, 0,
        0x28, 0, 0, 0,
        0x00, 0x01, 0, 0,
        0xC0, 0x00, 0, 0,
        0x01, 0,
        0x18, 0,
        0, 0, 0, 0,
        0x00, 0x40, 0x02, 0x00,
        0x13, 0x0B, 0, 0,
        0x13, 0x0B, 0, 0,
        0, 0, 0, 0,
        0, 0, 0, 0
    };
    fwrite(bmpHeader, 1, 54, imgOut);

    uint8_t lineBuffer[256 * 3];
    for (int y = 191; y >= 0; y--) {
        for (int x = 0; x < 256; x++) {
            uint16_t color = VRAM_B[y * 256 + x];
            lineBuffer[x * 3 + 0] = ((color >> 10) & 0x1F) << 3;
            lineBuffer[x * 3 + 1] = ((color >> 5) & 0x1F) << 3;
            lineBuffer[x * 3 + 2] = (color & 0x1F) << 3;
        }
        fwrite(lineBuffer, 1, sizeof(lineBuffer), imgOut);
    }
    fclose(imgOut);

    VRAM_B_CR = oldVramB;
    noshot++;
    SaveSettings();
    return true;
}

void input(float& moveX, float& moveZ) {
    scanKeys();
    uint16_t keys = keysHeld();
    uint16_t keys_down = keysDown();

    if (cState == STATE::GAME) {
        if (keys & KEY_TOUCH) {
            touchPosition touch;
            touchRead(&touch);
            if (!wasTouched) {
                lastTouchX = touch.px;
                lastTouchY = touch.py;
                wasTouched = true;
            } else {
                int deltaX = touch.px - lastTouchX;
                int deltaY = touch.py - lastTouchY;
                cameraAngleY -= deltaY * 0.5f;
                cameraAngleX -= deltaX * 0.5f;
                lastTouchX = touch.px;
                lastTouchY = touch.py;
            }
        } else {
            wasTouched = false;
        }
        if (cameraAngleY > 89.0f)  cameraAngleY = 89.0f;
        if (cameraAngleY < -89.0f) cameraAngleY = -89.0f;

        float rad = cameraAngleX * (M_PI / 180.0f);

        if (keys & KEY_UP) {
            moveX -= sinf(rad) * vel;
            moveZ -= cosf(rad) * vel;
        }
        if (keys & KEY_DOWN) {
            moveX += sinf(rad) * vel;
            moveZ += cosf(rad) * vel;
        }
        if (keys & KEY_LEFT) {
            moveX -= cosf(rad) * vel;
            moveZ += sinf(rad) * vel;
        }
        if (keys & KEY_RIGHT) {
            moveX += cosf(rad) * vel;
            moveZ -= sinf(rad) * vel;
        }

        if (keys_down & KEY_START) {
            cState = STATE::IM;
            statusMsg = nullptr;
            maa = 0xFF;
        }
        if (keys_down & KEY_Y)      { crouch = !crouch; }
        if (keys_down & KEY_B)      { running_p = !running_p; }
        if ((keys_down & KEY_A) && local_player.is_on_ground) {
            local_player.vy = 0.16f;
            local_player.is_on_ground = false;
        }
        if (keys_down & KEY_L) {
            RaycastHit target = raycastBlock(4.5f);
            if (target.hit) {
                const uint8_t id = getBlockIDAt(target.bx + 0.5f, target.by + 0.5f, target.bz + 0.5f);
                setBlockAt(target.bx, target.by, target.bz, 0);
                SoundSYS::PlayBlock(id);
            }
        }

        if (keys_down & KEY_R) {
            RaycastHit target = raycastBlock(4.5f);
            if (target.hit) {
                float pHeight = crouch ? 1.5f : 1.8f;
                float halfW = local_player.width * 0.5f;

                bool insidePlayer =
                    (local_player.x + halfW > target.prevX) && (local_player.x - halfW < target.prevX + 1.0f) &&
                    (local_player.y + pHeight > target.prevY) && (local_player.y < target.prevY + 1.0f) &&
                    (local_player.z + halfW > target.prevZ) && (local_player.z - halfW < target.prevZ + 1.0f);

                if (!insidePlayer) {
                    setBlockAt(target.prevX, target.prevY, target.prevZ, bs);
                    SoundSYS::PlayBlock(bs);
                }
            }
        }
        if (keys_down & KEY_SELECT) {
            bs = (bs % 3) + 1;       // 1 = grass, 2 = dirt, 3 = cobblestone
            hudDirty = true;
        }
    } else if (cState == STATE::IM) {
        if (keys_down & KEY_DOWN) {
            if (choaaa < MENU_COUNT - 1) { choaaa++; statusMsg = nullptr; }
        } else if (keys_down & KEY_UP) {
            if (choaaa > 0) { choaaa--; statusMsg = nullptr; }
        } else if (keys_down & KEY_A) {
            switch (choaaa) {
            case 0:
                SoundSYS::playClick();
                worldtype = "flat";
                readyaaa = true;
                cState = STATE::GAME;
                break;
            case 1:
                SoundSYS::playClick();
                worldtype = "noise";
                readyaaa = true;
                cState = STATE::GAME;
                break;
            case 2:
                SoundSYS::playClick();
                ingame = false;
                break;
            case 3:
                SoundSYS::playClick();
                statusMsg = takeScreenshot() ? "Screenshot saved" : "Screenshot failed";
                maa = 0xFF;
                break;
            case 4:
                SoundSYS::playClick();
                {
                    const int mode = promptExportMode();
                    if (mode == 0) {
                        statusMsg = Export() ? "World exported as world-XX" : "Export failed";
                    } else if (mode == 1) {
                        std::string name = promptWorldPath("", "Enter custom world name");
                        if (name.empty()) statusMsg = "Export cancelled";
                        else statusMsg = Export(name) ? "World exported" : "Export failed / name exists";
                    } else {
                        statusMsg = "Export cancelled";
                    }
                }
                maa = 0xFF;
                break;
            case 5: {
                SoundSYS::playClick();
                std::string chosenPath = promptWorldPath();
                if (chosenPath.empty()) {
                    statusMsg = "Import cancelled";
                } else if (Import(chosenPath)) {
                    readyaaa = false;
                    statusMsg = "World imported";
                    cState   = STATE::GAME;
                } else {
                    statusMsg = "Import failed";
                }
                maa = 0xFF;
                break;
            }
            default:
                break;
            }
        }
    }
}
bool checkPlayerCollision(float x, float y, float z, float w, float h) {
    float halfW = w * 0.5f;

    int minX = (int)std::floor(x - halfW);
    int maxX = (int)std::floor(x + halfW);
    int minY = (int)std::floor(y);
    int maxY = (int)std::floor(y + h - 0.01f);
    int minZ = (int)std::floor(z - halfW);
    int maxZ = (int)std::floor(z + halfW);

    for (int bx = minX; bx <= maxX; bx++) {
        for (int by = minY; by <= maxY; by++) {
            for (int bz = minZ; bz <= maxZ; bz++) {
                if (isSolidAt(bx + 0.5f, by + 0.5f, bz + 0.5f)) {
                    return true;
                }
            }
        }
    }
    return false;
}
u8 charStartX[256];
u8 charWidths[256];

void initTextPalette() {
    BG_PALETTE[TEXT_COLOR_WHITE] = RGB15(31, 31, 31);
    // #7A7A7A
    BG_PALETTE[TEXT_SHADOW_GRAY] = RGB8(0x7A, 0x7A, 0x7A);
}

void initProportionalFont() {
    const u8* tiles = (const u8*)textdfTiles;

    for (int c = 0; c < 256; c++) {
        int minCol = 8;
        int maxCol = 0;
        const u8* glyph = tiles + (c * 32);

        for (int py = 0; py < 8; py++) {
            for (int px = 0; px < 8; px++) {
                u8 byteVal = glyph[py * 4 + (px >> 1)];
                u8 colorIdx = (px & 1) ? (byteVal >> 4) : (byteVal & 0x0F);

                if (colorIdx != 0) {
                    if (px < minCol) minCol = px;
                    if ((px + 1) > maxCol) maxCol = px + 1;
                }
            }
        }

        if (maxCol == 0) {
            charStartX[c] = 0;
            charWidths[c] = 3;
        } else {
            charStartX[c] = minCol;
            charWidths[c] = maxCol - minCol;
        }
    }
}

static inline void putPixelBmp8(u16* vram, int x, int y, u8 colorIndex) {
    if (x < 0 || x >= 256 || y < 0 || y >= 192) return;
    int offset = (y * 256 + x) >> 1;
    u16 data = vram[offset];
    if (x & 1) {
        vram[offset] = (data & 0x00FF) | (colorIndex << 8);
    } else {
        vram[offset] = (data & 0xFF00) | colorIndex;
    }
}

void drawText(u16* vram, int startX, int startY, const char* text, u8 colorIndex) {
    const u8* tiles = (const u8*)textdfTiles;
    int curX = startX;
    int curY = startY;

    for (int i = 0; text[i] != '\0'; i++) {
        unsigned char c = (unsigned char)text[i];

        if (c == '\n') {
            curX = startX;
            curY += 10;
            continue;
        }

        u8 sx = charStartX[c];
        u8 w  = charWidths[c];
        const u8* glyph = tiles + (c * 32);

        for (int py = 0; py < 8; py++) {
            for (int px = 0; px < w; px++) {
                int tileX = sx + px;
                u8 byteVal = glyph[py * 4 + (tileX >> 1)];
                u8 pixelVal = (tileX & 1) ? (byteVal >> 4) : (byteVal & 0x0F);

                if (pixelVal != 0) {
                    putPixelBmp8(vram, curX + px, curY + py, colorIndex);
                }
            }
        }
        curX += w + 2;
    }
}
void clearText(u16* vram) {
    dmaFillHalfWords(0, vram, 256 * 192);
}

struct KbColors {
    u8 border, field, face, hi, sh, press;
    u8 acc, accHi, accSh, accPr;
    u8 dng, dngHi, dngSh, dngPr;
};
static KbColors KC;

static void initKeyboardPalette() {
    bool used[256];
    for (int i = 0; i < 256; i++) used[i] = false;
    used[0] = used[TEXT_COLOR_WHITE] = used[TEXT_SHADOW_GRAY] = true;

    const u8* tiles = (const u8*)earthbgTiles;
    for (u32 i = 0; i < (u32)earthbgTilesLen; i++) used[tiles[i]] = true;

    struct Def { u8* slot; u16 color; };
    const Def defs[] = {
        { &KC.border, RGB8(0x12, 0x12, 0x12) },
        { &KC.field,  RGB8(0x1E, 0x1E, 0x1E) },
        { &KC.face,   RGB8(0x62, 0x62, 0x62) },
        { &KC.hi,     RGB8(0x9C, 0x9C, 0x9C) },
        { &KC.sh,     RGB8(0x3A, 0x3A, 0x3A) },
        { &KC.press,  RGB8(0x4C, 0x4C, 0x4C) },
        { &KC.acc,    RGB8(0x4C, 0x8F, 0x2B) },
        { &KC.accHi,  RGB8(0x80, 0xC4, 0x56) },
        { &KC.accSh,  RGB8(0x2A, 0x56, 0x17) },
        { &KC.accPr,  RGB8(0x3B, 0x72, 0x21) },
        { &KC.dng,    RGB8(0xA8, 0x3A, 0x32) },
        { &KC.dngHi,  RGB8(0xDB, 0x6E, 0x62) },
        { &KC.dngSh,  RGB8(0x5E, 0x1E, 0x1A) },
        { &KC.dngPr,  RGB8(0x8A, 0x2E, 0x28) },
    };

    int next = 255;
    for (const Def& d : defs) {
        while (next > 0 && used[next]) next--;
        if (next <= 0) { *d.slot = TEXT_SHADOW_GRAY; continue; }   // out of slots: fall back to gray
        used[next] = true;
        BG_PALETTE_SUB[next] = d.color;
        *d.slot = (u8)next;
    }
}

static void kbFillRect(u16* vram, int x, int y, int w, int h, u8 c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > 256) w = 256 - x;
    if (y + h > 192) h = 192 - y;
    if (w <= 0 || h <= 0) return;

    const u16 pair = (u16)(c | (c << 8));
    for (int j = y; j < y + h; j++) {
        u16* row = vram + j * 128;          // 256 px per row, 2 px per halfword
        int i = x;
        const int end = x + w;
        if (i & 1) { putPixelBmp8(vram, i, j, c); i++; }
        for (; i + 1 < end; i += 2) row[i >> 1] = pair;
        if (i < end) putPixelBmp8(vram, i, j, c);
    }
}

static int kbTextWidth(const char* s) {
    int w = 0;
    for (; *s; s++) w += charWidths[(unsigned char)*s] + 2;
    return w > 0 ? w - 2 : 0;
}

static void kbDrawIcon(int x, int y, const char* const* rows, int nRows, u8 color) {
    for (int r = 0; r < nRows; r++)
        for (int c = 0; rows[r][c]; c++)
            if (rows[r][c] == 'X') putPixelBmp8(subTextVram, x + c, y + r, color);
}

static const char* const ICON_BKSP[7] = {
    "...X.......",
    "..XX.......",
    ".XXXXXXXXX.",
    "XXXXXXXXXXX",
    ".XXXXXXXXX.",
    "..XX.......",
    "...X.......",
};
static const char* const ICON_SPACE[3] = {
    "X.............X",
    "X.............X",
    "XXXXXXXXXXXXXXX",
};

enum { KBK_CLEAR = 1, KBK_BKSP = 8, KBK_ENTER = 10, KBK_CANCEL = 27 };
enum { KBS_NORMAL = 0, KBS_ACCENT, KBS_DANGER };

struct KbKey {
    int16_t x, y, w, h;
    uint8_t code;
    uint8_t style;
    char    label[8];
};
static KbKey kbKeys[64];
static int   kbCount = 0;

static void buildKeyboard() {
    static const int X0 = 2, Y0 = 48, PX = 23, PY = 26, KH = 24;
    static const char* const ROWS[4] = { "1234567890", "qwertyuiop/", "asdfghjkl.-", "zxcvbnm_:" };

    kbCount = 0;
    auto add = [&](int row, int col, int span, uint8_t code, const char* label, uint8_t style) {
        KbKey& k = kbKeys[kbCount++];
        k.x = X0 + col * PX;
        k.y = Y0 + row * PY;
        k.w = span * PX - 2;
        k.h = KH;
        k.code = code;
        k.style = style;
        snprintf(k.label, sizeof(k.label), "%s", label);
    };

    for (int r = 0; r < 4; r++) {
        int col = 0;
        for (const char* p = ROWS[r]; *p; p++, col++) {
            char s[2] = { *p, 0 };
            add(r, col, 1, (uint8_t)*p, s, KBS_NORMAL);
        }
        if (r == 0) add(0, col, 1, KBK_BKSP,  "",   KBS_NORMAL);
        if (r == 3) add(3, col, 2, KBK_ENTER, "OK", KBS_ACCENT);
    }
    add(4, 0, 3, KBK_CANCEL, "Cancel", KBS_DANGER);
    add(4, 3, 5, ' ',        "",       KBS_NORMAL);
    add(4, 8, 3, KBK_CLEAR,  "Clear",  KBS_NORMAL);
}

static int kbHitTest(int px, int py) {
    for (int i = 0; i < kbCount; i++) {
        const KbKey& k = kbKeys[i];
        if (px >= k.x && px < k.x + k.w && py >= k.y && py < k.y + k.h) return i;
    }
    return -1;
}

static void kbDrawKey(const KbKey& k, bool pressed) {
    u8 face, hi, sh, pr;
    switch (k.style) {
    case KBS_ACCENT: face = KC.acc; hi = KC.accHi; sh = KC.accSh; pr = KC.accPr; break;
    case KBS_DANGER: face = KC.dng; hi = KC.dngHi; sh = KC.dngSh; pr = KC.dngPr; break;
    default:         face = KC.face; hi = KC.hi;   sh = KC.sh;    pr = KC.press;  break;
    }

    u16* v = subTextVram;
    const int ix = k.x + 1, iy = k.y + 1, iw = k.w - 2, ih = k.h - 2;

    kbFillRect(v, k.x, k.y, k.w, k.h, KC.border);
    kbFillRect(v, ix, iy, iw, ih, pressed ? pr : face);

    if (!pressed) {
        kbFillRect(v, ix,          iy,          iw, 1, hi);
        kbFillRect(v, ix,          iy,          1, ih, hi);
        kbFillRect(v, ix,          iy + ih - 2, iw, 2, sh);
        kbFillRect(v, ix + iw - 2, iy,          2, ih, sh);
    } else {
        kbFillRect(v, ix,          iy,          iw, 2, sh);
        kbFillRect(v, ix,          iy,          2, ih, sh);
        kbFillRect(v, ix,          iy + ih - 1, iw, 1, hi);
        kbFillRect(v, ix + iw - 1, iy,          1, ih, hi);
    }

    const int off = pressed ? 1 : 0;
    const int cx = k.x + k.w / 2 + off;
    const int cy = k.y + k.h / 2 + off;

    if (k.code == KBK_BKSP) {
        kbDrawIcon(cx - 5 + 1, cy - 3 + 1, ICON_BKSP, 7, KC.border);
        kbDrawIcon(cx - 5,     cy - 3,     ICON_BKSP, 7, TEXT_COLOR_WHITE);
    } else if (k.code == ' ') {
        kbDrawIcon(cx - 7 + 1, cy - 1 + 1, ICON_SPACE, 3, KC.border);
        kbDrawIcon(cx - 7,     cy - 1,     ICON_SPACE, 3, TEXT_COLOR_WHITE);
    } else {
        const int tx = cx - kbTextWidth(k.label) / 2;
        const int ty = cy - 4;
        drawText(v, tx + 1, ty + 1, k.label, KC.border);
        drawText(v, tx,     ty,     k.label, TEXT_COLOR_WHITE);
    }
}

static void kbDrawField(const std::string& path) {
    u16* v = subTextVram;
    kbFillRect(v, 8,  20, 240, 22, KC.border);
    kbFillRect(v, 9,  21, 238, 20, KC.sh);
    kbFillRect(v, 10, 22, 236, 18, KC.field);

    std::string shown = path + "_";
    while (shown.size() > 1 && kbTextWidth(shown.c_str()) > 228) shown.erase(0, 1);
    drawText(v, 13, 27, shown.c_str(), TEXT_COLOR_WHITE);
}

static void kbDrawAll(const std::string& path, const char* title) {
    clearText(subTextVram);
    drawText(subTextVram, 9, 7,   title, TEXT_SHADOW_GRAY);
    drawText(subTextVram, 8, 6,   title, TEXT_COLOR_WHITE);
    drawText(subTextVram, 9, 183, "Touch to type    B: cancel", TEXT_SHADOW_GRAY);
    drawText(subTextVram, 8, 182, "Touch to type    B: cancel", TEXT_COLOR_WHITE);
    kbDrawField(path);
    for (int i = 0; i < kbCount; i++) kbDrawKey(kbKeys[i], false);
}

static int promptExportMode() {
    int selected = 0;
    bool done = false;
    while (!done) {
        swiWaitForVBlank();
        scanKeys();
        const uint32_t down = keysDown();
        clearText(subTextVram);
        const char* title = "Export World";
        const char* question = "Choose file name";
        drawText(subTextVram, 103, 48, title, TEXT_COLOR_WHITE);
        drawText(subTextVram, 91, 67, question, TEXT_COLOR_WHITE);
        drawText(subTextVram, 72, 105, selected == 0 ? "> Default: world-XX" : "  Default: world-XX", TEXT_COLOR_WHITE);
        drawText(subTextVram, 72, 125, selected == 1 ? "> Custom name" : "  Custom name", TEXT_COLOR_WHITE);
        drawText(subTextVram, 82, 157, "A: select   B: cancel", TEXT_COLOR_WHITE);
        if (down & (KEY_UP | KEY_DOWN)) selected = 1 - selected;
        if (down & KEY_A) { done = true; }
        if (down & KEY_B) { selected = -1; done = true; }
    }
    clearText(subTextVram);
    return selected;
}

static std::string promptWorldPath(const std::string& initial, const char* title) {
    std::string path = initial;
    const bool nameMode = initial.empty();
    bool done = false;
    bool cancelled = false;
    int  pressed = -1;

    buildKeyboard();
    kbDrawAll(path, title);

    while (!done) {
        swiWaitForVBlank();
        scanKeys();
        const uint32_t down = keysDown();
        const uint32_t held = keysHeld();

        if (down & KEY_B) { cancelled = true; break; }

        if (held & KEY_TOUCH) {
            touchPosition t;
            touchRead(&t);
            const int hit = kbHitTest(t.px, t.py);

            if (down & KEY_TOUCH) {
                pressed = hit;
                if (hit >= 0) {
                    kbDrawKey(kbKeys[hit], true);
                    SoundSYS::playClick();
                    switch (kbKeys[hit].code) {
                    case KBK_ENTER:  done = true; break;
                    case KBK_CANCEL: cancelled = true; done = true; break;
                    case KBK_BKSP:   if (!path.empty()) path.pop_back(); kbDrawField(path); break;
                    case KBK_CLEAR:  path.clear(); kbDrawField(path); break;
                    default: {
                        const char ch = (char)kbKeys[hit].code;
                        const bool allowed = !nameMode ||
                            ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                             (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.');
                        if (allowed && path.size() < 40) { path.push_back(ch); kbDrawField(path); }
                        break;
                    }
                    }
                }
            } else if (pressed >= 0 && hit != pressed) {
                kbDrawKey(kbKeys[pressed], false);
                pressed = -1;
            }
        } else if (pressed >= 0) {
            kbDrawKey(kbKeys[pressed], false);
            pressed = -1;
        }
    }

    clearText(subTextVram);
    return cancelled ? std::string() : path;
}

int main(int argc, char* argv[]) {
    Renderer_Init();
    Renderer_LoadTexture(atlasBitmap);
    vramSetBankC(VRAM_C_SUB_BG);
    vramSetBankD(VRAM_D_MAIN_BG_0x06000000);
    videoSetModeSub(MODE_5_2D | DISPLAY_BG1_ACTIVE | DISPLAY_BG3_ACTIVE);
    videoSetMode(MODE_5_3D | DISPLAY_BG1_ACTIVE | DISPLAY_BG3_ACTIVE);
    
    int subBg = bgInitSub(1, BgType_Text8bpp, BgSize_T_256x256, 1, 0);
    dmaCopy(earthbgTiles, bgGetGfxPtr(subBg), earthbgTilesLen);
    dmaCopy(earthbgMap,   bgGetMapPtr(subBg), earthbgMapLen);
    dmaCopy(earthbgPal,   BG_PALETTE_SUB,     earthbgPalLen);

    int hudBg = bgInit(1, BgType_Text4bpp, BgSize_T_256x256, 1, 0);
    dmaCopy(mainhudTiles, bgGetGfxPtr(hudBg), mainhudTilesLen);
    dmaCopy(mainhudMap,   bgGetMapPtr(hudBg), mainhudMapLen);
    dmaCopy(mainhudPal,   BG_PALETTE,         mainhudPalLen);

    int textBg = bgInit(3, BgType_Bmp8, BgSize_B8_256x256, 4, 0);
    u16* textVram = bgGetGfxPtr(textBg);
    int subTextBg = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 4, 0);
    subTextVram = bgGetGfxPtr(subTextBg);
    initTextPalette();

    bgSetPriority(3, 0);
    bgSetPriority(1, 1);
    bgSetPriority(0, 2);

    bgSetPriority(subTextBg, 0);
    bgSetPriority(subBg, 1);

    BG_PALETTE_SUB[TEXT_COLOR_WHITE] = RGB15(31, 31, 31);
    BG_PALETTE_SUB[TEXT_SHADOW_GRAY] = RGB8(0x7A, 0x7A, 0x7A); 
    initKeyboardPalette();

    initProportionalFont();
    clearText(textVram);

    auto drawTextShadow = [&](int x, int y, const char* str) {
        drawText(textVram, x + 1, y + 1, str, TEXT_SHADOW_GRAY);
        drawText(textVram, x,     y,     str, TEXT_COLOR_WHITE);
    };
    clearText(subTextVram);

    auto drawSubTextShadow = [&](int x, int y, const char* str) {
        drawText(subTextVram, x + 1, y + 1, str, TEXT_SHADOW_GRAY);
        drawText(subTextVram, x,     y,     str, TEXT_COLOR_WHITE);
    };

    auto drawMenu = [&]() {
        clearText(subTextVram);
        char line[40];
        for (int i = 0; i < MENU_COUNT; i++) {
            snprintf(line, sizeof(line), "%c %s", (i == choaaa) ? '>' : ' ', MENU_LABELS[i]);
            drawSubTextShadow(68, MENU_Y[i], line);
        }
        if (statusMsg) drawSubTextShadow(68, 137, statusMsg);
    };

    RegisterSetup();

    auto drawHud = [&]() {
        clearText(textVram);
        drawTextShadow(2, 2, "Minecraft: Nintendo DS Edition\nc0.13.0");
        drawTextShadow(2, 172, "Not Licensed, by Frostier71");
        char sel[48];
        snprintf(sel, sizeof(sel), "Selected Block: %s", blockregister[bs].name);
        drawTextShadow(2, 182, sel);
    };
    drawHud();

    fatInitDefault();
    LoadSaveSettings();
    nitroFSInit(NULL);

    soundEnable();

    srand((unsigned int)time(NULL));
    mmInitDefault("nitro:/soundbank.bin");
    mmSetEventHandler(musicEventHandler);
    musicPlayRandom();

    timerStart(0, ClockDivider_1024, TIMER_FREQ_1024(1), timer_handler);

    bool readyaab = true;

    while (ingame) {
        const bool secondTick = spas;
        if (spas) spas = false;
        musicUpdate(secondTick);

        if (cState == STATE::IM) {
            float dummyX = 0.0f, dummyZ = 0.0f;
            input(dummyX, dummyZ);
            if (maa != choaaa) {
                drawMenu();
                maa = choaaa;
            }
        } else if (cState == STATE::GAME) {
            if (readyaaa) {
                if(readyaab) {
                    GenerateWorld(worldtype);
                    readyaab = false;
                }
                clearText(subTextVram);
                drawSubTextShadow(80, 20, "Press Start to\ngo to the menu");
                drawSubTextShadow(2, 2, "Try PSP Edition:D Have fun!");
                readyaaa = false;
            }
            if (hudDirty) {
                drawHud();
                hudDirty = false;
            }
            if(running_p) { vel = 0.104f; } else { vel = 0.08f; }
            float moveX = 0.0f;
            float moveZ = 0.0f;
            input(moveX, moveZ);

            float pHeight = crouch ? 1.5f : 1.8f;
            float pWidth = local_player.width;

            local_player.x += moveX;
            if (checkPlayerCollision(local_player.x, local_player.y, local_player.z, pWidth, pHeight)) {
                local_player.x -= moveX;
            }
            local_player.z += moveZ;
            if (checkPlayerCollision(local_player.x, local_player.y, local_player.z, pWidth, pHeight)) {
                local_player.z -= moveZ;
            }

            local_player.vy -= 0.008f;
            local_player.y += local_player.vy;

            if (checkPlayerCollision(local_player.x, local_player.y, local_player.z, pWidth, pHeight)) {
                if (local_player.vy < 0.0f) {
                    local_player.y = std::ceil(local_player.y);
                    local_player.is_on_ground = true;
                } else if (local_player.vy > 0.0f) {
                    local_player.y -= local_player.vy;
                }
                local_player.vy = 0.0f;
            } else {
                local_player.is_on_ground = false;
            }

            float eyeHeight = pHeight * 0.85f;
            glMatrixMode(GL_MODELVIEW);
            glLoadIdentity();
            glRotatef(-cameraAngleY, 1.0f, 0.0f, 0.0f);
            glRotatef(-cameraAngleX, 0.0f, 1.0f, 0.0f);
            glTranslatef32(
                floattof32(-local_player.x),
                floattof32(-(local_player.y + eyeHeight)),
                floattof32(-local_player.z)
            );

            if (local_player.y <= -32.0f) {
                local_player.y = 32.0f;
                local_player.vy = 0.0f;
                local_player.x = 0.0f;
                local_player.z = 0.0f;
            }

            Renderer_RenderWorld();
        }
        pState = cState;
        swiWaitForVBlank();
    }
    return 0;
}