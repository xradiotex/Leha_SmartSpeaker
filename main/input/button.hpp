#pragma once

#include <cstdint>

// Кнопка: короткое нажатие / двойной клик / долгое удержание.
namespace Button {

enum class Event { ShortPress, DoubleClick, LongPress };
using Handler = void (*)(Event);

void init(int gpio, Handler handler);

} // namespace Button
