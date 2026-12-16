#include "eyes.hpp"
#include "display.hpp"

#include <cmath>
#include <cstdint>

namespace Eyes {

// Циан на чёрном — как на эталонной картинке.
static constexpr uint16_t CYAN   = 0x07FF;
static constexpr uint16_t CYAN_D = 0x0455;
static constexpr uint16_t BLACK  = 0x0000;

static constexpr int CX_L = 80;
static constexpr int CX_R = 160;
static constexpr int CY   = 124;

struct State {
    Emotion cur = Emotion::Neutral;
    uint32_t lastMs = 0;
    uint32_t nextBlink = 3000;
    uint32_t blinkStart = 0;
    float lookX = 0, lookY = 0;
    float lookTargetX = 0, lookTargetY = 0;
    bool blinking = false;
};

static State s;

void init()
{
    s = State{};
    s.nextBlink = 2500;
}

void setEmotion(Emotion e) { s.cur = e; }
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

void tick(uint32_t now_ms)
{
    if (s.lastMs == 0) s.lastMs = now_ms;
    s.lastMs = now_ms;

    const float k = 0.12f;
    s.lookX += (s.lookTargetX - s.lookX) * k;
    s.lookY += (s.lookTargetY - s.lookY) * k;

    if ((s.cur == Emotion::Neutral || s.cur == Emotion::Listening) && now_ms % 7000 < 20) {
        s.lookTargetX = ((now_ms / 7000) % 2) ? 0.4f : -0.4f;
    }

    if (!s.blinking && now_ms >= s.nextBlink) {
        s.blinking = true;
        s.blinkStart = now_ms;
        s.nextBlink = now_ms + 2800 + (now_ms % 2500);
    }
    if (s.blinking && now_ms - s.blinkStart > 150) s.blinking = false;
}

// ============================ Примитивы ============================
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
        if (yy < r) {
            int dy = r - yy;
            dx = static_cast<int>(std::sqrt(static_cast<float>(r * r - dy * dy))) - r;
        } else if (yy >= h - r) {
            int dy = yy - (h - r - 1);
            dx = static_cast<int>(std::sqrt(static_cast<float>(r * r - dy * dy))) - r;
        }
        int x0 = x + (dx < 0 ? -dx : 0);
        int x1 = x + w + dx;
        for (int xx = x0; xx < x1; ++xx) px(xx, y + yy, c);
    }
}

static void fillCircle(int cx, int cy, int r, uint16_t c)
{
    for (int yy = -r; yy <= r; ++yy) {
        int dx = static_cast<int>(std::sqrt(static_cast<float>(r * r - yy * yy)));
        for (int xx = -dx; xx <= dx; ++xx) px(cx + xx, cy + yy, c);
    }
}

static void ring(int cx, int cy, int r, int thick, uint16_t c)
{
    fillCircle(cx, cy, r, c);
    fillCircle(cx, cy, r - thick, BLACK);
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

// Дуга: up=true — «∩», up=false — «∪».
static void curveAmp(int cx, int cy, int halfW, int amp, bool up, int thick, uint16_t c)
{
    for (int dx = -halfW; dx <= halfW; ++dx) {
        float t = static_cast<float>(dx) / halfW;
        int yy = up ? (cy - static_cast<int>(amp * (1.0f - t * t)))
                    : (cy + static_cast<int>(amp * (1.0f - t * t)));
        fillRect(cx + dx, yy - thick / 2, 1, thick, c);
    }
}

static void openEye(int cx, int w, int h, int r, int sx, int sy)
{
    fillRoundRect(cx - w / 2 + sx, CY - h / 2 + sy, w, h, r, CYAN);
}

static void bar(int cx, int w, int h, int yOff, int sx = 0)
{
    fillRect(cx - w / 2 + sx, CY + yOff - h / 2, w, h, CYAN);
}

// Наклонная линия с зеркалированием для правого глаза.
static void slant(int cx, int x0, int y0, int x1, int y1, int thick)
{
    if (cx == CX_L) line(cx + x0, CY + y0, cx + x1, CY + y1, thick, CYAN);
    else            line(cx - x0, CY + y0, cx - x1, CY + y1, thick, CYAN);
}

// ============================ Отрисовка ============================
static void drawOne(Emotion e, int cx, float lx, float ly, float lid)
{
    const int sx = static_cast<int>(lx * 6.0f);
    const int sy = static_cast<int>(ly * 5.0f);

    // Моргание: сплющиваем любое «открытое» состояние в линию.
    if (lid > 0.55f && e != Emotion::SquintUp && e != Emotion::SquintDown) {
        bar(cx, 56, 8, 0, sx);
        return;
    }

    switch (e) {
        case Emotion::Neutral:
            openEye(cx, 36, 48, 14, sx, sy);
            break;
        case Emotion::SquintUp:
            fillRect(cx - 38, 110, 76, 8, CYAN);
            break;
        case Emotion::Happy:
            curveAmp(cx, CY + 2, 28, 18, true, 11, CYAN);
            break;
        case Emotion::Rejoicing:
            curveAmp(cx, CY - 2, 26, 14, true, 7, CYAN);
            break;
        case Emotion::SquintDown:
            fillRect(cx - 38, 138, 76, 8, CYAN);
            break;
        case Emotion::SadDown:
            curveAmp(cx, CY + 10, 27, 14, false, 10, CYAN);
            break;
        case Emotion::SadAtYou:
            slant(cx, -27, -12, 27, 8, 10);
            break;
        case Emotion::Worried:
            if (cx == CX_L) bar(cx, 54, 10, -4, sx);
            else curveAmp(cx, CY + 6, 27, 12, false, 10, CYAN);
            break;
        case Emotion::Focused:
            bar(cx, 52, 10, 0, sx);
            break;
        case Emotion::Irritated:
            slant(cx, -26, -8, 26, 3, 6);
            break;
        case Emotion::Surprised:
            fillCircle(cx + sx, CY + sy, 26, CYAN);
            break;
        case Emotion::Skeptical:
            if (cx == CX_L) openEye(cx, 38, 44, 14, sx, sy);
            else bar(cx + sx, 34, 24, 8);
            break;
        case Emotion::Bored:
            curveAmp(cx, CY + 6, 26, 6, false, 8, CYAN);
            break;
        case Emotion::Unimpressed:
            bar(cx, 34, 7, 12, sx);
            break;
        case Emotion::Sleepy:
            curveAmp(cx, CY + 8, 27, 8, false, 9, CYAN);
            break;
        case Emotion::Suspicious:
            if (cx == CX_L) openEye(cx, 40, 48, 15, sx, sy);
            else fillRoundRect(cx - 10 + sx, CY + 2, 20, 22, 8, CYAN);
            break;
        case Emotion::LookingSide:
            openEye(cx, 36, 48, 14, sx + 14, sy);
            break;
        case Emotion::Angry:
            slant(cx, -27, -14, 27, 7, 12);
            break;
        case Emotion::Furious:
            slant(cx, -28, -18, 28, 11, 16);
            break;
        case Emotion::Scared:
            openEye(cx, 34, 52, 16, sx, sy - 4);
            break;
        case Emotion::Fear:
            ring(cx + sx, CY + sy, 24, 8, CYAN);
            break;
        case Emotion::Listening:
        case Emotion::Speaking:
        default:
            openEye(cx, 36, 48, 14, sx, sy);
            break;
    }
}

static float currentLid(uint32_t now_ms)
{
    if (s.blinking) {
        uint32_t t = now_ms - s.blinkStart;
        return t < 75 ? t / 75.0f : (150 - t) / 75.0f;
    }
    if (s.cur == Emotion::Sleepy) return 0.6f;
    return 0.0f;
}

void render()
{
    if (!Display::framebuffer()) return;
    Display::clear(BLACK);

    const float lid = currentLid(s.lastMs);
    drawOne(s.cur, CX_L, s.lookX, s.lookY, lid);
    drawOne(s.cur, CX_R, s.lookX, s.lookY, lid);

    // Индикатор активности для ассистента.
    if (s.cur == Emotion::Listening || s.cur == Emotion::Speaking) {
        const int bars = s.cur == Emotion::Speaking ? 7 : 4;
        for (int i = 0; i < bars; ++i) {
            int h = 4 + ((s.lastMs / 90 + i * 3) % 9);
            fillRect(96 + i * 7, 205 - h, 4, h, CYAN_D);
        }
    }
}

} // namespace Eyes
