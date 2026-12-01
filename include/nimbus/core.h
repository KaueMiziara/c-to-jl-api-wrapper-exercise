/**
 * @file core.h
 * @brief Status codes, error reporting and version information shared by all nimbus modules.
 */
#ifndef NIMBUS_CORE_H
#define NIMBUS_CORE_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @def NB_API
 * @brief Marks a declaration as part of the exported public API of libnimbus.
 *
 * The library is built with hidden symbol visibility by default; only declarations carrying
 * this macro are exported from the shared object.
 */
#if defined(_WIN32)
#if defined(NB_BUILDING_LIBRARY)
#define NB_API __declspec(dllexport)
#else
#define NB_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) && __GNUC__ >= 4
#define NB_API __attribute__((visibility("default")))
#else
#define NB_API
#endif

/** @brief Major version of the library. */
#define NB_VERSION_MAJOR 0
/** @brief Minor version of the library. */
#define NB_VERSION_MINOR 1
/** @brief Patch version of the library. */
#define NB_VERSION_PATCH 0

/**
 * @brief Status code returned by every fallible nimbus function.
 *
 * On any value other than ::NB_OK, a human-readable detail message is available from
 * nb_last_error_message() on the same thread.
 */
typedef enum {
    NB_OK = 0,          /**< Success. */
    NB_ERR_NULL_ARG,    /**< A required pointer argument was NULL. */
    NB_ERR_INVALID_ARG, /**< Argument out of its valid set (e.g. bad enum, n too small). */
    NB_ERR_ALLOC,       /**< Memory allocation failed. */
    NB_ERR_DOMAIN,      /**< Evaluation point outside the valid domain. */
    NB_ERR_NOT_SORTED,  /**< Input abscissae are not strictly increasing. */
    NB_ERR_SIZE,        /**< A caller-provided buffer is too small. */
    NB_ERR_CALLBACK     /**< A user callback signalled failure. */
} nb_status;

/**
 * @brief Returns a short, static description of a status code.
 *
 * @param status Any value; unknown values yield "unknown status".
 * @return A pointer to a static string with program lifetime. Never NULL. Do not free.
 */
NB_API const char *nb_status_string(nb_status status);

/**
 * @brief Returns the detail message of the last failing nimbus call on the calling thread.
 *
 * The message is stored in thread-local storage. Successful calls do not clear it.
 *
 * @return A pointer to a thread-local, NUL-terminated buffer; "" if no call has failed on this
 *         thread yet. The pointer stays valid for the lifetime of the thread, but its contents
 *         are overwritten by the next failing nimbus call on the same thread. Do not free.
 */
NB_API const char *nb_last_error_message(void);

/**
 * @brief Reports the runtime version of the library.
 *
 * Any of the output pointers may be NULL, in which case that component is not written.
 *
 * @param[out] major Receives the major version.
 * @param[out] minor Receives the minor version.
 * @param[out] patch Receives the patch version.
 */
NB_API void nb_version(int *major, int *minor, int *patch);

#ifdef __cplusplus
}
#endif

#endif /* NIMBUS_CORE_H */
