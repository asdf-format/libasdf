#pragma once

#include <assert.h>
#include <ctype.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Some versions of libfyaml.h started exporting its own internal
// ARRAY_SIZE macro, which it probably shouldn't do...
#ifdef ARRAY_SIZE
#undef ARRAY_SIZE
#endif

#include "asdf/util.h" // IWYU pragma: export


#if defined(__GNUC__) || defined(__clang__)
#define LIKELY(x) __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define LIKELY(x) (x)
#define UNLIKELY(x) (x)
#endif


#if defined(__GNUC__) || defined(__clang__)
#define UNUSED(x) x __attribute__((unused))
#else
#define UNUSED(x) (void)(x)
#endif


#if defined(__GNUC__) || defined(__clang__)
#define UNREACHABLE() \
    assert(false && "unreachable"); \
    __builtin_unreachable()
#else
#define UNREACHABLE() assert(false && "unreachable")
#endif


#define FIELD_SIZEOF(t, f) (sizeof(((t *)0)->f))


/* Number of elements in a fixed-size array */
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))


/* Cast memset to volatile to prevent opt-away */
#define ZERO_MEMORY(ptr, size) \
    do { \
        void *volatile _volatile_ptr = (ptr); \
        memset(_volatile_ptr, 0, (size)); \
    } while (0)


/*
 * Read sizeof(dst) bytes from src into dst without assuming src is aligned
 *
 * Block data is mapped at whatever offset it occupies in the file, so pointers
 * into it carry that offset's alignment.  Compilers lower a fixed-size memcpy
 * to the same load a typed dereference would use, so this costs nothing.
 */
#define LOAD_UNALIGNED(dst, src) memcpy(&(dst), (src), sizeof(dst))


/*
 * Saturating uint64_t arithmetic: return UINT64_MAX instead of wrapping
 *
 * Used for sizes computed from untrusted shapes, so that a size that does not
 * fit in 64 bits fails any check against a real data size rather than wrapping
 * to a small value that passes it.  Since a saturated operand stays saturated
 * (except when multiplied by zero), a chain of these saturates if any step
 * overflows.
 */
static inline uint64_t asdf_uint64_mul_sat(uint64_t lhs, uint64_t rhs) {
    if (rhs != 0 && lhs > UINT64_MAX / rhs)
        return UINT64_MAX;

    return lhs * rhs;
}


static inline uint64_t asdf_uint64_add_sat(uint64_t lhs, uint64_t rhs) {
    if (lhs > UINT64_MAX - rhs)
        return UINT64_MAX;

    return lhs + rhs;
}


/*
 * Floor division and modulus: the quotient is rounded toward negative
 * infinity, and the modulus takes the sign of the divisor
 *
 * C's integer ``/`` and ``%`` (and `lldiv`) truncate toward zero instead,
 * which gives the wrong return value for negative dividends.
 */
static inline int64_t asdf_floor_div(int64_t num, int64_t den) {
    int64_t quot = num / den;
    return (num % den != 0 && ((num < 0) != (den < 0))) ? quot - 1 : quot;
}


static inline int64_t asdf_floor_mod(int64_t num, int64_t den) {
    return num - (asdf_floor_div(num, den) * den);
}


/*
 * Bounded string scanning
 *
 * These scan text in the range [ptr, end), which need not be NUL-terminated
 * (e.g. scalar text from libfyaml), and never read at or past ``end``.  Unlike
 * `strtol` and `sscanf` they accept no implicit leading whitespace or sign,
 * and they do not depend on the current locale.
 */

/* Return ptr advanced past any spaces and tabs */
static inline const char *asdf_skip_blank(const char *ptr, const char *end) {
    while (ptr < end && (*ptr == ' ' || *ptr == '\t'))
        ptr++;

    return ptr;
}


/* If the next character is chr advance *ptr past it and return true */
static inline bool asdf_scan_char(const char **ptr, const char *end, char chr) {
    if (*ptr >= end || **ptr != chr)
        return false;

    (*ptr)++;
    return true;
}


/*
 * Scan an unsigned decimal integer of min_digits to max_digits digits
 *
 * On success *ptr is advanced past the digits and, if out is not NULL, the
 * value is stored in it.  Fails without advancing *ptr if there are fewer than
 * min_digits digits or, when out is not NULL, if the value overflows an int.
 * Any digits after the first max_digits are left unscanned.
 */
static inline bool asdf_scan_uint(
    const char **ptr, const char *end, size_t min_digits, size_t max_digits, int *out) {
    const char *cur = *ptr;
    size_t ndigits = 0;
    int val = 0;
    int digit = 0;

    while (cur < end && ndigits < max_digits && isdigit((unsigned char)*cur)) {
        if (out) {
            digit = *cur - '0';

            if (val > (INT_MAX - digit) / 10)
                return false;

            val = (val * 10) + digit;
        }

        cur++;
        ndigits++;
    }

    if (ndigits < min_digits)
        return false;

    *ptr = cur;

    if (out)
        *out = val;

    return true;
}


ASDF_LOCAL size_t asdf_util_get_total_memory(void);


/**
 * Concatenate two NULL-terminated arrays returning a new array.
 *
 * Elements from ``src`` are appended to ``dst`` and the new address
 * of the destination array is returned (via ``realloc``).  ``dst``
 * may be NULL, in which case a fresh array containing a copy of
 * ``src`` is allocated.  Returns NULL on OOM.
 */
ASDF_LOCAL void **asdf_array_concat(void **dst, const void **src);


// Portable-enough way to get the maximum off_t on the system
// Very weird that POSIX does not just define this
#define ASDF_OFF_MAX (size_t)(((uintmax_t)1 << (sizeof(off_t) * CHAR_BIT - 1)) - 1)
