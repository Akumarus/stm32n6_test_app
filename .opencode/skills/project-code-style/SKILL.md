---
name: Project Code Style
description: Правила работы с кодом проекта stm32n6_test_app — проверка входных параметров через макросы bsp/macro.hpp, стиль драйверов/ISP/HAL и сборка
---

# Работа с кодом проекта stm32n6_test_app

Применяй этот скилл при изменении C/C++ кода в проекте (STM32N6, FSBL, драйверы сенсоров, USB-протокол, ISP/DCMIPP, UI, камера).

## Проверка входных параметров

Все проверки входных параметров в функциях, возвращающих `bool`, оборачиваются в макросы из `bsp/macro.hpp` — не пиши обычные `if (!param) return false;` и `if (param == nullptr) return false;`.

Основные макросы:

- `RETURN_IF_FALSE(expr)` — вернуть `false`, если условие ложно.
- `RETURN_IF_TRUE(expr)` — вернуть `false`, если условие истинно.
- `RETURN_IF_TRUE_CONSTEXPR(expr)` — compile-time проверка для `if constexpr`.
- `RETURN_IF_NULL(ptr)` — проверка указателя на `nullptr`.
- `RETURN_IF_ZERO(value)` — проверка значения на ноль.
- `CLAMP_VALUE(value, low, high)` — ограничение значения диапазоном.
- `ISP_APPLY(condition, ...)` / `ISP_APPLY_OR(condition, fallback, ...)` — условный вызов методов ISP по `requires`-возможностям пайпа.
- `CHECK(expr)` — проверка критического условия с вызовом `Error_Handler()` (для мест, где нельзя вернуть `bool`).

Правила:

- Проверяй входные параметры в начале публичных методов через `RETURN_IF_NULL`, `RETURN_IF_ZERO`, `RETURN_IF_TRUE`, `RETURN_IF_FALSE` и т.п. по смыслу.
- Для ограничения числовых параметров используй `CLAMP_VALUE`, а не ручные `if (v < min) v = min;`.
- Сохраняй существующий стиль слоёв: CRTP/`Impl`-методы, `static bool config(...)`, `requires(Caps::...)`, `IspBase`, `Gpio`, `I2c`/`Sccb`, `Csi`, `Video`, `Cam`.
- В HAL-обёртках проверяй результат вызова через `RETURN_IF_FALSE(HAL_... == HAL_OK)` и т.п.
- Не добавляй в CMake отладочные опции и временные макросы без необходимости; новые исходники/инклюды добавляй в `FSBL/CMakeLists.txt`.
- Комментарии и пользовательские строки — на русском, идентификаторы — на английском.
- Не используй исключения, RTTI и динамическое выделение памяти в прошивке.
- После изменений проверяй сборку: `cmake --build build/Debug -j4`.
