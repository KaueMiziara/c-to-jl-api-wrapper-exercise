/* Private helpers shared by the nimbus sources. Not installed, not exported. */
#ifndef NIMBUS_INTERNAL_H
#define NIMBUS_INTERNAL_H

#include "nimbus/core.h"

#if defined(__GNUC__)
#define NB_PRINTF_LIKE(fmt, args) __attribute__((format(printf, fmt, args)))
#else
#define NB_PRINTF_LIKE(fmt, args)
#endif

/* Formats the thread-local detail message and returns `status`, so callers can write
   `return nb_fail(NB_ERR_X, "...", ...);`. */
nb_status nb_fail(nb_status status, const char *fmt, ...) NB_PRINTF_LIKE(2, 3);

/* Shorthand for the NULL-argument check required on every pointer parameter. */
#define NB_CHECK_NULL(ptr, func)                                                                   \
    do {                                                                                           \
        if ((ptr) == NULL) {                                                                       \
            return nb_fail(NB_ERR_NULL_ARG, "%s: argument '%s' is NULL", func, #ptr);              \
        }                                                                                          \
    } while (0)

#endif /* NIMBUS_INTERNAL_H */
