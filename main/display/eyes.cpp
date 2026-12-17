#include "eyes.hpp"
#include "display.hpp"

#include <cmath>
#include <cstdint>

namespace Eyes {

// ---------------------------------------------------------------------------
//  Рендерер в стиле ANKI Cozmo.
//
//  Каждый глаз — заполненный скруглённый прямоугольник ("сквиркл"),
//  который обрезается двумя веками: верхним и нижним. У каждого века есть
//  три параметра: y (насколько опущено), angle (наклон) и bend (изгиб).
//  Все 21 эмоция — это комбинации этих параметров, как в Cozmo.
//
//  Цвет — ярко-циановый на абсолютно чёрном фоне, края сглажены SDF.
// ---------------------------------------------------------------------------

static constexpr float PI    = 3.14159265358979f;
static constexpr float DEG   = PI / 180.0f;

// Центры глаз на круглом экране 240x240.
static constexpr float CX_L = 84.0f;
static constexpr float CX_R = 156.0f;
static constexpr float CY   = 122.0f;

// Базовый размер глаза (пропорция Cozmo 28x40, скруглённый как «сквиркл»).
static constexpr float BASE_HW = 29.0f;
static constexpr float BASE_HH = 35.0f;
static constexpr float BASE_R  = 19.0f;

// Ярко-циановый цвет эталона (#22E6F0) в RGB565.
static constexpr uint16_t CYAN_RGB565 = 0x273D;

// 65 градаций циана для сглаживания (индекс = alpha * 64).
// Хранится уже в порядке байт для GC9A01 (big-endian RGB565).
static uint16_t s_shade[65];
static bool s_shadeReady = false;

static inline uint16_t wire(uint16_t c)
{
    return static_cast<uint16_t>((c >> 8) | (c << 8));
}

static void buildShade()
{
    const int r5 = (CYAN_RGB565 >> 11) & 0x1F;
    const int g6 = (CYAN_RGB565 >> 5) & 0x3F;
    const int b5 = CYAN_RGB565 & 0x1F;
    for (int i = 0; i <= 64; ++i) {
        const float a = static_cast<float>(i) / 64.0f;
        const int r = static_cast<int>(static_cast<float>(r5) * a + 0.5f);
        const int g = static_cast<int>(static_cast<float>(g6) * a + 0.5f);
        const int b = static_cast<int>(static_cast<float>(b5) * a + 0.5f);
        const uint16_t c = static_cast<uint16_t>((r << 11) | (g << 5) | b);
        s_shade[i] = wire(c);
    }
    s_shadeReady = true;
}

// ---------------------------------------------------------------------------
//  Геометрия глаза
// ---------------------------------------------------------------------------

struct EyeCfg {
    float cx, cy;          // центр глаза в координатах экрана
    float hw, hh, r;       // полуширина, полувысота, радиус скругления
    float ca, sa;          // поворот всего глаза (cos/sin)
    float tanTop;          // наклон верхнего века (dy/dx в локальных осях)
    float tanBot;          // наклон нижнего века
    float topY;            // 0..1 — насколько верхнее веко закрывает сверху
    float botY;            // 0..1 — насколько нижнее веко закрывает снизу
    float topBend;         // изгиб верхнего века
    float botBend;         // изгиб нижнего века
    float ex, ey;          // габариты для bbox
};

// side: -1 — левый глаз, +1 — правый.
// topAngle/botAngle задаются для левого глаза (положительный = внутренний
// угол глаза опускается ниже), для правого зеркалируются автоматически.
static EyeCfg makeEye(int side,
                      float hw = BASE_HW, float hh = BASE_HH, float r = BASE_R,
                      float topY = 0.0f, float topAngle = 0.0f, float topBend = 0.0f,
                      float botY = 0.0f, float botAngle = 0.0f, float botBend = 0.0f,
                      float dx = 0.0f, float dy = 0.0f, float angle = 0.0f)
{
    const float s = static_cast<float>(side);
    EyeCfg e{};
    e.cx = (side < 0 ? CX_L : CX_R) + dx;
    e.cy = CY + dy;
    e.hw = hw;
    e.hh = hh;
    e.r  = fminf(r, fminf(hw, hh));
    const float rad = s * angle * DEG;
    e.ca = cosf(rad);
    e.sa = sinf(rad);
    e.topY    = topY;
    e.botY    = botY;
    e.topBend = topBend;
    e.botBend = botBend;
    e.tanTop  = tanf(s * topAngle * DEG);
    e.tanBot  = tanf(s * botAngle * DEG);
    const float ac = fabsf(e.ca), as = fabsf(e.sa);
    e.ex = e.hw * ac + e.hh * as + 2.0f;
    e.ey = e.hw * as + e.hh * ac + 2.0f;
    return e;
}

// Signed distance до видимой части глаза (отрицательно внутри).
static inline float sdEye(const EyeCfg& e, float px, float py)
{
    const float dx = px - e.cx;
    const float dy = py - e.cy;
    const float lx = dx * e.ca + dy * e.sa;
    const float ly = -dx * e.sa + dy * e.ca;

    // Скруглённый прямоугольник.
    const float qx = fabsf(lx) - (e.hw - e.r);
    const float qy = fabsf(ly) - (e.hh - e.r);
    const float ox = qx > 0.0f ? qx : 0.0f;
    const float oy = qy > 0.0f ? qy : 0.0f;
    const float inner = fminf(fmaxf(qx, qy), 0.0f);
    float d = sqrtf(ox * ox + oy * oy) + inner - e.r;

    float u = lx / e.hw;
    if (u < -1.0f) u = -1.0f;
    if (u > 1.0f) u = 1.0f;
    const float curve = 1.0f - u * u;

    // Верхнее веко: закрывает сверху, видимая часть ниже границы.
    const float yU = -e.hh + 2.0f * e.hh * e.topY + e.tanTop * lx + e.topBend * e.hh * curve;
    const float fU = -(ly - yU);
    if (fU > d) d = fU;

    // Нижнее веко: закрывает снизу, видимая часть выше границы.
    const float yL = e.hh - 2.0f * e.hh * e.botY + e.tanBot * lx - e.botBend * e.hh * curve;
    const float fL = -(yL - ly);
    if (fL > d) d = fL;

    return d;
}

static void drawEye(const EyeCfg& e)
{
    uint16_t* fb = Display::framebuffer();
    if (!fb) return;

    int x0 = static_cast<int>(floorf(e.cx - e.ex - 1.0f));
    int x1 = static_cast<int>(ceilf(e.cx + e.ex + 1.0f));
    int y0 = static_cast<int>(floorf(e.cy - e.ey - 1.0f));
    int y1 = static_cast<int>(ceilf(e.cy + e.ey + 1.0f));
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > Display::WIDTH - 1)  x1 = Display::WIDTH - 1;
    if (y1 > Display::HEIGHT - 1) y1 = Display::HEIGHT - 1;

    for (int y = y0; y <= y1; ++y) {
        uint16_t* row = fb + y * Display::WIDTH;
        const float fy = static_cast<float>(y) + 0.5f;
        for (int x = x0; x <= x1; ++x) {
            const float d = sdEye(e, static_cast<float>(x) + 0.5f, fy);
            if (d >= 0.5f) continue;
            float alpha = 0.5f - d;
            if (alpha > 1.0f) alpha = 1.0f;
            if (alpha <= 0.0f) continue;
            int idx = static_cast<int>(alpha * 64.0f + 0.5f);
            if (idx > 64) idx = 64;
            if (idx > 0) row[x] = s_shade[idx];
        }
    }
}

// ---------------------------------------------------------------------------
//  Состояние и анимация
// ---------------------------------------------------------------------------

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
    buildShade();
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

    if (!s.blinking && now_ms >= s.nextBlink) {
        s.blinking = true;
        s.blinkStart = now_ms;
        s.nextBlink = now_ms + 2800 + (now_ms % 2500);
    }
    if (s.blinking && now_ms - s.blinkStart > 150) s.blinking = false;
}

// ---------------------------------------------------------------------------
//  Эмоции (1-в-1 с эталонной таблицей Cozmo)
// ---------------------------------------------------------------------------

// Собирает пару симметричных глаз.
static void pair(EyeCfg& L, EyeCfg& R,
                 float hw, float hh, float r,
                 float topY, float topAngle, float topBend,
                 float botY, float botAngle, float botBend,
                 float dx, float dy)
{
    L = makeEye(-1, hw, hh, r, topY, topAngle, topBend, botY, botAngle, botBend, dx, dy);
    R = makeEye(+1, hw, hh, r, topY, topAngle, topBend, botY, botAngle, botBend, dx, dy);
}

static void makeFace(Emotion e, EyeCfg& L, EyeCfg& R)
{
    switch (e) {
        case Emotion::Neutral:
        case Emotion::Listening:
        case Emotion::Speaking:
        default:
            // Два крупных вертикальных скруглённых прямоугольника.
            pair(L, R, BASE_HW, BASE_HH, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
            break;

        case Emotion::SquintUp:
            // Тонкие горизонтальные щёлочки чуть выше центра.
            pair(L, R, BASE_HW, BASE_HH, 17.0f, 0.42f, 0.0f, 0.0f, 0.43f, 0.0f, 0.0f, 0.0f, -7.0f);
            break;

        case Emotion::SquintDown:
            // Тонкие горизонтальные щёлочки чуть ниже центра.
            pair(L, R, BASE_HW, BASE_HH, 17.0f, 0.43f, 0.0f, 0.0f, 0.42f, 0.0f, 0.0f, 0.0f, 7.0f);
            break;

        case Emotion::Happy:
            // Две невысокие округлые «шапочки» с вырезом-дугой снизу.
            pair(L, R, 31.0f, 35.0f, 30.0f, 0.04f, 0.0f, 0.0f, 0.26f, 0.0f, 0.40f, 0.0f, 5.0f);
            break;

        case Emotion::Rejoicing:
            // Две высокие дуги «∩» (закрытые счастливые глаза).
            pair(L, R, 29.0f, 36.0f, 25.0f, 0.0f, 0.0f, 0.0f, 0.04f, 0.0f, 1.05f, 0.0f, -3.0f);
            break;

        case Emotion::SadDown:
            // Грустный, смотрит вниз: внутренние углы подняты, глаза опущены.
            pair(L, R, BASE_HW, BASE_HH, 21.0f, 0.42f, 18.0f, 0.0f, 0.10f, 0.0f, 0.0f, 0.0f, 7.0f);
            break;

        case Emotion::SadAtYou:
            // Грустный, смотрит на вас: приподнятые «просящие» глаза.
            pair(L, R, 28.0f, 37.0f, 22.0f, 0.10f, 22.0f, 0.0f, 0.26f, 0.0f, 0.0f, 2.0f, -4.0f);
            break;

        case Emotion::Worried:
            // Большие вертикальные скруглённые прямоугольники ближе друг к другу.
            pair(L, R, 31.0f, 38.0f, 23.0f, 0.10f, 10.0f, 0.0f, 0.04f, 0.0f, 0.0f, 2.0f, 0.0f);
            break;

        case Emotion::Focused:
            // Две наклонённые внутрь-вниз горизонтальные плашки.
            pair(L, R, 29.0f, 30.0f, 18.0f, 0.33f, -6.0f, 0.0f, 0.33f, -6.0f, 0.0f, 0.0f, 0.0f);
            break;

        case Emotion::Irritated:
            // Асимметрия: левый глаз — приземистый блок, правый — тонкая плашка.
            L = makeEye(-1, 29.0f, 32.0f, 21.0f, 0.22f, 0.0f, 0.0f, 0.22f, 0.0f, 0.0f, 0.0f, 2.0f);
            R = makeEye(+1, 28.0f, 30.0f, 16.0f, 0.44f, 0.0f, 0.0f, 0.40f, 0.0f, 0.0f, 0.0f, 2.0f);
            break;

        case Emotion::Surprised:
            // Два больших округлых вертикальных блока.
            pair(L, R, 32.0f, 39.0f, 24.0f, 0.02f, 0.0f, 0.0f, 0.02f, 0.0f, 0.0f, 2.0f, 0.0f);
            break;

        case Emotion::Skeptical:
            // Левый глаз больше, правый меньше и ниже.
            L = makeEye(-1, 30.0f, 36.0f, 22.0f, 0.08f, 6.0f, 0.0f, 0.05f, 0.0f, 0.0f, 0.0f, 0.0f);
            R = makeEye(+1, 23.0f, 26.0f, 16.0f, 0.18f, -14.0f, 0.0f, 0.10f, 0.0f, 0.0f, 3.0f, 5.0f);
            break;

        case Emotion::Bored:
            // Полуопущенные веки: плоский верх, скруглённый низ.
            pair(L, R, 30.0f, 34.0f, 22.0f, 0.40f, 0.0f, 0.0f, 0.04f, 0.0f, 0.0f, 0.0f, 2.0f);
            break;

        case Emotion::Unimpressed:
            // Две короткие горизонтальные пилюли.
            pair(L, R, 27.0f, 19.0f, 15.0f, 0.22f, 0.0f, 0.0f, 0.22f, 0.0f, 0.0f, 0.0f, 2.0f);
            break;

        case Emotion::Sleepy:
            // Сонные, провисающие наружу глаза.
            pair(L, R, 29.0f, 34.0f, 20.0f, 0.42f, 12.0f, 0.0f, 0.26f, 0.0f, 0.0f, 0.0f, 3.0f);
            break;

        case Emotion::Suspicious:
            // Прищуренные глаза, чуть сведённые к переносице.
            pair(L, R, 29.0f, 32.0f, 19.0f, 0.34f, -8.0f, 0.0f, 0.30f, 0.0f, 0.0f, 0.0f, 1.0f);
            break;

        case Emotion::LookingSide:
            // Взгляд искоса: оба глаза сдвинуты влево и прищурены.
            pair(L, R, 29.0f, 34.0f, 20.0f, 0.16f, 4.0f, 0.0f, 0.24f, 0.0f, 0.0f, -14.0f, 0.0f);
            break;

        case Emotion::Angry:
            // Скошенные к переносице толстые клинья «\ /».
            pair(L, R, 30.0f, 34.0f, 15.0f, 0.46f, -26.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 2.0f);
            break;

        case Emotion::Furious:
            // Увеличенные злые глаза с более сильным наклоном.
            pair(L, R, 32.0f, 38.0f, 15.0f, 0.50f, -30.0f, 0.0f, 0.04f, 0.0f, 0.0f, 2.0f, 2.0f);
            break;

        case Emotion::Scared:
            // Узкие вытянутые вверх глаза, внутренние углы чуть подняты.
            pair(L, R, 27.0f, 38.0f, 23.0f, 0.08f, 8.0f, 0.0f, 0.16f, 0.0f, 0.0f, 2.0f, -2.0f);
            break;

        case Emotion::Fear:
            // Самые большие глаза, внутренние углы сильно подняты.
            pair(L, R, 33.0f, 42.0f, 26.0f, 0.20f, 22.0f, 0.0f, 0.08f, 0.0f, 0.0f, 3.0f, 0.0f);
            break;

        case Emotion::Blink:
            pair(L, R, BASE_HW, BASE_HH, 17.0f, 0.46f, 0.0f, 0.0f, 0.46f, 0.0f, 0.0f, 0.0f, 0.0f);
            break;
    }
}

static bool canBlink(Emotion e)
{
    switch (e) {
        case Emotion::Neutral:
        case Emotion::Worried:
        case Emotion::Focused:
        case Emotion::Surprised:
        case Emotion::Skeptical:
        case Emotion::Unimpressed:
        case Emotion::Scared:
        case Emotion::Fear:
        case Emotion::Listening:
        case Emotion::Speaking:
            return true;
        default:
            return false;
    }
}

static float currentLid(uint32_t now_ms)
{
    if (s.blinking) {
        uint32_t t = now_ms - s.blinkStart;
        return t < 75 ? t / 75.0f : (150 - t) / 75.0f;
    }
    return 0.0f;
}

// Плавно закрывает веки при моргании.
static void applyBlink(EyeCfg& L, EyeCfg& R, float lid)
{
    if (lid <= 0.0f) return;
    if (lid > 1.0f) lid = 1.0f;
    EyeCfg* eyes[2] = {&L, &R};
    for (EyeCfg* e : eyes) {
        e->topY += (0.46f - e->topY) * lid;
        e->botY += (0.46f - e->botY) * lid;
        e->topBend *= (1.0f - lid);
        e->botBend *= (1.0f - lid);
        e->tanTop *= (1.0f - lid);
        e->tanBot *= (1.0f - lid);
    }
}

void render()
{
    if (!Display::framebuffer()) return;
    if (!s_shadeReady) buildShade();

    Display::clear(0x0000);

    const float dx = s.lookX * 5.0f;
    const float dy = s.lookY * 5.0f;
    const float lid = currentLid(s.lastMs);

    EyeCfg L{}, R{};
    makeFace(s.cur, L, R);

    if (s.cur != Emotion::Blink && canBlink(s.cur)) {
        applyBlink(L, R, lid);
    }

    L.cx += dx; L.cy += dy;
    R.cx += dx; R.cy += dy;

    drawEye(L);
    drawEye(R);
}

} // namespace Eyes
