/*
 * Duff's device (Tom Duff, 1983): a loop unrolled eight times, with a switch
 * that jumps into the middle of it to handle the remainder. This works because
 * case labels may appear almost anywhere inside the body of their switch,
 * including inside a nested loop.
 *
 * Duff's original wrote every value to one memory-mapped output register, so it
 * never incremented `to`. This version copies memory to memory, to show the
 * technique. In real code, use memcpy(), which is clearer and which compilers
 * and C libraries can optimize for the target machine.
 *
 * Requires C99 or later. The program tests itself and exits with a nonzero
 * status on failure. To also check for invalid memory accesses and undefined
 * behavior, build and run it with GCC or Clang like this:
 *
 *   cc -std=c99 -Wall -Wextra -Wpedantic -Werror -g \
 *      -fsanitize=address,undefined -fno-sanitize-recover=all \
 *      duff.c -o duff && ./duff
 */
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

/* Mark intentional fallthrough, using an attribute where one is available. */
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

/* Copy `count` shorts from `from` to `to`. Both regions must hold at least
 * `count` elements and must not overlap. If `count` is zero, neither pointer is
 * used, so both may be null. */
static void duff_copy(short *restrict to, const short *restrict from,
                      size_t count)
{
    /* The loop below always copies at least one element. */
    if (count == 0)
        return;

    assert(to != NULL);
    assert(from != NULL);

    /* Divide by 8, rounding up. The usual (count + 7) / 8 could wrap around. */
    size_t passes = (count - 1) / 8 + 1;

    /* The first pass copies the remainder, count % 8, or a full eight if the
     * remainder is zero. The switch does this by choosing where to enter the
     * loop. Later passes jump back to the top of the `do`, ignoring the case
     * labels. For example, a count of 20 enters at case 4 and copies 4 + 8 + 8
     * elements. A count of 16 enters at case 0 and copies 8 + 8. */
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
    MAX_LEN = 40, /* covers each remainder several times */
    GUARD = 8,    /* room to detect a whole pass of stray writes */
    BUF_LEN = GUARD + MAX_LEN + GUARD,
    SENTINEL = -1 /* does not occur in the source data */
};

/* Copy `len` elements into the middle of a sentinel-filled buffer, then check
 * that they arrived and that the elements around them are untouched.
 * `len` must not exceed MAX_LEN. */
static bool check_length(size_t len)
{
    assert(len <= MAX_LEN);

    /* An exact-size allocation lets a sanitizer catch reads on either side of
     * the source. An empty source is represented by a null pointer. */
    short *from = NULL;
    if (len > 0) {
        from = malloc(len * sizeof *from);
        if (from == NULL) {
            fprintf(stderr, "FAIL: len=%zu: out of memory\n", len);
            return false;
        }
    }

    short actual[BUF_LEN];
    short expected[BUF_LEN];
    for (size_t i = 0; i < BUF_LEN; i++)
        actual[i] = expected[i] = SENTINEL;

    /* Distinct values expose misplaced or repeated elements. */
    for (size_t i = 0; i < len; i++)
        from[i] = expected[GUARD + i] = (short)i;

    /* With nothing to copy, the destination may be null too. */
    short *to = len > 0 ? actual + GUARD : NULL;
    duff_copy(to, from, len);
    free(from);

    for (size_t i = 0; i < BUF_LEN; i++) {
        if (actual[i] != expected[i]) {
            /* A negative offset means a write before the destination. */
            ptrdiff_t offset = (ptrdiff_t)i - GUARD;
            fprintf(stderr, "FAIL: len=%zu, offset=%td: got %d, want %d\n",
                    len, offset, actual[i], expected[i]);
            return false; /* one report per length is enough */
        }
    }

    return true;
}

int main(void)
{
    /* Keep going after a failure to show which lengths are affected. */
    int failures = 0;
    for (size_t len = 0; len <= MAX_LEN; len++) {
        if (!check_length(len))
            failures++;
    }

    if (failures > 0) {
        fprintf(stderr, "FAIL: %d of %d lengths failed\n",
                failures, MAX_LEN + 1);
        return EXIT_FAILURE;
    }

    printf("OK: lengths 0 to %d copied correctly\n", MAX_LEN);
    return EXIT_SUCCESS;
}
