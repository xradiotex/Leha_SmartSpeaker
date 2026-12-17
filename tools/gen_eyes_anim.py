#!/usr/bin/env python3
"""
Генератор 80 анимаций глаз в стиле ANKI Cozmo (procedural face).

Использование:
    python tools/gen_eyes_anim.py                 # обновить main/display/eyes_anim_data.inc
    python tools/gen_eyes_anim.py --preview DIR   # + контактные листы PNG для проверки

Модель повторяет процедурное лицо Cozmo (pycozmo / Cozmo ProceduralFace):
глаз = скруглённый прямоугольник, обрезанный верхним и нижним веком
(y / angle / bend). Анимация = ключевые кадры (trigger time, ms) с
интерполяцией всех параметров, как ProceduralFaceKeyFrame в анимациях Cozmo.
"""
from __future__ import annotations

import argparse
import math
import os

BASE_HW, BASE_HH, BASE_R = 29.0, 35.0, 19.0
CX_L, CX_R, CY = 84.0, 156.0, 122.0
FACE_X, FACE_Y = 120.0, 122.0
DURATION_MS = 3000


class Eye:
    __slots__ = ("dx", "dy", "hw", "hh", "r", "ang",
                 "top_y", "top_ang", "top_bend",
                 "bot_y", "bot_ang", "bot_bend")

    def __init__(self, dx=0.0, dy=0.0, hw=BASE_HW, hh=BASE_HH, r=BASE_R, ang=0.0,
                 top_y=0.0, top_ang=0.0, top_bend=0.0,
                 bot_y=0.0, bot_ang=0.0, bot_bend=0.0):
        self.dx, self.dy = dx, dy
        self.hw, self.hh, self.r = hw, hh, r
        self.ang = ang
        self.top_y, self.top_ang, self.top_bend = top_y, top_ang, top_bend
        self.bot_y, self.bot_ang, self.bot_bend = bot_y, bot_ang, bot_bend


def mirror(side, hw=BASE_HW, hh=BASE_HH, r=BASE_R, angle=0.0,
           top_y=0.0, top_angle=0.0, top_bend=0.0,
           bot_y=0.0, bot_angle=0.0, bot_bend=0.0, dy=0.0, dx=0.0):
    s = float(side)
    return Eye(dx=dx, dy=dy, hw=hw, hh=hh, r=r,
               ang=s * angle,
               top_y=top_y, top_ang=s * top_angle, top_bend=top_bend,
               bot_y=bot_y, bot_ang=s * bot_angle, bot_bend=bot_bend)


def pair(hw=BASE_HW, hh=BASE_HH, r=BASE_R, angle=0.0,
         top_y=0.0, top_angle=0.0, top_bend=0.0,
         bot_y=0.0, bot_angle=0.0, bot_bend=0.0, dy=0.0, dx=0.0):
    return [mirror(-1, hw, hh, r, angle, top_y, top_angle, top_bend,
                   bot_y, bot_angle, bot_bend, dy, dx),
            mirror(1, hw, hh, r, angle, top_y, top_angle, top_bend,
                   bot_y, bot_angle, bot_bend, dy, dx)]


# ---------------------------------------------------------------------------
#  Базовые выражения лица (индексы идут в kExprs[])
# ---------------------------------------------------------------------------
EXPR_DEFS = []


def _add_expr(name, eyes):
    EXPR_DEFS.append((name, eyes))


_add_expr("Neutral", pair(r=20))
_add_expr("SquintUp", pair(top_y=0.40, bot_y=0.44, r=17, dy=-4))
_add_expr("Happy", pair(hw=31, hh=35, r=30, top_y=0.04, bot_y=0.26, bot_bend=0.40, dy=5))
_add_expr("Rejoicing", pair(hw=29, hh=36, r=25, top_y=0.0, bot_y=0.04, bot_bend=1.05, dy=-3))
_add_expr("SquintDown", pair(top_y=0.48, bot_y=0.34, r=17, dy=4))
_add_expr("SadDown", pair(top_y=0.42, top_angle=18, bot_y=0.10, r=21, dy=7))
_add_expr("SadAtYou", pair(hw=28, hh=37, top_y=0.10, top_angle=22, bot_y=0.26, r=22, dy=-4, dx=2))
_add_expr("Worried", pair(hw=31, hh=38, r=23, top_y=0.10, top_angle=10, bot_y=0.04, dx=2))
_add_expr("Focused", pair(hw=29, hh=30, r=18, top_y=0.33, top_angle=-6, bot_y=0.33, bot_angle=-6))
_add_expr("Irritated", [mirror(-1, hw=29, hh=32, r=21, top_y=0.22, bot_y=0.22, dy=2),
                        mirror(1, hw=28, hh=30, r=16, top_y=0.44, bot_y=0.40, dy=2)])
_add_expr("Surprised", pair(hw=32, hh=39, r=24, top_y=0.02, bot_y=0.02, dx=2))
_add_expr("Skeptical", [mirror(-1, hw=30, hh=36, r=22, top_y=0.08, top_angle=6, bot_y=0.05),
                        mirror(1, hw=23, hh=26, r=16, top_y=0.18, top_angle=-14, bot_y=0.10, dy=5, dx=3)])
_add_expr("Bored", pair(hw=30, hh=34, r=22, top_y=0.40, bot_y=0.04, dy=2))
_add_expr("Unimpressed", pair(hw=27, hh=19, r=15, top_y=0.22, bot_y=0.22, dy=2))
_add_expr("Sleepy", pair(hw=29, hh=34, r=20, top_y=0.42, top_angle=12, bot_y=0.26, dy=3))
_add_expr("Suspicious", pair(hw=29, hh=32, r=19, top_y=0.34, top_angle=-8, bot_y=0.30, dy=1))
_add_expr("LookingSide", pair(hw=29, hh=34, r=20, top_y=0.16, top_angle=4, bot_y=0.24, dx=-14))
_add_expr("Angry", pair(hw=30, hh=34, r=15, top_y=0.46, top_angle=-26, bot_y=0.06, dy=2))
_add_expr("Furious", pair(hw=32, hh=38, r=15, top_y=0.50, top_angle=-30, bot_y=0.04, dy=2, dx=2))
_add_expr("Scared", pair(hw=27, hh=38, r=23, top_y=0.08, top_angle=8, bot_y=0.16, dy=-2, dx=2))
_add_expr("Fear", pair(hw=33, hh=42, r=26, top_y=0.20, top_angle=22, bot_y=0.08, dx=3))

# --- дополнительные базовые выражения для 80 анимаций ---
_add_expr("Asleep", pair(hw=29, hh=34, r=19, top_y=0.47, bot_y=0.47, dy=2))
_add_expr("WinkL", [mirror(-1, hw=29, hh=34, r=19, top_y=0.47, bot_y=0.47, dy=2),
                    mirror(1, hw=30, hh=35, r=28, top_y=0.06, bot_y=0.25, bot_bend=0.42, dy=4)])
_add_expr("WinkR", [mirror(-1, hw=30, hh=35, r=28, top_y=0.06, bot_y=0.25, bot_bend=0.42, dy=4),
                    mirror(1, hw=29, hh=34, r=19, top_y=0.47, bot_y=0.47, dy=2)])
_add_expr("Content", pair(hw=30, hh=35, r=21, top_y=0.26, bot_y=0.12, dy=2))
_add_expr("Alert", pair(hw=31, hh=38, r=24, top_y=0.02, bot_y=0.02, dy=-1))
_add_expr("Awe", pair(hw=33, hh=41, r=26, top_y=0.0, bot_y=0.0, dy=-1, dx=2))
_add_expr("Puppy", pair(hw=28, hh=38, r=26, top_y=0.08, top_angle=16, bot_y=0.26, dy=-2, dx=1))
_add_expr("Smug", pair(hw=30, hh=36, r=22, top_y=0.30, top_angle=-8, bot_y=0.10, dy=1))
_add_expr("Curious", [mirror(-1, hw=30, hh=37, r=24, top_y=0.06, bot_y=0.10, dx=-1),
                      mirror(1, hw=26, hh=31, r=19, top_y=0.16, bot_y=0.16, dx=1, dy=3)])
_add_expr("Disgust", [mirror(-1, hw=29, hh=32, r=20, top_y=0.30, top_angle=-12, bot_y=0.18),
                      mirror(1, hw=29, hh=32, r=20, top_y=0.36, top_angle=10, bot_y=0.24)])
_add_expr("Dizzy", pair(hw=29, hh=34, r=23, top_y=0.12, bot_y=0.12))
_add_expr("Cry", pair(hw=29, hh=34, r=18, top_y=0.44, top_angle=18, bot_y=0.44, bot_angle=18))
_add_expr("Proud", pair(hw=30, hh=35, r=21, top_y=0.18, top_angle=-8, bot_y=0.06))
_add_expr("Shy", pair(hw=29, hh=36, r=24, top_y=0.12, top_angle=14, bot_y=0.22, dy=3))
_add_expr("Tired", pair(hw=29, hh=34, r=20, top_y=0.36, top_angle=8, bot_y=0.30, dy=3))
_add_expr("Sick", [mirror(-1, hw=29, hh=34, r=20, top_y=0.28, bot_y=0.34, dy=2),
                   mirror(1, hw=28, hh=32, r=18, top_y=0.40, bot_y=0.22, dy=4)])
_add_expr("Upset", pair(hw=29, hh=35, r=20, top_y=0.36, top_angle=12, bot_y=0.10, dy=4))
_add_expr("Love", pair(hw=31, hh=36, r=31, top_y=0.02, bot_y=0.22, bot_bend=0.45, dy=4))

EXPR = {name: i for i, (name, _) in enumerate(EXPR_DEFS)}

# ---------------------------------------------------------------------------
#  Анимации: список ключей (t_ms, выражение, модификаторы)
#  fx/fy — сдвиг лица (px), fsx/fsy — масштаб лица, fang — наклон (deg),
#  lookX/lookY — взгляд (px), blink — моргание 0..1, winkL/winkR — подмигивание,
#  spinL/spinR — доп. поворот глаз (deg).
# ---------------------------------------------------------------------------
MOD_KEYS = ("fx", "fy", "fsx", "fsy", "fang", "lookX", "lookY",
            "blink", "winkL", "winkR", "spinL", "spinR")

ANIMS = []


def N(t, **kw):
    return (t, "Neutral", kw)


def K(t, expr, **kw):
    return (t, expr, kw)


def add(name, *keys):
    ANIMS.append((name, list(keys)))


# --- 1..18: базовые / покой / взгляд / сон ---
add("Neutral",
    N(0), N(550, lookX=-3, lookY=-1), N(1150, lookX=4, lookY=1),
    N(1550, lookX=4, lookY=1, blink=1), N(1700, lookX=4, lookY=1),
    N(2150, lookX=-2, lookY=2), N(2650), N(3000))

add("Blink",
    N(0), N(170), N(240, blink=1), N(330, blink=1), N(430), N(3000))

add("DoubleBlink",
    N(0), N(130), N(200, blink=1), N(290), N(420),
    N(490, blink=1), N(580), N(3000))

add("LookLeft",
    N(0), N(320, lookX=-15, fx=-4, fsx=1.04), N(1050, lookX=-15, fx=-4, fsx=1.04),
    N(1120, lookX=-15, fx=-4, fsx=1.04, blink=1), N(1240, lookX=-15, fx=-4, fsx=1.04),
    N(1650, lookX=-15, fx=-4, fsx=1.04), N(2150), N(3000))

add("LookRight",
    N(0), N(320, lookX=15, fx=4, fsx=1.04), N(1050, lookX=15, fx=4, fsx=1.04),
    N(1120, lookX=15, fx=4, fsx=1.04, blink=1), N(1240, lookX=15, fx=4, fsx=1.04),
    N(1650, lookX=15, fx=4, fsx=1.04), N(2150), N(3000))

add("LookUp",
    N(0), N(320, lookY=-10, fy=-3, fsy=1.04), N(1500, lookY=-10, fy=-3, fsy=1.04),
    N(1600, lookY=-10, fy=-3, fsy=1.04, blink=1), N(1730, lookY=-10, fy=-3, fsy=1.04),
    N(2100, lookY=-10, fy=-3, fsy=1.04), N(2550), N(3000))

add("LookDown",
    N(0), N(320, lookY=10, fy=3, fsy=0.97), N(1500, lookY=10, fy=3, fsy=0.97),
    N(1600, lookY=10, fy=3, fsy=0.97, blink=1), N(1730, lookY=10, fy=3, fsy=0.97),
    N(2100, lookY=10, fy=3, fsy=0.97), N(2550), N(3000))

add("LookAround",
    N(0), N(300, lookX=-14, fx=-3), N(750, lookX=-14, fx=-3),
    N(1050, lookX=14, fx=3), N(1450, lookX=14, fx=3),
    N(1750, lookX=-4, lookY=-6), N(2050, lookX=7, lookY=-4),
    N(2400), N(3000))

add("Saccades",
    N(0), N(170, lookX=-12, fx=-2), N(390, lookX=-12, fx=-2),
    N(470, lookX=12, fx=2), N(690, lookX=12, fx=2),
    N(770, lookY=-7), N(980, lookY=-7),
    N(1060, lookX=10, lookY=4), N(1280, lookX=10, lookY=4),
    N(1360, lookX=-9, lookY=5), N(1600, lookX=-9, lookY=5),
    N(1680), N(2000, blink=0.9), N(2140), N(3000))

add("RollEyes",
    N(0), N(260), N(420, lookY=-12, fy=-3), N(700, lookX=13, lookY=-4, fang=-7),
    N(950, lookX=0, lookY=10, fang=7, fy=2), N(1200, lookX=-13, lookY=-2, fang=-4),
    N(1450), N(1650, blink=1), N(1780), N(2250), N(3000))

add("Wink",
    N(0), N(260), K(430, "WinkL", fsx=1.02, fang=-5, fy=-2),
    K(1050, "WinkL", fsx=1.02, fang=-5, fy=-2),
    N(1400, fang=2), N(1900), N(3000))

add("WideEyes",
    N(0), N(140), K(220, "Alert", fsx=1.06, fsy=1.06, fy=-3),
    K(500, "Alert", fsx=1.05, fsy=1.05, fy=-2), K(1200, "Alert", fsx=1.03, fy=-1),
    N(1750), N(1850, blink=0.8), N(1980), N(3000))

add("Bored",
    N(0), K(350, "Bored", lookX=-10, fy=3, fsy=0.98, fang=3),
    K(1150, "Bored", lookX=-10, fy=3, fsy=0.98, fang=3),
    K(1400, "Bored", lookX=-10, fy=3, fsy=0.98, fang=3, blink=1),
    K(1540, "Bored", lookX=-10, fy=3, fsy=0.98, fang=3),
    K(2200, "Bored", lookX=-10, fy=4, fsy=0.97, fang=4),
    N(2650), N(3000))

add("Sleepy",
    N(0), K(400, "Sleepy"), K(850, "Sleepy", blink=0.35, fsy=0.98),
    K(1300, "Sleepy"), K(1650, "Sleepy", blink=0.75),
    K(1950, "Sleepy", blink=0.25), K(2350, "Sleepy", blink=0.85, fang=4),
    K(2650, "Sleepy"), N(3000))

add("Asleep",
    N(0), K(350, "Asleep", fsy=0.99, fy=3),
    K(1200, "Asleep", fsx=1.025, fsy=1.02), K(2000, "Asleep", fsx=0.985, fy=2),
    K(2580, "Asleep"), N(2850), N(3000))

add("WakeUp",
    N(0, blink=1, fsy=0.95), N(300, blink=1, fsy=0.95),
    N(520, blink=0.45, fsy=0.98), K(700, "SquintUp"), K(900, "SquintUp", blink=0.4),
    K(1050, "Surprised", fsx=1.03, fsy=1.03, fy=-2), K(1250, "Alert"),
    N(1600, fy=1), N(1720, blink=0.8), N(1860), N(2300), N(3000))

add("Yawn",
    N(0), K(300, "Sleepy"), K(480, "Asleep", blink=1, fsx=0.94, fsy=0.96, fy=4),
    K(650, "Asleep", blink=1, fsx=0.92, fsy=1.08, fy=-6),
    K(1150, "Asleep", blink=1, fsx=0.95, fsy=1.10, fy=-8, fang=-4),
    K(1500, "Asleep", blink=1, fsx=0.97, fsy=1.05, fy=-3, fang=3),
    K(1800, "Sleepy", blink=0.8, fsx=1.0, fsy=1.03, fy=-1),
    K(2150, "Sleepy"), N(2650), N(3000))

add("Tired",
    N(0), K(350, "Tired", fsy=0.97, fy=3), K(850, "Tired", blink=0.35),
    K(1200, "Tired", blink=0.1), K(1550, "Tired", blink=0.8, fsy=0.96),
    K(1850, "Tired", blink=0.35), K(2150, "Tired"), N(2600), N(3000))

# --- 19..39: позитив / интерес ---
add("Happy",
    N(0), K(330, "Happy", fsy=1.05, fy=-6), K(650, "Happy", fy=0),
    K(950, "Happy", fy=-4), K(1300, "Happy", fy=-3),
    K(1500, "Happy", blink=0.6), K(1620, "Happy", fy=-3),
    K(1900, "Happy", fy=-4, fang=-3), K(2250, "Happy", fang=3),
    K(2550, "Happy"), N(2850), N(3000))

add("Glee",
    N(0), K(280, "Rejoicing", fsx=1.05, fsy=1.05, fy=-6),
    K(500, "Rejoicing", fy=0), K(730, "Rejoicing", fy=-7, fang=-5),
    K(960, "Rejoicing", fy=0, fang=5), K(1190, "Rejoicing", fy=-6, fang=0),
    K(1420, "Rejoicing", fy=0), K(1620, "Rejoicing", fy=-5),
    K(1820, "Rejoicing", fy=0), K(2150, "Rejoicing"), N(2750), N(3000))

add("Laugh",
    N(0), K(230, "Happy", fy=-3), K(380, "Happy", fx=-4, fy=-6, fang=-4),
    K(500, "Happy", fx=4, fy=0, fang=4), K(620, "Happy", fx=-4, fy=-6, fang=-4),
    K(740, "Happy", fx=4, fy=0, fang=4), K(860, "Happy", fx=-4, fy=-6, fang=-4),
    K(980, "Happy", fx=4, fy=0, fang=4), K(1100, "Happy", fx=-3, fy=-5, fang=-3),
    K(1220, "Happy", fx=3, fy=0, fang=3), K(1380, "Happy", fx=0, fy=0, fang=0),
    K(1700, "Happy", fy=-4), K(2050, "Happy"), K(2350, "Happy"),
    N(2780), N(3000))

add("Giggle",
    N(0), K(280, "Happy", fsy=1.03), K(420, "Happy", fx=-3, fy=-3, fang=-3),
    K(560, "Happy", fx=3, fy=0, fang=3), K(700, "Happy", fx=-3, fy=-3, fang=-3),
    K(840, "Happy", fx=3, fy=0, fang=3), K(980, "Happy", fx=-3, fy=-3, fang=-3),
    K(1120, "Happy", fx=0, fy=0, fang=0), K(1500, "Happy"),
    K(1800, "Happy", blink=0.5), K(1920, "Happy"), N(2520), N(3000))

add("Proud",
    N(0), K(330, "Proud", fsx=1.04, fsy=1.04, fy=-6, fang=-3),
    K(850, "Proud", fsx=1.04, fsy=1.04, fy=-4, fang=-2),
    K(1150, "Proud", fy=-2), K(1400, "Proud", blink=0.45),
    K(1540, "Proud", fy=-2), K(2000, "Proud"), N(2550), N(3000))

add("Confident",
    N(0), K(300, "Focused"), K(500, "Focused", fsy=1.04, fy=-2),
    K(780, "Focused", fy=1), K(1060, "Focused", fy=-2),
    K(1380, "Focused"), K(1680, "Focused", blink=0.45), K(1810, "Focused"),
    K(2200, "Focused"), N(2650), N(3000))

add("Excited",
    N(0), K(180, "Surprised", fsx=1.04, fsy=1.04, fy=-4),
    K(380, "Alert", fsx=1.03, fsy=1.03, fy=-2),
    K(540, "Alert", fx=-3, fy=-6, fsy=1.05), K(690, "Alert", fx=3, fy=0),
    K(840, "Alert", fx=-3, fy=-6, fsy=1.05), K(990, "Alert", fx=3, fy=0),
    K(1140, "Alert", fx=-2, fy=-5), K(1290, "Alert", fx=0, fy=0),
    K(1750, "Alert"), N(2300), N(3000))

add("Celebration",
    N(0), K(260, "Rejoicing", fsx=1.05, fy=-5),
    K(480, "Rejoicing", fang=-10, fy=-8), K(720, "Rejoicing", fang=10, fy=0),
    K(960, "Rejoicing", fang=-8, fy=-8), K(1200, "Rejoicing", fang=8, fy=0),
    K(1440, "Rejoicing", fang=-6, fy=-8), K(1680, "Rejoicing", fang=0, fy=-4),
    K(1980, "Rejoicing"), K(2400, "Happy"), N(2820), N(3000))

add("Winning",
    N(0), K(230, "Happy"),
    K(420, "Rejoicing", fang=-12, fy=-8, fsx=1.05),
    K(650, "Rejoicing", fang=12, fy=0), K(880, "Rejoicing", fang=-12, fy=-8),
    K(1110, "Rejoicing", fang=12, fy=0), K(1340, "Rejoicing", fang=-8, fy=-6),
    K(1560, "Rejoicing", fang=8, fy=0), K(1780, "Rejoicing"),
    K(2080, "Rejoicing", blink=0.5), K(2200, "Rejoicing"), N(2600), N(3000))

add("Love",
    N(0), K(240, "Happy", fsx=0.98, fy=2),
    K(480, "Love", fsx=1.05, fsy=1.05, fy=-4, fang=-4),
    K(760, "Love", fsx=1.02, fsy=1.02, fy=0, fang=4),
    K(1040, "Love", fsx=1.06, fsy=1.06, fy=-4, fang=-4),
    K(1320, "Love", fsx=1.02, fsy=1.02, fy=0, fang=4),
    K(1600, "Love", fsx=1.05, fsy=1.05, fy=-3, fang=0),
    K(1950, "Love"), N(2550), N(3000))

add("Affection",
    N(0), K(350, "Happy", fsy=0.98, fy=3, fang=6),
    K(850, "Happy", blink=0.65, fsy=0.98, fy=3, fang=6),
    K(1080, "Happy", blink=0.25, fsy=0.98, fy=3, fang=6),
    K(1480, "Happy", blink=0.6, fsy=0.98, fy=2, fang=5),
    K(1750, "Happy", fy=2, fang=4), K(2300, "Happy"), N(2820), N(3000))

add("Shy",
    N(0), K(350, "Shy", fsx=0.97, fy=3), K(700, "Shy", fang=-4, lookY=2, fsx=0.97, fy=3),
    K(1080, "Shy", lookX=-5, fang=-5, fsx=0.97, fy=3),
    K(1460, "Shy", lookX=5, fang=5, fsx=0.97, fy=3),
    K(1820, "Shy", lookX=0, fang=0, fsx=0.97, fy=3),
    K(2200, "Shy", blink=0.8, fsx=0.97, fy=3), K(2330, "Shy", fsx=0.97, fy=3),
    N(2750), N(3000))

add("Playful",
    N(0), K(280, "WinkL", fang=-6, fsx=1.03, fy=-2), K(680, "WinkR", fang=6, fsx=1.03),
    K(1080, "WinkL", fang=-6, fsx=1.03, fy=-2), K(1420, "Happy", fy=-3),
    K(1780, "Happy"), K(2100, "SquintUp", fsy=1.02), N(2450), K(2600, "Neutral"),
    N(3000))

add("Smug",
    N(0), K(340, "Smug", fang=-4, lookX=6, fsx=1.02),
    K(1100, "Smug", fang=-4, lookX=6, fsx=1.02),
    K(1320, "Smug", blink=0.5, fang=-4, lookX=6, fsx=1.02),
    K(1470, "Smug", fang=-4, lookX=6, fsx=1.02),
    K(1900, "Smug", fang=-3, lookX=2, fsx=1.02),
    K(2250, "Smug", blink=0.25, lookX=2, fsx=1.02),
    K(2380, "Smug", lookX=2, fsx=1.02), N(2750), N(3000))

add("Content",
    N(0), K(330, "Content", fsy=0.98, fy=2), K(800, "Content", fsy=0.98, fy=2),
    K(950, "Content", blink=0.6, fsy=0.98, fy=2), K(1120, "Content", fsy=0.98, fy=2),
    K(1800, "Content", fsx=1.03, fsy=1.02, fy=0), K(2150, "Content", fsx=1.0, fsy=1.0, fy=2),
    K(2550, "Content"), N(2820), N(3000))

add("Awe",
    N(0), K(230, "Surprised"), K(480, "Awe", fsx=1.04, fsy=1.05, fy=-4, lookY=-2),
    K(1050, "Awe", fsx=1.06, fsy=1.08, fy=-5),
    K(1580, "Awe", fsx=1.03, fsy=1.04, fy=-3), K(1880, "Awe", blink=0.3),
    K(2020, "Awe", fsx=1.03, fsy=1.04, fy=-3), N(2550), N(3000))

add("Surprised",
    N(0), N(130, fsy=0.95), K(250, "Surprised", fsx=1.06, fsy=1.06, fy=-4),
    K(360, "Alert"), K(760, "Surprised"), K(1200, "Surprised", fsx=1.03),
    K(1480, "Surprised", blink=0.5), K(1620, "Surprised"),
    K(2050, "Alert", fsx=1.02), N(2500), N(3000))

add("Curious",
    N(0), K(280, "Curious", fang=-8, fx=-3, lookX=-5),
    K(650, "Curious", fang=-8, fx=-3, lookX=-5),
    K(900, "Curious", fang=-10, fx=-3, lookX=-5, blink=0.5),
    K(1030, "Curious", fang=-8, fx=-3, lookX=-5),
    K(1400, "Curious", fang=8, fx=3, lookX=5),
    K(1750, "Curious", fang=8, fx=3, lookX=5),
    K(2050, "Curious", fang=0, fx=0), K(2450, "Curious"), N(2800), N(3000))

add("Confused",
    N(0), K(230, "SquintUp", fang=-7, lookX=-6),
    K(560, "SquintUp", fang=-7, lookX=-6),
    K(800, "SquintDown", fang=6, lookX=6),
    K(1150, "SquintUp", fang=-5, fx=-2), K(1380, "Skeptical", fang=4),
    K(1680, "Skeptical", blink=0.4, fang=4), K(1820, "Skeptical", fang=4),
    K(2120, "Curious", fang=6), N(2600), N(3000))

add("Thinking",
    N(0), K(320, "Focused", lookX=-10, lookY=-7, fang=-5, fx=-2),
    K(680, "Focused", lookX=-10, lookY=-7, fang=-5, fx=-2),
    K(880, "Focused", lookX=10, lookY=-7, fang=4),
    K(1260, "Focused", lookX=10, lookY=-7, fang=4),
    K(1460, "Focused", lookX=0, lookY=-8, fang=0),
    K(1780, "Focused", blink=0.5, lookY=-8), K(1920, "Focused", lookY=-8),
    K(2200, "Focused", lookX=-6, lookY=-6, fang=-3), N(2700), N(3000))

add("Idea",
    N(0), K(230, "Focused", lookY=-6), K(390, "Surprised", fsx=1.05, fsy=1.05, fy=-5),
    K(600, "Alert", fy=-6), K(850, "Happy", fsx=1.03, fy=-5, fang=-4),
    K(1100, "Happy", fang=4, fy=-3), K(1350, "Happy", fang=-3, fy=-4),
    K(1600, "Happy"), K(1980, "Happy", blink=0.4), K(2110, "Happy"),
    N(2580), N(3000))

# --- 40..59: негатив ---
add("SadDown",
    N(0), K(300, "SadDown", fsy=0.98, fy=4), K(650, "SadDown", fy=4),
    K(1000, "SadDown", fy=7, fsy=0.97), K(1280, "SadDown", blink=0.6),
    K(1430, "SadDown", fy=7, fsy=0.97), K(1950, "SadDown"), N(2600), N(3000))

add("SadAtYou",
    N(0), K(300, "SadAtYou", fsx=0.97, fsy=0.99, fy=1),
    K(700, "SadAtYou", fsx=0.97, fsy=0.99, fy=1),
    K(1120, "SadAtYou", blink=0.35), K(1300, "SadAtYou"),
    K(1750, "SadAtYou", fang=-4), K(2050, "SadAtYou", fang=4),
    K(2350, "SadAtYou"), N(2800), N(3000))

add("Cry",
    N(0), K(230, "SadAtYou"), K(430, "Cry", fsx=0.96, fy=2),
    K(620, "Cry", fx=-3, fang=-4), K(760, "Cry", fx=3, fang=4),
    K(900, "Cry", fx=-3, fang=-4), K(1040, "Cry", fx=3, fang=4),
    K(1180, "Cry", fx=-2, fang=-3), K(1320, "Cry", fx=0, fang=0),
    K(1700, "Cry"), K(1880, "Cry", blink=0.4), K(2020, "Cry"),
    K(2380, "SadAtYou"), N(2800), N(3000))

add("Disappointed",
    N(0), K(320, "SadDown", lookY=4, fsx=0.97, fy=4),
    K(850, "SadDown", lookY=4, fsx=0.96, fsy=0.97, fy=5),
    K(1220, "SadDown", blink=1, fsx=0.96, fsy=0.97, fy=5),
    K(1400, "SadDown", blink=0.3, fsx=0.96, fsy=0.97, fy=5),
    K(1650, "SadDown", fsx=0.97, fy=4), K(1950, "Bored", lookY=4),
    N(2500), N(3000))

add("Worried",
    N(0), K(280, "Worried", fx=-2), K(470, "Worried", fx=2),
    K(660, "Worried", fx=-2), K(850, "Worried", fx=2, lookX=-4),
    K(1060, "Worried", fx=0, lookX=4), K(1260, "Worried", fx=0, lookX=0),
    K(1580, "Worried", blink=0.45), K(1730, "Worried"),
    K(2100, "Worried", lookX=-4, lookY=2), K(2400, "Worried"),
    N(2780), N(3000))

add("Nervous",
    N(0), K(230, "Worried", fsx=0.95, fsy=0.95, lookX=-8),
    K(430, "Worried", fsx=0.95, fsy=0.95, lookX=8),
    K(630, "Worried", fsx=0.95, fsy=0.95, lookX=-8, lookY=1),
    K(830, "Worried", fsx=0.95, fsy=0.95, lookX=8),
    K(1030, "Worried", fsx=0.95, fsy=0.95, lookX=-8),
    K(1230, "Worried", fsx=0.95, fsy=0.95, lookX=6),
    K(1410, "Worried", fsx=0.96, fsy=0.96, lookX=0),
    K(1580, "Worried", blink=0.5), K(1720, "Worried"),
    K(2080, "Worried", fx=-1.5), K(2240, "Worried", fx=1.5),
    K(2400, "Worried", fx=0), N(2780), N(3000))

add("Anxious",
    N(0), K(230, "Worried"), K(360, "Worried", fx=-2.5, fy=-1),
    K(460, "Worried", fx=2.5, fy=1), K(560, "Worried", fx=-2.5),
    K(660, "Worried", fx=2.5), K(760, "Worried", fx=-2),
    K(860, "Worried", fx=2), K(960, "Worried", fx=0),
    K(1280, "Worried", fsx=0.95, fsy=0.95, lookX=-6),
    K(1480, "Worried", fsx=0.95, fsy=0.95, lookX=6),
    K(1680, "Worried", fsx=0.95, fsy=0.95, lookX=-4),
    K(1880, "Worried", fsx=0.95, fsy=0.95, lookX=0),
    K(2080, "Worried", blink=0.4), K(2220, "Worried", fsx=0.96, fsy=0.96),
    N(2780), N(3000))

add("Scared",
    N(0), K(210, "Scared", fsx=0.97, fy=2), K(370, "Scared", fsx=0.96, fx=-2),
    K(490, "Scared", fsx=0.96, fx=2), K(610, "Scared", fsx=0.96, fx=-2),
    K(730, "Scared", fsx=0.96, fx=2), K(850, "Scared", fsx=0.96, fx=-1.5),
    K(970, "Scared", fx=0), K(1380, "Scared", lookX=-5),
    K(1580, "Scared", lookX=5), K(1780, "Scared", lookX=0),
    K(2060, "Scared", blink=0.3), K(2200, "Scared"), N(2700), N(3000))

add("Fear",
    N(0), K(190, "Fear", fsx=1.05, fsy=1.05, fy=-3),
    K(370, "Fear", fsx=1.05, fsy=1.05, fy=-3, fx=-3),
    K(450, "Fear", fx=3), K(530, "Fear", fx=-3), K(610, "Fear", fx=3),
    K(690, "Fear", fx=-2), K(770, "Fear", fx=0),
    K(1160, "Fear", fsx=1.08, fsy=1.08, fy=-3),
    K(1560, "Fear", fsx=1.08, fsy=1.08, fy=-3),
    K(1730, "Fear", fx=-2), K(1810, "Fear", fx=2), K(1890, "Fear", fx=0),
    K(2180, "Fear", blink=0.35), K(2320, "Fear", fsx=1.04, fsy=1.04, fy=-2),
    N(2830), N(3000))

add("Skeptical",
    N(0), K(360, "Skeptical", fang=-6, fx=-2),
    K(1060, "Skeptical", fang=-6, fx=-2),
    K(1200, "Skeptical", blink=0.5, fang=-6, fx=-2),
    K(1340, "Skeptical", fang=-6, fx=-2),
    K(1650, "Skeptical", fang=0, fx=0), K(2050, "Skeptical"),
    N(2550), N(3000))

add("Suspicious",
    N(0), K(280, "Suspicious", lookX=-12, fx=-3, fang=-4),
    K(780, "Suspicious", lookX=-12, fx=-3, fang=-4, blink=0.35),
    K(920, "Suspicious", lookX=-12, fx=-3, fang=-4),
    K(1480, "Suspicious", lookX=12, fx=3, fang=4),
    K(2050, "Suspicious", lookX=12, fx=3, fang=4),
    N(2450), N(3000))

add("SideEye",
    N(0), N(280, lookX=-15, fx=-3), N(1020, lookX=-15, fx=-3),
    N(1150, lookX=-15, fx=-3, blink=0.4), N(1290, lookX=-15, fx=-3),
    N(2050, lookX=-15, fx=-3), N(2450), N(3000))

add("Irritated",
    N(0), K(260, "Irritated", fang=-3, fx=-1), K(580, "Irritated", fx=0),
    K(700, "Irritated", fx=1.5), K(810, "Irritated", fx=0),
    K(980, "Irritated", blink=0.3), K(1120, "Irritated"),
    K(1480, "Irritated", fang=3), K(1780, "Irritated", fang=0),
    K(2200, "Irritated"), N(2680), N(3000))

add("Annoyed",
    N(0), K(300, "Bored", lookX=10), K(600, "Bored", lookX=10),
    K(850, "Bored", lookX=-10), K(1100, "Bored", lookX=-10),
    K(1300, "Bored", blink=0.6, lookX=-10), K(1450, "Bored", lookX=-4),
    K(1720, "Bored", lookX=0), K(1860, "Bored", blink=0.4, lookX=0),
    K(2000, "Bored"), K(2380, "Bored"), N(2780), N(3000))

add("Frustrated",
    N(0), K(220, "Angry", fsx=0.98), K(370, "Angry", fsx=0.98, fx=-2),
    K(470, "Angry", fx=2), K(570, "Angry", fx=-2), K(670, "Angry", fx=2),
    K(770, "Angry", fx=0), K(1000, "Focused"), K(1280, "Angry"),
    K(1400, "Angry", blink=0.3), K(1540, "Angry"),
    K(1700, "Angry", fx=-2), K(1780, "Angry", fx=2), K(1860, "Angry", fx=0),
    K(2200, "Angry"), N(2680), N(3000))

add("Angry",
    N(0), K(220, "Focused"), K(380, "Angry", fsx=1.03, fsy=1.03, fy=-2),
    K(650, "Angry", fx=-3), K(770, "Angry", fx=3), K(890, "Angry", fx=-3),
    K(1010, "Angry", fx=3), K(1130, "Angry", fx=-2), K(1250, "Angry", fx=0),
    K(1560, "Angry", fsx=1.05, fsy=1.05),
    K(1780, "Angry", blink=0.25), K(1920, "Angry", fsx=1.04, fsy=1.04),
    K(2280, "Angry"), N(2740), N(3000))

add("Furious",
    N(0), K(170, "Angry"), K(300, "Furious", fsx=1.04, fsy=1.04, fy=-2),
    K(390, "Furious", fx=-4), K(470, "Furious", fx=4), K(550, "Furious", fx=-4),
    K(630, "Furious", fx=4), K(710, "Furious", fx=-4), K(790, "Furious", fx=4),
    K(870, "Furious", fx=-4), K(950, "Furious", fx=4), K(1030, "Furious", fx=-3),
    K(1110, "Furious", fx=3), K(1190, "Furious", fx=0),
    K(1400, "Furious", fsx=1.08, fsy=1.08, fy=-3),
    K(1540, "Furious", blink=0.15, fsx=1.08, fsy=1.08, fy=-3),
    K(1650, "Furious", fsx=1.08, fsy=1.08, fy=-3),
    K(1880, "Furious", fx=-3), K(1960, "Furious", fx=3),
    K(2040, "Furious", fx=-2), K(2120, "Furious", fx=2),
    K(2200, "Furious", fx=0), K(2500, "Furious"), N(2850), N(3000))

add("Stubborn",
    N(0), K(280, "Angry", lookX=-8, fx=-3),
    K(650, "Angry", lookX=-8, fx=-3, fang=-4),
    K(980, "Angry", lookX=8, fx=3, fang=4),
    K(1380, "Angry", lookX=8, fx=3, fang=4),
    K(1600, "Angry", lookX=0, fx=0, fang=0),
    K(1780, "Angry", blink=0.5), K(1930, "Angry"),
    K(2280, "Angry"), N(2750), N(3000))

add("Disgust",
    N(0), K(280, "Disgust", fx=-3, fang=-6, lookX=-6),
    K(760, "Disgust", fx=-3, fang=-6, lookX=-6),
    K(930, "Disgust", blink=0.5, fx=-3, fang=-6, lookX=-6),
    K(1070, "Disgust", fx=-3, fang=-6, lookX=-6),
    K(1380, "Disgust", fx=3, fang=6, lookX=6),
    K(1680, "Disgust", fx=3, fang=6, lookX=6),
    K(1980, "Disgust", fx=0, fang=0, lookX=0),
    N(2400), N(3000))

add("Upset",
    N(0), K(280, "Upset", fsy=0.97, fy=3), K(640, "Upset", fx=-2, fy=3),
    K(790, "Upset", fx=2, fy=3), K(940, "Upset", fx=-2, fy=3),
    K(1090, "Upset", fx=0, fy=3), K(1360, "Upset", blink=0.4),
    K(1510, "Upset"), K(1850, "SadDown"), K(2250, "Upset"),
    N(2700), N(3000))

# --- 60..80: реакции и мини-сценки Cozmo ---
add("Sneaky",
    N(0), K(240, "SquintUp", lookX=-12, fx=-3, fang=-4, fsx=0.98, fy=1),
    K(680, "SquintUp", lookX=-12, fx=-3, fang=-4, fsx=0.98, fy=1),
    K(820, "SquintDown", lookX=12, fx=3, fang=4, fsx=0.98, fy=1),
    K(1260, "SquintDown", lookX=12, fx=3, fang=4, fsx=0.98, fy=1),
    K(1400, "SquintUp", lookX=-12, fx=-3, fang=-4, fsx=0.98, fy=1),
    K(1720, "SquintUp", lookX=-12, fx=-3, fang=-4, blink=0.3, fsx=0.98, fy=1),
    K(1860, "SquintUp", lookX=-12, fx=-3, fang=-4, fsx=0.98, fy=1),
    K(2020, "SquintUp", lookX=0, fx=0, fang=0, fsx=0.98, fy=1),
    K(2300, "SquintUp"), N(2680), N(3000))

add("Guard",
    N(0), K(230, "Focused", lookX=-10, fx=-3, fang=-3),
    K(580, "Focused", lookX=-10, fx=-3, fang=-3),
    K(730, "Focused", lookX=10, fx=3, fang=3),
    K(1080, "Focused", lookX=10, fx=3, fang=3),
    K(1220, "Focused", lookX=0, lookY=-6, fx=0, fang=0),
    K(1480, "Focused", lookX=0, lookY=-6),
    K(1680, "Focused", blink=0.4, lookY=-6), K(1820, "Focused", lookY=-4),
    K(2180, "Focused"), N(2650), N(3000))

add("Mischievous",
    N(0), K(270, "Skeptical", fang=-5, lookX=-8, fx=-2),
    K(640, "Skeptical", fang=-5, lookX=-8, fx=-2),
    K(790, "Skeptical", blink=0.4, fang=-5, lookX=-8, fx=-2),
    K(920, "Skeptical", fang=-5, lookX=-8, fx=-2),
    K(1130, "Happy", lookX=8, fang=5, fy=-3, fsx=1.02),
    K(1400, "Happy", lookX=-8, fang=-5, fy=-3, fsx=1.02),
    K(1650, "Happy", lookX=8, fang=5, fy=-3, fsx=1.02),
    K(1840, "Happy", lookX=0, fang=0, fy=0, fsx=1.02),
    K(2020, "Happy", blink=0.5), K(2160, "Happy"),
    K(2500, "Happy"), N(2820), N(3000))

add("Poked",
    N(0), N(130), K(210, "Fear", fsx=1.04, fsy=1.04, fy=-4),
    K(340, "Fear", fsx=0.97, fsy=0.97, fx=2, fy=2),
    K(440, "Fear", fsx=0.97, fsy=0.97, fx=-2, fy=2),
    K(540, "Fear", fsx=0.97, fsy=0.97, fx=2, fy=2),
    K(640, "Fear", fsx=0.97, fsy=0.97, fx=0, fy=2),
    K(810, "SquintUp", fsx=0.98, fy=2), K(1030, "Irritated"),
    K(1160, "Irritated", fx=-2), K(1260, "Irritated", fx=2),
    K(1360, "Irritated", fx=0), K(1660, "Irritated"),
    K(1960, "Angry"), K(2280, "Angry"), N(2720), N(3000))

add("Dizzy",
    N(0), K(230, "Dizzy", fsx=0.96, lookX=-8, lookY=-7, fang=-8, spinL=-15, spinR=-15),
    K(470, "Dizzy", fsx=0.96, lookX=9, lookY=-7, fang=8, spinL=15, spinR=15),
    K(710, "Dizzy", fsx=0.96, lookX=9, lookY=7, fang=8, spinL=15, spinR=-15),
    K(950, "Dizzy", fsx=0.96, lookX=-9, lookY=7, fang=-8, spinL=-15, spinR=15),
    K(1190, "Dizzy", fsx=0.96, lookX=-8, lookY=-6, fang=-8, spinL=-15, spinR=-15),
    K(1430, "Dizzy", fsx=0.96, lookX=8, lookY=-6, fang=8, spinL=15, spinR=15),
    K(1670, "Dizzy", fsx=0.97, lookX=8, lookY=6, fang=6),
    K(1910, "Dizzy", fsx=0.97, lookX=-8, lookY=4, fang=-6),
    K(2140, "Dizzy", fsx=0.98, lookX=0, lookY=0, fang=0),
    K(2340, "Dizzy", blink=0.6, fsx=0.98), K(2480, "Dizzy", fsx=0.98),
    N(2820), N(3000))

add("Hiccup",
    N(0), N(180), K(260, "Surprised", fsx=1.03, fsy=1.08, fy=-4),
    N(380), N(650), K(730, "SquintUp", fsx=1.02, fsy=1.07, fy=-5),
    N(860), N(1240), K(1320, "Surprised", fsx=1.02, fsy=1.06, fy=-4),
    N(1450), K(1750, "SquintUp", fsx=1.01, fsy=1.04, fy=-2),
    N(1900), N(2180, blink=0.6), N(2340), N(2800), N(3000))

add("Sneeze",
    N(0), K(350, "SquintUp", fsy=1.03, fy=-3),
    K(650, "SquintUp", fsx=0.96, fsy=1.08, fy=-7),
    K(900, "SquintUp", fsx=0.94, fsy=1.10, fy=-10, fang=-4),
    K(1030, "Asleep", blink=1, fsx=1.08, fsy=0.90, fy=5),
    K(1140, "Asleep", blink=0.9, fsx=1.04, fsy=0.96, fy=3),
    K(1380, "SquintDown", fsy=0.98, fy=2),
    N(1650, blink=0.4), N(1800), N(2280), N(3000))

add("Shiver",
    N(0), K(200, "Scared", fsx=0.96, fsy=0.96, fy=2),
    K(300, "Scared", fsx=0.96, fsy=0.96, fy=2, fx=-2.5),
    K(380, "Scared", fsx=0.96, fsy=0.96, fy=2, fx=2.5),
    K(460, "Scared", fsx=0.96, fsy=0.96, fy=2, fx=-2.5),
    K(540, "Scared", fsx=0.96, fsy=0.96, fy=2, fx=2.5),
    K(620, "Scared", fsx=0.96, fsy=0.96, fy=2, fx=-2.5),
    K(700, "Scared", fsx=0.96, fsy=0.96, fy=2, fx=2.5),
    K(780, "Scared", fx=-2), K(860, "Scared", fx=2),
    K(940, "Scared", fx=-1.5), K(1020, "Scared", fx=1.5),
    K(1100, "Scared", fx=0), K(1400, "Scared"),
    K(1500, "Scared", fx=-1.5), K(1580, "Scared", fx=1.5),
    K(1660, "Scared", fx=-1.5), K(1740, "Scared", fx=1.5),
    K(1820, "Scared", fx=0), K(2180, "Scared"), N(2620), N(3000))

add("Hot",
    N(0), K(300, "Tired"), K(450, "Tired", blink=0.5),
    K(640, "Tired"), K(790, "Tired", blink=0.55),
    K(980, "Tired"), K(1130, "Tired", blink=0.5),
    K(1320, "Tired"), K(1500, "Tired", lookY=4, fy=2),
    K(1780, "Tired", blink=0.6), K(1960, "Tired"),
    K(2300, "Tired"), N(2700), N(3000))

add("Sick",
    N(0), K(280, "Sick", fang=-5, fx=-2), K(760, "Sick", fang=5, fx=2),
    K(1220, "Sick", fang=-4, fx=-1), K(1540, "Sick", blink=0.55),
    K(1700, "Sick"), K(2040, "Sick", fang=0, fx=0),
    K(2360, "Sick"), N(2740), N(3000))

add("Listening",
    N(0), N(280), K(390, "Neutral", fang=7, lookY=-2),
    K(760, "Neutral", fang=7, lookY=-2), K(960, "Neutral", fang=5),
    K(1110, "Neutral", fang=8), K(1300, "Neutral", fang=6),
    K(1500, "Neutral", fang=7), K(1720, "Neutral", fang=7, blink=0.5),
    K(1860, "Neutral", fang=7), K(2180, "Neutral", fang=0),
    K(2560, "Neutral"), N(3000))

add("Speaking",
    N(0), N(160), K(250, "Surprised", fsy=1.05, fy=-1),
    K(390, "SquintUp", fsy=0.98), K(520, "Neutral", fsy=1.04),
    K(650, "SquintDown", fsy=0.98), K(780, "Neutral", fsy=1.03),
    K(910, "SquintUp", fsy=1.0), K(1040, "Neutral", fsy=1.0),
    K(1180, "Surprised", fsy=1.04, fy=-1), K(1310, "SquintDown"),
    K(1450, "Neutral", fsy=1.03), K(1580, "SquintUp"),
    K(1720, "Neutral", fsy=1.02), K(1860, "SquintDown", fsy=0.99),
    K(1990, "Neutral", fy=-1), K(2140, "Neutral", fy=-2),
    K(2320, "Neutral"), K(2460, "Neutral", blink=0.4),
    K(2600, "Neutral"), N(3000))

add("Singing",
    N(0), K(240, "Happy", fy=-3, fang=-6),
    K(480, "Rejoicing", fy=-5, fang=6), K(720, "Happy", fy=-2, fang=-6),
    K(960, "Rejoicing", fy=-6, fang=6), K(1200, "Happy", fy=-3, fang=-5),
    K(1440, "Rejoicing", fy=-5, fang=5), K(1680, "Happy", fy=-2, fang=-3),
    K(1900, "Happy", fy=-3), K(2120, "Happy", blink=0.4, fy=-2),
    K(2280, "Happy"), K(2550, "Happy"), N(2840), N(3000))

add("Greeting",
    N(0), N(240, fy=2, fsy=0.98),
    K(410, "Happy", fy=-8, fsx=1.04, fang=-7), K(640, "Happy", fy=-2, fang=5),
    K(890, "Happy", fy=-8, fang=-7), K(1140, "Happy", fy=-2, fang=5),
    K(1380, "Happy", fy=-6, fang=0), K(1780, "Happy", blink=0.45),
    K(1920, "Happy"), K(2280, "Happy"), N(2720), N(3000))

add("Goodbye",
    N(0), K(280, "SadAtYou", fsy=0.99), K(570, "SadAtYou", fy=-2, fang=-6, blink=0.4),
    K(840, "SadAtYou", fang=6, blink=0.0), K(1110, "SadAtYou", fang=-6, blink=0.4),
    K(1380, "SadAtYou", fang=6, blink=0.0), K(1660, "SadAtYou", fang=0),
    K(2060, "Happy", fy=1), K(2520, "Happy"), N(2860), N(3000))

add("ThankYou",
    N(0), K(230, "Happy"), K(430, "Happy", fsy=0.97, fy=4, fang=-3),
    K(620, "Happy", fsy=0.97, fy=4, fang=3), K(820, "Happy", fy=-2, fang=0),
    K(1060, "Happy", fsy=0.97, fy=4), K(1240, "Happy", fy=4),
    K(1420, "Happy", fy=-2), K(1640, "Happy"), K(1960, "Happy", blink=0.5),
    K(2100, "Happy"), K(2480, "Happy"), N(2820), N(3000))

add("Dance",
    N(0), K(230, "Rejoicing", fang=-10, fx=-5, fy=-4, fsx=1.03),
    K(510, "Rejoicing", fang=10, fx=5, fy=0),
    K(790, "Rejoicing", fang=-10, fx=-5, fy=-4),
    K(1070, "Rejoicing", fang=10, fx=5, fy=0),
    K(1350, "Rejoicing", fang=-10, fx=-5, fy=-4),
    K(1630, "Rejoicing", fang=10, fx=5, fy=0),
    K(1910, "Rejoicing", fang=-8, fx=-4, fy=-4),
    K(2190, "Rejoicing", fang=6, fx=3, fy=0),
    K(2460, "Happy"), N(2820), N(3000))

add("Wiggle",
    N(0), K(180, "Happy", fsx=1.02),
    K(280, "Happy", fsx=1.02, fang=-9, fx=-4),
    K(400, "Happy", fsx=1.02, fang=9, fx=4),
    K(520, "Happy", fsx=1.02, fang=-9, fx=-4),
    K(640, "Happy", fsx=1.02, fang=9, fx=4),
    K(760, "Happy", fsx=1.02, fang=-9, fx=-4),
    K(880, "Happy", fsx=1.02, fang=9, fx=4),
    K(1000, "Happy", fsx=1.02, fang=-9, fx=-4),
    K(1120, "Happy", fsx=1.02, fang=9, fx=4),
    K(1240, "Happy", fang=-7, fx=-3), K(1360, "Happy", fang=7, fx=3),
    K(1480, "Happy", fang=-5, fx=-2), K(1620, "Happy", fang=0, fx=0),
    K(1880, "Happy"), K(2260, "Happy", blink=0.4), K(2400, "Happy"),
    N(2780), N(3000))

add("Peekaboo",
    N(0), N(220, blink=1, fsy=0.98, fy=2),
    N(700, blink=1, fsy=0.98, fy=2),
    N(850, lookX=-13, fx=-4), N(1120, lookX=-13, fx=-4),
    N(1320, lookX=13, fx=4), N(1560, lookX=13, fx=4),
    K(1780, "Rejoicing", fy=-6, fsx=1.05), K(1980, "Rejoicing", fy=0),
    K(2180, "Rejoicing", fy=-5), K(2400, "Rejoicing"),
    K(2680, "Happy"), N(2940), N(3000))

add("No",
    N(0), K(220, "Focused", fang=-5, fx=-4), K(420, "Focused", fang=5, fx=4),
    K(620, "Focused", fang=-5, fx=-4), K(820, "Focused", fang=5, fx=4),
    K(1020, "Focused", fang=-4, fx=-3), K(1220, "Focused", fang=4, fx=3),
    K(1420, "Focused", fang=0, fx=0), K(1780, "Focused"),
    K(2100, "Focused", blink=0.5), K(2240, "Focused"), N(2620), N(3000))

add("Yes",
    N(0), N(220, fsy=0.97, fy=4), K(390, "Neutral", fy=-2),
    N(560, fy=4), N(730, fy=-2), N(900, fy=4), N(1070, fy=-2),
    N(1240, fy=0), K(1560, "Happy", fy=-2), K(1960, "Happy"),
    K(2280, "Happy", blink=0.4), K(2420, "Happy"), N(2780), N(3000))


# ---------------------------------------------------------------------------
#  Развёртка ключа в полную позу (24 float на глаз+лицо)
# ---------------------------------------------------------------------------
def expand(expr_name, mods):
    """Возвращает (left_eye_pose, right_eye_pose), каждый список из 12 float."""
    for k in mods:
        if k not in MOD_KEYS:
            raise ValueError(f"unknown modifier {k!r}")
    fx = mods.get("fx", 0.0)
    fy = mods.get("fy", 0.0)
    fsx = mods.get("fsx", 1.0)
    fsy = mods.get("fsy", 1.0)
    fang = mods.get("fang", 0.0)
    look_x = mods.get("lookX", 0.0)
    look_y = mods.get("lookY", 0.0)
    blink = mods.get("blink", 0.0)
    wink_l = mods.get("winkL", 0.0)
    wink_r = mods.get("winkR", 0.0)
    spin_l = mods.get("spinL", 0.0)
    spin_r = mods.get("spinR", 0.0)

    rad = math.radians(fang)
    c, s = math.cos(rad), math.sin(rad)
    eyes = EXPR_DEFS[EXPR[expr_name]][1]
    out = []
    for i, eye in enumerate(eyes):
        cx0 = (CX_L if i == 0 else CX_R) + eye.dx
        cy0 = CY + eye.dy
        ox = (cx0 - FACE_X) * fsx + fx + look_x
        oy = (cy0 - FACE_Y) * fsy + fy + look_y
        cx = FACE_X + ox * c - oy * s
        cy = FACE_Y + ox * s + oy * c
        hw = eye.hw * fsx
        hh = eye.hh * fsy
        r = eye.r * min(fsx, fsy)
        ang = eye.ang + fang + (spin_l if i == 0 else spin_r)
        b = blink + (wink_l if i == 0 else wink_r)
        b = 0.0 if b < 0.0 else (1.0 if b > 1.0 else b)
        top_y = eye.top_y + (0.47 - eye.top_y) * b
        bot_y = eye.bot_y + (0.47 - eye.bot_y) * b
        top_ang = eye.top_ang * (1.0 - b)
        bot_ang = eye.bot_ang * (1.0 - b)
        top_bend = eye.top_bend * (1.0 - b)
        bot_bend = eye.bot_bend * (1.0 - b)
        out.append([cx, cy, hw, hh, r, ang,
                    top_y, top_ang, top_bend,
                    bot_y, bot_ang, bot_bend])
    return out


def validate():
    for name, keys in ANIMS:
        ts = [k[0] for k in keys]
        if ts[0] != 0 or ts[-1] != DURATION_MS:
            raise ValueError(f"{name}: must start at 0 and end at {DURATION_MS}")
        if any(b <= a for a, b in zip(ts, ts[1:])):
            raise ValueError(f"{name}: times not strictly increasing")
        for t, expr, mods in keys:
            if expr not in EXPR:
                raise ValueError(f"{name}@{t}: unknown expr {expr}")
            expand(expr, mods)
    if len(ANIMS) <= 50:
        raise ValueError("need > 50 animations")


def pose_at(anim_name, t_ms):
    """Интерполяция позы в момент t_ms (плавное сглаживание между ключами)."""
    keys = dict(ANIMS)[anim_name]
    t = max(0.0, min(float(DURATION_MS), float(t_ms)))
    k0 = keys[0]
    k1 = keys[-1]
    for a, b in zip(keys, keys[1:]):
        if a[0] <= t <= b[0]:
            k0, k1 = a, b
            break
    p0 = expand(k0[1], k0[2])
    p1 = expand(k1[1], k1[2])
    if k1[0] == k0[0]:
        u = 0.0
    else:
        u = (t - k0[0]) / (k1[0] - k0[0])
    u = u * u * (3.0 - 2.0 * u)  # smoothstep
    L = [a + (b - a) * u for a, b in zip(p0[0], p1[0])]
    R = [a + (b - a) * u for a, b in zip(p0[1], p1[1])]
    return L, R


# ---------------------------------------------------------------------------
#  Генерация C++ include
# ---------------------------------------------------------------------------
def fmt(v):
    s = f"{v:.4f}".rstrip("0").rstrip(".")
    if s in ("-0", ""):
        s = "0"
    if "." not in s and "e" not in s:
        s += ".0"
    return s + "f"


def emit_cpp(path):
    names_used = sorted({m for _, keys in ANIMS for _, _, mods in keys for m in mods})
    out = []
    out.append("// AUTO-GENERATED by tools/gen_eyes_anim.py — do not edit by hand.")
    out.append(f"// {len(ANIMS)} Cozmo-style facial animations, {len(EXPR_DEFS)} base expressions.")
    out.append("#pragma once")
    out.append("")
    out.append("namespace AnimData {")
    out.append("")
    out.append("struct ExprEye {")
    out.append("    float dx, dy, hw, hh, r, ang;")
    out.append("    float topY, topAng, topBend;")
    out.append("    float botY, botAng, botBend;")
    out.append("};")
    out.append("struct Expr { ExprEye eye[2]; };")
    out.append("struct AnimKey {")
    out.append("    uint16_t t; uint8_t expr;")
    out.append("    float fx, fy, fsx, fsy, fang;")
    out.append("    float lookX, lookY, blink, winkL, winkR, spinL, spinR;")
    out.append("};")
    out.append("struct AnimInfo {")
    out.append("    const char* name; uint16_t first; uint8_t count; uint16_t duration;")
    out.append("};")
    out.append("")
    out.append("static constexpr Expr kExprs[] = {")
    for name, eyes in EXPR_DEFS:
        parts = []
        for i in range(2):
            e = eyes[i]
            vals = [e.dx, e.dy, e.hw, e.hh, e.r, e.ang,
                    e.top_y, e.top_ang, e.top_bend,
                    e.bot_y, e.bot_ang, e.bot_bend]
            parts.append("{" + ", ".join(fmt(v) for v in vals) + "}")
        out.append(f"    // {name}")
        out.append("    {{" + ", ".join(parts) + "}},")
    out.append("};")
    out.append(f"static constexpr uint8_t kExprCount = {len(EXPR_DEFS)};")
    out.append("")
    for name, idx in EXPR.items():
        out.append(f"static constexpr uint8_t kExpr_{name} = {idx};")
    out.append("")
    out.append("static constexpr AnimKey kKeys[] = {")
    firsts = []
    total = 0
    for name, keys in ANIMS:
        firsts.append((name, total, len(keys)))
        for t, expr, mods in keys:
            vals = [mods.get(k, default) for k, default in (
                ("fx", 0.0), ("fy", 0.0), ("fsx", 1.0), ("fsy", 1.0), ("fang", 0.0),
                ("lookX", 0.0), ("lookY", 0.0), ("blink", 0.0),
                ("winkL", 0.0), ("winkR", 0.0), ("spinL", 0.0), ("spinR", 0.0))]
            out.append(f"    {{{t}, {EXPR[expr]}, " + ", ".join(fmt(v) for v in vals) + f"}}, // {name}")
        total += len(keys)
    out.append("};")
    out.append("")
    out.append("static constexpr AnimInfo kAnims[] = {")
    for name, first, count in firsts:
        out.append(f'    {{"{name}", {first}, {count}, {DURATION_MS}}},')
    out.append("};")
    out.append(f"static constexpr uint8_t kAnimCount = {len(ANIMS)};")
    out.append("")
    out.append("} // namespace AnimData")
    out.append("")
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out))
    print(f"Wrote {path}: {len(EXPR_DEFS)} exprs, {len(ANIMS)} anims, {total} keys")


# ---------------------------------------------------------------------------
#  Предпросмотр (опционально, нужны numpy и Pillow)
# ---------------------------------------------------------------------------
def render_pose(L, R, W=240, H=240, color=(34, 230, 240)):
    import numpy as np
    buf = np.zeros((H, W, 3), dtype=np.float32)
    xs_all = (np.arange(W, dtype=np.float32) + 0.5)[None, :]
    ys_all = (np.arange(H, dtype=np.float32) + 0.5)[:, None]
    col = np.array(color, dtype=np.float32)
    for p in (L, R):
        cx, cy, hw, hh, r, ang, top_y, top_ang, top_bend, bot_y, bot_ang, bot_bend = p
        r = min(r, hw, hh)
        rad = math.radians(ang)
        ca, sa = math.cos(rad), math.sin(rad)
        ext = hw + hh + 4
        x0 = max(0, int(cx - ext)); x1 = min(W - 1, int(cx + ext))
        y0 = max(0, int(cy - ext)); y1 = min(H - 1, int(cy + ext))
        if x1 < x0 or y1 < y0:
            continue
        xs = xs_all[:, x0:x1 + 1]
        ys = ys_all[y0:y1 + 1, :]
        dx = xs - cx
        dy = ys - cy
        lx = dx * ca + dy * sa
        ly = -dx * sa + dy * ca
        qx = np.abs(lx) - (hw - r)
        qy = np.abs(ly) - (hh - r)
        ox = np.maximum(qx, 0.0)
        oy = np.maximum(qy, 0.0)
        inner = np.minimum(np.maximum(qx, qy), 0.0)
        d = np.sqrt(ox * ox + oy * oy) + inner - r
        u = np.clip(lx / hw, -1.0, 1.0)
        curve = 1.0 - u * u
        yU = -hh + 2.0 * hh * top_y + math.tan(math.radians(top_ang)) * lx + top_bend * hh * curve
        yL = hh - 2.0 * hh * bot_y + math.tan(math.radians(bot_ang)) * lx - bot_bend * hh * curve
        d = np.maximum(d, -(ly - yU))
        d = np.maximum(d, -(yL - ly))
        alpha = np.clip(0.5 - d, 0.0, 1.0)[..., None]
        region = buf[y0:y1 + 1, x0:x1 + 1]
        buf[y0:y1 + 1, x0:x1 + 1] = region * (1.0 - alpha) + col * alpha
    return np.clip(buf, 0, 255).astype(np.uint8)


def make_preview(outdir):
    from PIL import Image, ImageDraw
    os.makedirs(outdir, exist_ok=True)
    times = [500, 1100, 1700, 2400]
    tile, pad, label_h = 180, 6, 16
    # группы по 8 анимаций
    for gi in range(0, len(ANIMS), 8):
        group = ANIMS[gi:gi + 8]
        cols = len(times)
        rows = len(group)
        cw = tile + pad
        ch = tile + pad + label_h
        sheet = Image.new("RGB", (cols * cw + pad, rows * ch + pad), (24, 24, 24))
        dr = ImageDraw.Draw(sheet)
        for ri, (name, _) in enumerate(group):
            for ci, t in enumerate(times):
                # координаты в render_pose заданы под 240x240, рендерим 240 и масштабируем
                arr240 = render_pose(*pose_at(name, t), W=240, H=240)
                im = Image.fromarray(arr240, "RGB").resize((tile, tile), Image.LANCZOS)
                x = pad + ci * cw
                y = pad + ri * ch + label_h
                sheet.paste(im, (x, y))
                dr.text((x + 2, y - label_h + 2), f"{gi + ri + 1}. {name}  t={t}ms",
                        fill=(210, 210, 210))
        p = os.path.join(outdir, f"eyes_v2_sheet_{gi // 8 + 1:02d}.png")
        sheet.save(p)
        print("Preview:", p)
    # обзорная сетка 10x8 в момент 1100 мс
    cols, rows, tile = 10, 8, 128
    sheet = Image.new("RGB", (cols * tile, rows * tile), (18, 18, 18))
    for i, (name, _) in enumerate(ANIMS):
        arr = render_pose(*pose_at(name, 1100), W=240, H=240)
        im = Image.fromarray(arr, "RGB").resize((tile, tile), Image.LANCZOS)
        sheet.paste(im, ((i % cols) * tile, (i // cols) * tile))
    p = os.path.join(outdir, "eyes_v2_overview.png")
    sheet.save(p)
    print("Preview:", p)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", metavar="DIR", default=None)
    ap.add_argument("--inc", default=os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
        "main", "display", "eyes_anim_data.inc"))
    args = ap.parse_args()
    validate()
    emit_cpp(args.inc)
    if args.preview:
        make_preview(args.preview)


if __name__ == "__main__":
    main()
