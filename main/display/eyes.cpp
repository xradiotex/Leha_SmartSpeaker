#include "eyes.hpp"
#include "display.hpp"

#include <cmath>
#include <cstdint>

namespace Eyes {

// --- Цвета RGB565 ---
static constexpr uint16_t BLACK  = 0x0000;
static constexpr uint16_t WHITE  = 0xFFFF;
static constexpr uint16_t PUPIL  = 0x0510;   // тёмно-синий «зрачок»
static constexpr uint16_t GLINT  = 0xFFFF;
static constexpr uint16_t PINK   = 0xF81F;
static constexpr uint16_t PINK_D = 0xC018;

struct State {
    Emotion cur      = Emotion::Neutral;
    Emotion prev     = Emotion::Neutral;
    uint32_t morph   = 100;      // 0..100 — плавный переход между эмоциями
    uint32_t lastMs  = 0;
    uint32_t nextBlink = 3000;
    uint32_t blinkStart = 0;
    float lookX = 0.0f, lookY = 0.0f;
    float lookTargetX = 0.0f, lookTargetY = 0.0f;
    bool blinking = false;
};

static State s;

void init()
{
    s = State{};
    s.nextBlink = 2500;
}

void setEmotion(Emotion e)
{
    if (e == s.cur) return;
    s.prev = s.cur;
    s.cur = e;
    s.morph = 0;
}

Emotion emotion() { return s.cur; }

void setLook(float x, float y)
{
    s.lookTargetX = x < -1 ? -1 : (x > 1 ? 1 : x);
    s.lookTargetY = y < -1 ? -1 : (y > 1 ? 1 : y);
}

void blink()
{
    s.blinking = true;
    s.blinkStart = s.lastMs ? s.lastMs : 1;
}

// ================= Примитивы =================
static inline void px(int x, int y, uint16_t c)
{
    if (x < 0 || y < 0 || x >= Display::WIDTH || y >= Display::HEIGHT) return;
    Display::framebuffer()[y * Display::WIDTH + x] = c;
}

static void fillRect(int x, int y, int w, int h, uint16_t c)
{
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx) px(xx, yy, c);
}

static void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c)
{
    if (w < 2 * r) r = w / 2;
    if (h < 2 * r) r = h / 2;
    for (int yy = 0; yy < h; ++yy) {
        int dx = 0;
        int dy = yy < r ? (r - yy) : (yy >= h - r ? (yy - (h - r - 1)) : 0);
        if (yy < r) dx = static_cast<int>(std::sqrt(static_cast<float>(r * r - dy * dy))) - r;
        else if (yy >= h - r) dx = static_cast<int>(std::sqrt(static_cast<float>(r * r - dy * dy))) - r;
        int x0 = x + (yy < r || yy >= h - r ? -dx : 0);
        int x1 = x + w + (yy < r || yy >= h - r ? dx : 0);
        for (int xx = x0; xx < x1; ++xx) px(xx, y + yy, c);
    }
}

static void fillCircle(int cx, int cy, int r, uint16_t c)
{
    int r2 = r * r;
    for (int yy = -r; yy <= r; ++yy) {
        int dx = static_cast<int>(std::sqrt(static_cast<float>(r2 - yy * yy)));
        for (int xx = -dx; xx <= dx; ++xx) px(cx + xx, cy + yy, c);
    }
}

static void line(int x0, int y0, int x1, int y1, int thick, uint16_t c)
{
    const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        fillRect(x0 - thick / 2, y0 - thick / 2, thick, thick, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void curve(int cx, int cy, int halfW, bool archUp, int thickness, uint16_t c)
{
    for (int dx = -halfW; dx <= halfW; ++dx) {
        float t = static_cast<float>(dx) / halfW;
        int yy = archUp
            ? cy + static_cast<int>(22.0f * t * t) - 22
            : cy - static_cast<int>(22.0f * t * t) + 22;
        fillRect(cx + dx, yy - thickness / 2, 1, thickness, c);
    }
}

static void fillHeart(int cx, int cy, int scale, uint16_t c)
{
    const int r = 11 * scale / 10;
    fillCircle(cx - r / 2, cy - r / 2, r, c);
    fillCircle(cx + r / 2, cy - r / 2, r, c);
    for (int i = 0; i <= 14 * scale / 10; ++i) {
        int half = i / 2;
        fillRect(cx - half, cy + i - r / 2, 2 * half + 1, 1, c);
    }
}

// ================= Отрисовка глаза =================
struct EyeGeom { int cx, cy, w, h, r, pr; };

static EyeGeom geomFor(Emotion e)
{
    switch (e) {
        case Emotion::Surprised: return {80, 122, 78, 112, 34, 27};
        case Emotion::Sleepy:    return {80, 126, 66, 92, 26, 21};
        default:                 return {80, 124, 66, 94, 26, 22};
    }
}

static void drawPupil(int cx, int cy, int r, float lx, float ly)
{
    int px_ = cx + static_cast<int>(lx * 14.0f);
    int py_ = cy + static_cast<int>(ly * 14.0f);
    fillCircle(px_, py_, r, PUPIL);
    fillCircle(px_ - r / 3, py_ - r / 3, 5, GLINT);
}

static void drawEye(int cx, int cy, Emotion e, float lx, float ly,
                    float lid, uint32_t morph)
{
    const EyeGeom g = geomFor(e);
    cx = g.cx + (cx - 80); // сохраняем смещение для правого глаза

    switch (e) {
        case Emotion::Happy: {
            curve(cx, cy, g.w / 2, true, 9, WHITE);
            return;
        }
        case Emotion::Sad: {
            curve(cx, cy + 6, g.w / 2, false, 9, WHITE);
            return;
        }
        case Emotion::Love: {
            fillHeart(cx, cy, 10, PINK);
            fillCircle(cx - 5, cy - 7, 3, PINK_D);
            return;
        }
        default: break;
    }

    // Белый «глаз»
    fillRoundRect(cx - g.w / 2, cy - g.h / 2, g.w, g.h, g.r, WHITE);

    // Зрачок (смотрит в точку look, добавляем лёгкое «дыхание»)
    drawPupil(cx, cy, g.pr, lx, ly);

    // Веко: 0 — открыт, 1 — закрыт
    if (lid > 0.01f) {
        int cover = static_cast<int>(g.h * lid);
        fillRect(cx - g.w / 2 - 2, cy - g.h / 2 - 2, g.w + 4, cover, BLACK);
        // ресничка-линия по краю века
        if (lid < 0.99f)
            fillRect(cx - g.w / 2, cy - g.h / 2 + cover, g.w, 3, 0x1082);
    }

    // Брови для гнева / грусти
    if (e == Emotion::Angry) {
        bool left = cx < 120;
        if (left) line(cx - 30, cy - 62, cx + 28, cy - 44, 6, WHITE);
        else      line(cx + 30, cy - 62, cx - 28, cy - 44, 6, WHITE);
    } else if (e == Emotion::Sad) {
        bool left = cx < 120;
        if (left) line(cx - 30, cy - 48, cx + 28, cy - 66, 6, WHITE);
        else      line(cx + 30, cy - 48, cx - 28, cy - 66, 6, WHITE);
    } else if (e == Emotion::Listening) {
        bool left = cx < 120;
        if (left) line(cx - 28, cy - 60, cx + 26, cy - 64, 5, WHITE);
    }

    (void)morph; // плавный морфинг можно добавить на основе s.prev
}

void tick(uint32_t now_ms)
{
    if (s.lastMs == 0) s.lastMs = now_ms;
    const uint32_t dt = now_ms - s.lastMs;
    s.lastMs = now_ms;

    if (s.morph < 100) s.morph = s.morph + dt / 4 > 100 ? 100 : s.morph + dt / 4;

    // Плавный взгляд
    const float k = 0.12f;
    s.lookX += (s.lookTargetX - s.lookX) * k;
    s.lookY += (s.lookTargetY - s.lookY) * k;

    // Случайные «взгляды» влево-вправо, когда мы просто слушаем
    if (s.cur == Emotion::Neutral || s.cur == Emotion::Listening) {
        if (now_ms % 7000 < 20) {
            s.lookTargetX = ((now_ms / 7000) % 2) ? 0.45f : -0.45f;
            s.lookTargetY = -0.1f;
        }
    }

    // Мигание
    if (!s.blinking && now_ms >= s.nextBlink) {
        s.blinking = true;
        s.blinkStart = now_ms;
        s.nextBlink = now_ms + 2800 + (now_ms % 2500);
    }
    if (s.blinking && now_ms - s.blinkStart > 150) s.blinking = false;
}

static float currentLid(uint32_t now_ms)
{
    if (s.blinking) {
        uint32_t t = now_ms - s.blinkStart;
        return t < 75 ? t / 75.0f : (150 - t) / 75.0f;
    }
    if (s.cur == Emotion::Sleepy) return 0.55f + 0.05f * std::sin(now_ms / 700.0f);
    if (s.cur == Emotion::Happy)  return 0.0f;
    return 0.0f;
}

void render()
{
    uint16_t* fb = Display::framebuffer();
    if (!fb) return;

    // Чёрный фон
    Display::clear(BLACK);

    const uint32_t now = s.lastMs;
    const float lid = currentLid(now);

    // Дыхание: зрачки чуть двигаются по вертикали
    const float breath = 0.06f * std::sin(now / 900.0f);
    const float lx = s.lookX;
    const float ly = s.lookY + breath;

    drawEye(80,  124, s.cur, lx, ly, lid, s.morph);
    drawEye(160, 124, s.cur, lx, ly, lid, s.morph);

    // «Рот»-индикатор для режимов прослушивания/речи (как у Cozmo — звуковая дорожка)
    if (s.cur == Emotion::Listening || s.cur == Emotion::Speaking) {
        int bars = s.cur == Emotion::Speaking ? 7 : 4;
        for (int i = 0; i < bars; ++i) {
            int h = 4 + ((now / 90 + i * 3) % 9);
            fillRect(96 + i * 7, 205 - h, 4, h, 0x1082);
        }
    }

    // Тонкая рамка по кругу (опционально, задаёт «глазной» стиль)
    // оставляем чистый чёрный фон, как просили
}

} // namespace Eyes
