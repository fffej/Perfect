/*
 * Duff's device (Tom Duff, 1983) is an unrolled loop with a switch that jumps
 * into the middle of it, so the remainder needs no second loop. This is legal
 * because a case label may appear inside a statement nested within its switch,
 * including the body of a loop.
 *
 * Duff wrote to a memory-mapped output register, so his destination pointer was
 * never incremented, and his version required a positive count. This one copies
 * memory to memory and accepts a count of zero. It has the same effect as
 *
 *     while (count-- > 0)
 *         *to++ = *from++;
 *
 * but tests the loop condition only once for every 8 elements. It demonstrates
 * the technique. In real code, use memcpy(), which is clearer and which
 * compilers and C libraries can optimize for the target machine.
 *
 * Requires C99 or later. The program tests itself and exits with a nonzero
 * status on failure. To also check for invalid memory accesses and undefined
 * behavior, build and run it with GCC or Clang like this:
 *
 *   cc -std=c99 -Wall -Wextra -Wpedantic -Wimplicit-fallthrough -Werror -g \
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

/* Copy `count` elements (not bytes) from `from` to `to`. Both regions must hold
 * at least `count` elements and must not overlap. If `count` is zero, neither
 * pointer is used, so both may be null. */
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

    /* The first pass enters partway through the loop and copies count % 8
     * elements, or 8 if the remainder is zero. Later passes start at the top,
     * where the case labels have no effect. For example, a count of 20 enters
     * at case 4 and makes three passes, copying 4 + 8 + 8 elements. */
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

/* Test dimensions, in elements. */
enum {
    MAX_LEN = 1024, /* every remainder, over many passes */
    GUARD = 8,      /* room to detect a whole pass of stray writes */
    BUF_LEN = GUARD + MAX_LEN + GUARD,
    SENTINEL = -1   /* does not occur in the source data */
};

/* Copy `len` elements into the middle of a sentinel-filled buffer, then check
 * that they arrived and that the elements around them are untouched.
 * `len` must not exceed MAX_LEN. */
static bool check_length(size_t len)
{
    assert(len <= MAX_LEN);

    short actual[BUF_LEN];
    short expected[BUF_LEN];
    for (size_t i = 0; i < BUF_LEN; i++)
        actual[i] = expected[i] = SENTINEL;

    /* An exact-size allocation lets a sanitizer catch out-of-bounds reads.
     * An empty copy has no source data, so `source` stays null. */
    short *source = NULL;
    if (len > 0) {
        source = malloc(len * sizeof *source);
        if (source == NULL) {
            fprintf(stderr, "FAIL: len=%zu: out of memory\n", len);
            return false;
        }
    }

    /* Distinct values expose misplaced or repeated elements. */
    for (size_t i = 0; i < len; i++)
        source[i] = expected[GUARD + i] = (short)i;

    duff_copy(actual + GUARD, source, len);
    free(source);

    for (size_t i = 0; i < BUF_LEN; i++) {
        if (actual[i] != expected[i]) {
            /* Offsets are relative to the start of the destination. Those
             * below zero or at least `len` indicate a stray write. */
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
    /* An empty copy must also accept null pointers for both arguments. */
    duff_copy(NULL, NULL, 0);

    /* Keep going after a failure to show which lengths are affected. */
    size_t failures = 0;
    for (size_t len = 0; len <= MAX_LEN; len++) {
        if (!check_length(len))
            failures++;
    }

    if (failures > 0) {
        fprintf(stderr, "FAIL: %zu of %d lengths failed\n",
                failures, MAX_LEN + 1);
        return EXIT_FAILURE;
    }

    printf("OK: all checks passed (lengths 0 to %d)\n", MAX_LEN);
    return EXIT_SUCCESS;
}
