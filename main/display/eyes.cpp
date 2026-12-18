#include "eyes.hpp"
#include "display.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace Eyes {

// ---------------------------------------------------------------------------
//  ANKI Cozmo procedural face, версия 2.0.
//
//  Каждый глаз — заполненный скруглённый прямоугольник ("сквиркл"),
//  который обрезается двумя веками: верхним и нижним. У каждого века есть
//  три параметра: y (насколько опущено), angle (наклон) и bend (изгиб).
//  v2 добавляет ключевые кадры (как ProceduralFaceKeyFrame в анимациях Cozmo):
//  масштаб/сдвиг/наклон лица, движение взгляда, моргание, подмигивание и
//  поворот глаз. 80 анимаций по 3 секунды сгенерированы tools/gen_eyes_anim.py.
// ---------------------------------------------------------------------------

#include "eyes_anim_data.inc"

static constexpr float PI = 3.14159265358979f;
static constexpr float DEG = PI / 180.0f;

// Центры глаз и ось лица на круглом экране 240x240.
static constexpr float CX_L = 84.0f;
static constexpr float CX_R = 156.0f;
static constexpr float CY = 122.0f;
static constexpr float FACE_X = 120.0f;
static constexpr float FACE_Y = 122.0f;
static constexpr float CLOSE_Y = 0.47f;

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
//  Геометрия глаза и отрисовка
// ---------------------------------------------------------------------------

struct EyeCfg {
    float cx, cy;
    float hw, hh, r;
    float ca, sa;
    float tanTop, tanBot;
    float topY, botY;
    float topBend, botBend;
    float ex, ey;
};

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

    // Верхнее веко.
    const float yU = -e.hh + 2.0f * e.hh * e.topY + e.tanTop * lx + e.topBend * e.hh * curve;
    const float fU = -(ly - yU);
    if (fU > d) d = fU;

    // Нижнее веко.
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
//  Ключевой кадр -> поза -> EyeCfg
// ---------------------------------------------------------------------------

struct PoseEye {
    float cx, cy, hw, hh, r, ang;
    float topY, topAng, topBend;
    float botY, botAng, botBend;
};

static inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

static inline float lerpF(float a, float b, float u)
{
    return a + (b - a) * u;
}

static void expandEye(const AnimData::ExprEye& base, float nomX,
                      const AnimData::AnimKey& k, float spin, float wink,
                      PoseEye& out)
{
    const float rad = k.fang * DEG;
    const float c = cosf(rad);
    const float s = sinf(rad);

    const float ox = (nomX + base.dx - FACE_X) * k.fsx + k.fx + k.lookX;
    const float oy = (CY + base.dy - FACE_Y) * k.fsy + k.fy + k.lookY;
    out.cx = FACE_X + ox * c - oy * s;
    out.cy = FACE_Y + ox * s + oy * c;
    out.hw = base.hw * k.fsx;
    out.hh = base.hh * k.fsy;
    const float sm = k.fsx < k.fsy ? k.fsx : k.fsy;
    out.r = base.r * sm;
    out.ang = base.ang + k.fang + spin;

    const float b = clamp01(k.blink + wink);
    out.topY = lerpF(base.topY, CLOSE_Y, b);
    out.botY = lerpF(base.botY, CLOSE_Y, b);
    out.topAng = base.topAng * (1.0f - b);
    out.botAng = base.botAng * (1.0f - b);
    out.topBend = base.topBend * (1.0f - b);
    out.botBend = base.botBend * (1.0f - b);
}

static void expandKey(const AnimData::AnimKey& k, PoseEye out[2])
{
    const uint8_t ei = k.expr < AnimData::kExprCount ? k.expr : AnimData::kExpr_Neutral;
    const AnimData::Expr& ex = AnimData::kExprs[ei];
    expandEye(ex.eye[0], CX_L, k, k.spinL, k.winkL, out[0]);
    expandEye(ex.eye[1], CX_R, k, k.spinR, k.winkR, out[1]);
}

static void lerpPose(const PoseEye& a, const PoseEye& b, float u, PoseEye& o)
{
    o.cx = lerpF(a.cx, b.cx, u);
    o.cy = lerpF(a.cy, b.cy, u);
    o.hw = lerpF(a.hw, b.hw, u);
    o.hh = lerpF(a.hh, b.hh, u);
    o.r = lerpF(a.r, b.r, u);
    o.ang = lerpF(a.ang, b.ang, u);
    o.topY = lerpF(a.topY, b.topY, u);
    o.topAng = lerpF(a.topAng, b.topAng, u);
    o.topBend = lerpF(a.topBend, b.topBend, u);
    o.botY = lerpF(a.botY, b.botY, u);
    o.botAng = lerpF(a.botAng, b.botAng, u);
    o.botBend = lerpF(a.botBend, b.botBend, u);
}

static EyeCfg toCfg(const PoseEye& p)
{
    EyeCfg e{};
    e.cx = p.cx;
    e.cy = p.cy;
    e.hw = p.hw;
    e.hh = p.hh;
    float r = p.r;
    if (r > e.hw) r = e.hw;
    if (r > e.hh) r = e.hh;
    e.r = r;

    const float rad = p.ang * DEG;
    e.ca = cosf(rad);
    e.sa = sinf(rad);
    e.tanTop = tanf(p.topAng * DEG);
    e.tanBot = tanf(p.botAng * DEG);
    e.topY = p.topY;
    e.botY = p.botY;
    e.topBend = p.topBend;
    e.botBend = p.botBend;

    const float ac = fabsf(e.ca), as = fabsf(e.sa);
    e.ex = e.hw * ac + e.hh * as + 2.0f;
    e.ey = e.hw * as + e.hh * ac + 2.0f;
    return e;
}

// ---------------------------------------------------------------------------
//  Состояние и API
// ---------------------------------------------------------------------------

struct State {
    bool animMode = false;
    bool animFresh = false;
    uint8_t anim = 0;
    uint32_t animStartMs = 0;
    uint8_t expr = AnimData::kExpr_Neutral;
    Emotion cur = Emotion::Neutral;
    uint32_t lastMs = 0;
    uint32_t nextBlink = 3000;
    uint32_t blinkStart = 0;
    bool blinking = false;
    float lookX = 0.0f, lookY = 0.0f;
    float lookTargetX = 0.0f, lookTargetY = 0.0f;
};

static State s;

static uint8_t exprFor(Emotion e)
{
    switch (e) {
        case Emotion::Neutral:      return AnimData::kExpr_Neutral;
        case Emotion::SquintUp:     return AnimData::kExpr_SquintUp;
        case Emotion::Happy:        return AnimData::kExpr_Happy;
        case Emotion::Rejoicing:    return AnimData::kExpr_Rejoicing;
        case Emotion::SquintDown:   return AnimData::kExpr_SquintDown;
        case Emotion::SadDown:      return AnimData::kExpr_SadDown;
        case Emotion::SadAtYou:     return AnimData::kExpr_SadAtYou;
        case Emotion::Worried:      return AnimData::kExpr_Worried;
        case Emotion::Focused:      return AnimData::kExpr_Focused;
        case Emotion::Irritated:    return AnimData::kExpr_Irritated;
        case Emotion::Surprised:    return AnimData::kExpr_Surprised;
        case Emotion::Skeptical:    return AnimData::kExpr_Skeptical;
        case Emotion::Bored:        return AnimData::kExpr_Bored;
        case Emotion::Unimpressed:  return AnimData::kExpr_Unimpressed;
        case Emotion::Sleepy:       return AnimData::kExpr_Sleepy;
        case Emotion::Suspicious:   return AnimData::kExpr_Suspicious;
        case Emotion::LookingSide:  return AnimData::kExpr_LookingSide;
        case Emotion::Angry:        return AnimData::kExpr_Angry;
        case Emotion::Furious:      return AnimData::kExpr_Furious;
        case Emotion::Scared:       return AnimData::kExpr_Scared;
        case Emotion::Fear:         return AnimData::kExpr_Fear;
        case Emotion::Listening:    return AnimData::kExpr_Neutral;
        case Emotion::Speaking:     return AnimData::kExpr_Neutral;
        case Emotion::Blink:        return AnimData::kExpr_Asleep;
    }
    return AnimData::kExpr_Neutral;
}

void init()
{
    s = State{};
    s.expr = AnimData::kExpr_Neutral;
    s.nextBlink = 2500;
    buildShade();
}

void setEmotion(Emotion e)
{
    s.cur = e;
    s.expr = exprFor(e);
    s.animMode = false;
    s.animFresh = false;
}

Emotion emotion() { return s.cur; }

void setAnimation(uint8_t index)
{
    if (index >= AnimData::kAnimCount) return;
    s.anim = index;
    s.animMode = true;
    s.animFresh = true;
    s.blinking = false;
}

uint8_t animation() { return s.anim; }
uint8_t animationCount() { return AnimData::kAnimCount; }

const char* animationName(uint8_t index)
{
    if (index >= AnimData::kAnimCount) return "";
    return AnimData::kAnims[index].name;
}

uint8_t findAnimation(const char* name)
{
    if (!name) return 255;
    for (uint8_t i = 0; i < AnimData::kAnimCount; ++i) {
        if (std::strcmp(AnimData::kAnims[i].name, name) == 0) return i;
    }
    return 255;
}

void setLook(float x, float y)
{
    s.lookTargetX = x < -1.0f ? -1.0f : (x > 1.0f ? 1.0f : x);
    s.lookTargetY = y < -1.0f ? -1.0f : (y > 1.0f ? 1.0f : y);
}

void blink()
{
    s.blinking = true;
    s.blinkStart = s.lastMs ? s.lastMs : 1;
}

void tick(uint32_t now_ms)
{
    s.lastMs = now_ms;

    const float k = 0.12f;
    s.lookX += (s.lookTargetX - s.lookX) * k;
    s.lookY += (s.lookTargetY - s.lookY) * k;

    if (s.animMode) {
        if (s.animFresh) {
            s.animStartMs = now_ms;
            s.animFresh = false;
        }
        return;
    }

    if (s.lastMs - s.blinkStart > 150) s.blinking = false;
    if (!s.blinking && now_ms >= s.nextBlink) {
        s.blinking = true;
        s.blinkStart = now_ms;
        s.nextBlink = now_ms + 2800 + (now_ms % 2500);
    }
}

void render()
{
    if (!Display::framebuffer()) return;
    if (!s_shadeReady) buildShade();

    Display::clear(0x0000);

    PoseEye pose[2];

    if (s.animMode && s.anim < AnimData::kAnimCount) {
        const AnimData::AnimInfo& info = AnimData::kAnims[s.anim];
        uint32_t elapsed = s.lastMs - s.animStartMs; // безопасно при переполнении
        if (elapsed > info.duration) elapsed = info.duration;

        const uint16_t first = info.first;
        const uint16_t last = static_cast<uint16_t>(first + info.count - 1);
        uint16_t i = first;
        while (i < last && AnimData::kKeys[i + 1].t <= elapsed) ++i;

        PoseEye p0[2];
        expandKey(AnimData::kKeys[i], p0);

        if (i >= last || elapsed >= info.duration) {
            pose[0] = p0[0];
            pose[1] = p0[1];
        } else {
            const AnimData::AnimKey& k0 = AnimData::kKeys[i];
            const AnimData::AnimKey& k1 = AnimData::kKeys[i + 1];
            PoseEye p1[2];
            expandKey(k1, p1);
            const float span = static_cast<float>(k1.t - k0.t);
            float u = span > 0.0f
                          ? (static_cast<float>(elapsed) - static_cast<float>(k0.t)) / span
                          : 0.0f;
            if (u < 0.0f) u = 0.0f;
            else if (u > 1.0f) u = 1.0f;
            u = u * u * (3.0f - 2.0f * u);
            lerpPose(p0[0], p1[0], u, pose[0]);
            lerpPose(p0[1], p1[1], u, pose[1]);
        }
    } else {
        AnimData::AnimKey k{};
        k.t = 0;
        k.expr = s.expr;
        k.fsx = 1.0f;
        k.fsy = 1.0f;
        k.lookX = 0.0f;
        k.lookY = 0.0f;
        if (s.blinking) {
            const uint32_t t = s.lastMs - s.blinkStart;
            k.blink = t < 75U ? static_cast<float>(t) / 75.0f
                              : static_cast<float>(150U - t) / 75.0f;
            if (k.blink < 0.0f) k.blink = 0.0f;
        }
        expandKey(k, pose);
    }

    // Взгляд в сторону источника звука (работает и в анимациях, и в статике):
    // сдвигаем оба глаза по X/Y, сохраняя эмоцию из анимации.
    const float gazeX = s.lookX * 9.0f;
    const float gazeY = s.lookY * 5.0f;
    if (gazeX != 0.0f || gazeY != 0.0f) {
        pose[0].cx += gazeX; pose[0].cy += gazeY;
        pose[1].cx += gazeX; pose[1].cy += gazeY;
    }

    drawEye(toCfg(pose[0]));
    drawEye(toCfg(pose[1]));
}

} // namespace Eyes
