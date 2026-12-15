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
