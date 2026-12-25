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

    /* The first pass copies count % 8 elements, or eight if that is zero. The
     * switch does this by choosing where to enter the loop. Later passes jump
     * back to the `do`, ignoring the case labels. For example, a count of 20
     * has a remainder of 4, so it enters at case 4 and makes three passes,
     * copying 4 + 8 + 8 elements. */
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

    short actual[BUF_LEN];
    short expected[BUF_LEN];
    for (size_t i = 0; i < BUF_LEN; i++)
        actual[i] = expected[i] = SENTINEL;

    /* An exact-size allocation lets a sanitizer catch reads on either side of
     * the source. An empty copy uses null for both pointers. */
    short *from = NULL;
    short *to = NULL;
    if (len > 0) {
        from = malloc(len * sizeof *from);
        if (from == NULL) {
            fprintf(stderr, "FAIL: len=%zu: out of memory\n", len);
            return false;
        }
        to = actual + GUARD;
    }

    /* Distinct values expose misplaced or repeated elements. */
    for (size_t i = 0; i < len; i++)
        from[i] = expected[GUARD + i] = (short)i;

    duff_copy(to, from, len);
    free(from);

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

/* An empty copy must also write nothing when the pointers are valid. */
static bool check_empty_with_valid_pointers(void)
{
    const short from = 0;
    short to = SENTINEL;

    duff_copy(&to, &from, 0);

    if (to != SENTINEL) {
        fprintf(stderr, "FAIL: empty copy wrote to the destination\n");
        return false;
    }
    return true;
}

int main(void)
{
    /* Keep going after a failure to show which lengths are affected. */
    int checks = 0;
    int failures = 0;
    for (size_t len = 0; len <= MAX_LEN; len++) {
        checks++;
        if (!check_length(len))
            failures++;
    }

    checks++;
    if (!check_empty_with_valid_pointers())
        failures++;

    if (failures > 0) {
        fprintf(stderr, "FAIL: %d of %d checks failed\n", failures, checks);
        return EXIT_FAILURE;
    }

    printf("OK: all %d checks passed (lengths 0 to %d)\n", checks, MAX_LEN);
    return EXIT_SUCCESS;
}
