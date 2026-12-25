/*
 * Duff's device (Tom Duff, 1983): a loop unrolled eight times, with a switch
 * that jumps into the middle of it to handle the remainder. Unrolling means the
 * loop condition is tested once per eight copies instead of once per copy. The
 * jump works because case labels may appear almost anywhere inside the body of
 * their switch, including inside a nested loop.
 *
 * Duff's original wrote every value to a single memory-mapped output register,
 * so `to` was never incremented. This version is a memory-to-memory copy.
 * It is here to show the technique. In real code, use memcpy(), which states
 * the intent directly and lets the compiler and library choose how to copy.
 *
 * Requires C99 or later. The program tests itself and exits with a nonzero
 * status on failure. To also stop on detected invalid memory accesses and
 * undefined behavior, build and run with GCC or Clang like this:
 *
 *   cc -std=c99 -Wall -Wextra -Wpedantic -g -fsanitize=address,undefined \
 *      -fno-sanitize-recover=all duff.c -o duff && ./duff
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

/* Mark intentional fallthrough. An attribute is used where available, since not
 * every compiler recognizes a "fall through" comment. Elsewhere this expands to
 * a statement that does nothing. */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L
#  define FALLTHROUGH [[fallthrough]]
#elif defined(__has_attribute)
#  if __has_attribute(fallthrough)
#    define FALLTHROUGH __attribute__((fallthrough))
#  endif
#endif
#ifndef FALLTHROUGH
#  define FALLTHROUGH ((void)0)
#endif

/* Copy `count` shorts from `from` to `to`. Both must be valid for `count`
 * elements, and the two regions must not overlap. If `count` is zero, neither
 * pointer is dereferenced. */
static void duff_copy(short *restrict to, const short *restrict from,
                      size_t count)
{
    if (count == 0)
        return; /* otherwise case 0 would copy eight elements */

    /* Number of passes, rounded up. Unlike (count + 7) / 8, this cannot
     * overflow. */
    size_t passes = (count - 1) / 8 + 1;

    /* The first pass enters the loop body partway through, and every later
     * pass runs all eight copies. For example, a count of 20 enters at case 4
     * and copies 4 + 8 + 8 elements. A remainder of 0 means the first pass is
     * a full one too. */
    switch (count % 8) {
    case 0: do { *to++ = *from++; FALLTHROUGH;
    case 7:      *to++ = *from++; FALLTHROUGH;
    case 6:      *to++ = *from++; FALLTHROUGH;
    case 5:      *to++ = *from++; FALLTHROUGH;
    case 4:      *to++ = *from++; FALLTHROUGH;
    case 3:      *to++ = *from++; FALLTHROUGH;
    case 2:      *to++ = *from++; FALLTHROUGH;
    case 1:      *to++ = *from++;
            } while (--passes > 0);
    }
}

enum {
    MAX_LEN = 40,
    GUARD = 8, /* one full pass, to catch an extra trip around the loop */
    BUF_LEN = GUARD + MAX_LEN + GUARD,
    SENTINEL = -1 /* must not occur in the source data */
};

/* Copy `len` elements into the middle of a sentinel-filled buffer, then check
 * that they arrived and that the elements on both sides are untouched.
 * `len` must not exceed MAX_LEN. */
static bool check_length(const short *from, size_t len)
{
    short buf[BUF_LEN];

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = SENTINEL;

    short *const to = buf + GUARD;
    duff_copy(to, from, len);

    /* Offsets are relative to the start of the destination, so a negative
     * value means an underrun. */
    for (int offset = -GUARD; offset < MAX_LEN + GUARD; offset++) {
        const bool in_copy = offset >= 0 && (size_t)offset < len;
        const short expected = in_copy ? from[offset] : (short)SENTINEL;

        if (to[offset] != expected) {
            fprintf(stderr, "FAIL: len=%zu, offset=%d: got %d, want %d\n",
                    len, offset, to[offset], expected);
            return false; /* the first mismatch is enough for this length */
        }
    }
    return true;
}

/* Check every length from 0 to MAX_LEN, which covers each remainder several
 * times. Every failing length is reported, to help reveal any pattern. */
int main(void)
{
    short from[MAX_LEN];

    /* Every value is distinct, so misplaced or repeated elements show up. */
    for (int i = 0; i < MAX_LEN; i++)
        from[i] = (short)i;

    int failures = 0;
    for (size_t len = 0; len <= MAX_LEN; len++) {
        /* Use the last `len` elements, so that reading past the end of the
         * source also reads past the array, where a sanitizer can see it. */
        if (!check_length(from + (MAX_LEN - len), len))
            failures++;
    }

    if (failures > 0) {
        fprintf(stderr, "%d of %d lengths failed\n", failures, MAX_LEN + 1);
        return EXIT_FAILURE;
    }

    printf("OK: lengths 0 to %d copied correctly\n", MAX_LEN);
    return EXIT_SUCCESS;
}
