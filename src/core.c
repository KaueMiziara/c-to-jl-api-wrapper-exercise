#include "nimbus/core.h"

#include "internal.h"

#include <stdarg.h>
#include <stdio.h>

#define NB_ERROR_MESSAGE_CAPACITY 256

/* The only mutable global state in the library. */
static _Thread_local char nb_error_message[NB_ERROR_MESSAGE_CAPACITY];

nb_status nb_fail(nb_status status, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vsnprintf(nb_error_message, sizeof nb_error_message, fmt, args);
    va_end(args);
    return status;
}

const char *nb_status_string(nb_status status)
{
    switch (status) {
    case NB_OK:
        return "success";
    case NB_ERR_NULL_ARG:
        return "required pointer argument was NULL";
    case NB_ERR_INVALID_ARG:
        return "invalid argument";
    case NB_ERR_ALLOC:
        return "allocation failed";
    case NB_ERR_DOMAIN:
        return "evaluation point outside the valid domain";
    case NB_ERR_NOT_SORTED:
        return "abscissae not strictly increasing";
    case NB_ERR_SIZE:
        return "buffer too small";
    case NB_ERR_CALLBACK:
        return "user callback signalled failure";
    }
    return "unknown status";
}

const char *nb_last_error_message(void)
{
    return nb_error_message;
}

void nb_version(int *major, int *minor, int *patch)
{
    if (major != NULL) {
        *major = NB_VERSION_MAJOR;
    }
    if (minor != NULL) {
        *minor = NB_VERSION_MINOR;
    }
    if (patch != NULL) {
        *patch = NB_VERSION_PATCH;
    }
}
