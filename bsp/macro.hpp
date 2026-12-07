#pragma once

#define RETURN_IF_FALSE(expr)                                                                      \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            return false;                                                                          \
        }                                                                                          \
    } while (0)
