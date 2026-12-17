#pragma once

#define RETURN_IF_FALSE(...)                                                                       \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

#define RETURN_IF_TRUE(...)                                                                        \
    do {                                                                                           \
        if (__VA_ARGS__) {                                                                         \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

#define RETURN_IF_TRUE_CONSTEXPR(...)                                                              \
    do {                                                                                           \
        if constexpr (__VA_ARGS__) {                                                               \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

#define RETURN_IF_NULL(...)                                                                        \
    do {                                                                                           \
        if ((__VA_ARGS__) == nullptr) {                                                            \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

#define RETURN_IF_ZERO(...)                                                                        \
    do {                                                                                           \
        if ((__VA_ARGS__) == 0) {                                                                  \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

#define CLAMP_VALUE(value, low, high)                                                              \
    do {                                                                                           \
        if ((value) < (low)) {                                                                     \
            (value) = (low);                                                                       \
        } else if ((value) > (high)) {                                                             \
            (value) = (high);                                                                      \
        }                                                                                          \
    } while (0)

#define ISP_APPLY(condition, ...)                                                                  \
    do {                                                                                           \
        if constexpr (condition)                                                                   \
            return (__VA_ARGS__);                                                                  \
        else                                                                                       \
            return true;                                                                           \
    } while (0)

#define ISP_APPLY_OR(condition, fallback, ...)                                                     \
    do {                                                                                           \
        if constexpr (condition)                                                                   \
            return (__VA_ARGS__);                                                                  \
        else                                                                                       \
            return (fallback);                                                                     \
    } while (0)

#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            Error_Handler();                                                                       \
        }                                                                                          \
    } while (0)
