#pragma once

#define RETURN_IF_FALSE(expr)                                                                      \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

#define RETURN_IF_NULL(expr)                                                                       \
    do {                                                                                           \
        if ((expr) == nullptr) {                                                                   \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

#define RETURN_IF_ZERO(expr)                                                                       \
    do {                                                                                           \
        if ((expr) == 0) {                                                                         \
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
