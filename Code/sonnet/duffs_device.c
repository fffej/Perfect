/*
 * Duff's device (Tom Duff, 1983): a loop unrolled eight times, with a switch
 * that jumps into the middle of it to handle the remainder. This works because
 * case labels may appear almost anywhere inside the body of their switch,
 * including inside a nested loop.
 *
 * Duff's original wrote every value to one memory-mapped output register, so it
 * never incremented `to`. This version copies memory to memory, to show the
 * technique. In real code, use memcpy().
 *
 * Requires C99 or later. The program tests itself and exits with a nonzero
 * status on failure. To also check for invalid memory accesses and undefined
 * behavior, build and run it with GCC or Clang like this:
 *
 *   cc -std=c99 -Wall -Wextra -Wpedantic -g -fsanitize=address,undefined \
 *      -fno-sanitize-recover=all duff.c -o duff && ./duff
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

/* Mark intentional fallthrough. Not every compiler recognizes a comment, so use
 * an attribute where one is available. */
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

/* Copy `count` shorts from `from` to `to`. The regions must not overlap.
 * If `count` is zero, neither pointer is dereferenced. */
static void duff_copy(short *restrict to, const short *restrict from,
                      size_t count)
{
    if (count == 0)
        return; /* otherwise case 0 would copy eight elements */

    /* Round up without the overflow that (count + 7) / 8 could cause. */
    size_t passes = (count - 1) / 8 + 1;

    /* The first pass enters partway through the loop body. For example, a count
     * of 20 enters at case 4 and copies 4 + 8 + 8 elements. */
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
    GUARD = 8, /* room to catch an extra trip around the loop */
    BUF_LEN = GUARD + MAX_LEN + GUARD
};

static const short SENTINEL = -1; /* does not occur in the source data */

/* Copy `len` elements into the middle of a sentinel-filled buffer, then check
 * that they arrived and that every other element is untouched.
 * `len` must not exceed MAX_LEN. */
static bool check_length(const short *from, size_t len)
{
    short buf[BUF_LEN];

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = SENTINEL;

    duff_copy(buf + GUARD, from, len);

    for (size_t i = 0; i < BUF_LEN; i++) {
        const bool in_copy = i >= GUARD && i - GUARD < len;
        const short expected = in_copy ? from[i - GUARD] : SENTINEL;

        if (buf[i] != expected) {
            /* A negative offset means a write before the destination. */
            fprintf(stderr, "FAIL: len=%zu, offset=%d: got %d, want %d\n",
                    len, (int)i - GUARD, buf[i], expected);
            return false;
        }
    }
    return true;
}

int main(void)
{
    short from[MAX_LEN];

    /* Distinct values expose misplaced or repeated elements. */
    for (int i = 0; i < MAX_LEN; i++)
        from[i] = (short)i;

    /* Test every length, covering each remainder several times. */
    int failures = 0;
    for (size_t len = 0; len <= MAX_LEN; len++) {
        /* Take the last `len` elements, so that a sanitizer can catch any read
         * past the end of the source. */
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
