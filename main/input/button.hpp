#pragma once

#include <cstdint>

// Одна кнопка: короткое нажатие / долгое удержание.
namespace Button {

enum class Event { ShortPress, LongPress };
using Handler = void (*)(Event);

void init(int gpio, Handler handler);

} // namespace Button
