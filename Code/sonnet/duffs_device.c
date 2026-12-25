/*
 * Duff's device (Tom Duff, 1983): a loop unrolled eight times, with a switch
 * that jumps into the middle of it to handle the remainder.
 *
 * Duff's original wrote every value to a single memory-mapped output register,
 * so `to` was never incremented. This version is a memory-to-memory copy.
 * In real code, use memcpy(). This is here to show the technique.
 *
 * Requires C99 or later.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

/* Tell the compiler that falling through to the next case is intentional.
 * An attribute is used where available, since not every compiler recognizes a
 * "fall through" comment. */
#if defined(__has_attribute)
#  if __has_attribute(fallthrough)
#    define FALLTHROUGH __attribute__((fallthrough))
#  endif
#endif
#ifndef FALLTHROUGH
#  define FALLTHROUGH ((void)0) /* fall through */
#endif

/* Copy `count` shorts from `from` to `to`. The arrays must not overlap. */
static void duff_copy(short *restrict to, const short *restrict from,
                      size_t count)
{
    if (count == 0)
        return; /* otherwise case 0 would copy eight elements */

    /* Number of passes, rounded up. Cannot overflow, since count > 0. */
    size_t passes = (count - 1) / 8 + 1;

    /* The case labels are inside the do-while: the first pass starts partway
     * through the body, and every later pass runs all eight copies. A
     * remainder of 0 means the first pass is a full one too. */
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

enum { MAX_LEN = 40, GUARD = 8, SENTINEL = -1 };

/* Copy `len` elements into the middle of a sentinel-filled buffer, then check
 * that they arrived and that the guard regions on both sides are untouched.
 * `len` must not exceed MAX_LEN. */
static bool check_length(const short *from, size_t len)
{
    short buf[GUARD + MAX_LEN + GUARD];
    const size_t capacity = sizeof buf / sizeof buf[0];

    for (size_t i = 0; i < capacity; i++)
        buf[i] = SENTINEL;

    duff_copy(buf + GUARD, from, len);

    for (size_t i = 0; i < capacity; i++) {
        const bool copied = i >= GUARD && i < GUARD + len;
        const short expected = copied ? from[i - GUARD] : SENTINEL;

        if (buf[i] != expected) {
            fprintf(stderr,
                    "FAIL: len=%zu, buffer index=%zu: got %d, want %d\n",
                    len, i, buf[i], expected);
            return false;
        }
    }
    return true;
}

/* Check every length from 0 to MAX_LEN, which covers each remainder several
 * times. */
int main(void)
{
    short from[MAX_LEN];

    for (size_t i = 0; i < MAX_LEN; i++)
        from[i] = (short)i;

    for (size_t len = 0; len <= MAX_LEN; len++) {
        if (!check_length(from, len))
            return EXIT_FAILURE;
    }

    printf("OK: lengths 0 to %d copied correctly\n", MAX_LEN);
    return EXIT_SUCCESS;
}
