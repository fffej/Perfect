/*
 * Duff's device (Tom Duff, 1983), with an exhaustive test.
 *
 * duff_copy(to, from, count) copies `count` shorts, unrolled UNROLL ways. A
 * switch on count % UNROLL jumps into the middle of a do-while loop. The first
 * pass copies the remainder (or a full UNROLL if the remainder is zero). Every
 * later pass copies a full UNROLL. `to` and `from` must not overlap, as the
 * `restrict` qualifiers promise.
 *
 * The test runs every count n in [0, MAX_LEN] from every source offset in
 * [0, UNROLL) to every destination offset in [0, UNROLL): TOTAL_CASES cases.
 * Each case checks three things:
 *
 *   - Destination. The copy writes into a heap buffer ringed by sentinel
 *     shorts. The copied range must hold the expected values, and every other
 *     slot must still hold SENTINEL, so a stray write inside the buffer is
 *     caught. Writes outside the buffer are reported by AddressSanitizer.
 *   - Source reads. The source is its own heap block of exactly soff + n shorts
 *     (at least one). AddressSanitizer aborts on any read past the block, so a
 *     run that finishes under ASan has no overreads. Value checks cannot see
 *     overreads, so the harness refuses to run without ASan.
 *   - Source writes. The source is re-checked after the copy, so a write
 *     anywhere in it is caught.
 *
 * Source values are all distinct, so copying from the wrong place fails. An
 * empty copy reads nothing, so its source pointer is one past the end of its
 * block, and any read through it is out of bounds.
 *
 * Before the real run, each mutant (a deliberately broken copy) must be
 * rejected in exactly the cases where it is wrong, and accepted everywhere
 * else. This shows that the harness can fail, and that it fails in the right
 * places.
 *
 * Build and run:
 *   cc -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined duff_test.c -o duff_test
 *   ./duff_test
 */
#include <assert.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdnoreturn.h>

enum {
    UNROLL      = 8,
    MAX_LEN     = 40,                       /* largest count tested */

    /* Sentinel shorts kept before dst[0] and after the copy area. */
    GUARD       = 8,
    MAX_HEAD    = GUARD + UNROLL - 1,       /* largest index of dst[0] in buf */
    SRC_LIMIT   = UNROLL - 1 + MAX_LEN,     /* every source index is below this */

    /* The out-of-bounds mutants can write at dst[MAX_LEN], which is index
     * MAX_HEAD + MAX_LEN. The trailing guard starts just after that slot. */
    BUF_LEN     = MAX_HEAD + MAX_LEN + 1 + GUARD,

    MAX_REPORTS = 20,                       /* mismatches printed per suite */
    WHY_LEN     = 128,                      /* room for one failure description */

    /* Source value i is SRC_STEP * i + SRC_OFFSET. */
    SRC_STEP    = 3,
    SRC_OFFSET  = -50,
    SRC_TOP     = SRC_STEP * (SRC_LIMIT - 1) + SRC_OFFSET,

    SENTINEL    = 12345,                    /* marks untouched destination and spare slots */
    CLOBBER     = 0                         /* value written by the out-of-bounds mutants */
};

#define TOTAL_CASES ((size_t)UNROLL * (MAX_LEN + 1) * UNROLL)
#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

/* duff_copy()'s case labels are written out for exactly UNROLL == 8. */
static_assert(UNROLL == 8, "duff_copy's case labels are written for UNROLL == 8");

/* At least two full passes must be tested, so the loop body runs more than
 * once for some remainders. */
static_assert(MAX_LEN >= 2 * UNROLL, "MAX_LEN must cover several passes");

/* The out-of-bounds mutants write one short before and one short after the
 * copy, so the buffer needs guard room on both sides of dst. */
static_assert(GUARD >= 1, "GUARD must hold the out-of-bounds writes of the mutants");

/* Source values must be distinct, so the step must be positive. */
static_assert(SRC_STEP > 0, "source values must be distinct");

/* With a positive step, the smallest source value is SRC_OFFSET and the
 * largest is SRC_TOP. Both must fit in a short. */
static_assert(SRC_OFFSET >= SHRT_MIN && SRC_TOP <= SHRT_MAX,
              "source values must fit in a short");

/* The sentinel must fit in a short and lie above every source value, so it
 * can never be mistaken for copied data. */
static_assert(SENTINEL <= SHRT_MAX && SENTINEL > SRC_TOP,
              "SENTINEL must fit in a short and lie above the source range");

/* CLOBBER must fit in a short, differ from the sentinel, and differ from every
 * source value. Otherwise a clobbered slot could pass a check that expects a
 * copied value or the sentinel. */
static_assert(CLOBBER >= SHRT_MIN && CLOBBER <= SHRT_MAX,
              "CLOBBER must fit in a short");
static_assert(CLOBBER != SENTINEL,
              "CLOBBER must differ from SENTINEL, or a clobber would go unseen");
static_assert(CLOBBER < SRC_OFFSET || CLOBBER > SRC_TOP
              || (CLOBBER - SRC_OFFSET) % SRC_STEP != 0,
              "CLOBBER must not equal any source value, or a clobber could match");

/* Without the attribute, -Wimplicit-fallthrough may still warn, and -Werror
 * turns that into a build failure. */
#if defined(__has_attribute)
#  if __has_attribute(fallthrough)
#    define FALL_THROUGH __attribute__((fallthrough))
#  endif
#endif
#ifndef FALL_THROUGH
#  define FALL_THROUGH ((void)0)
#endif

/* Detects AddressSanitizer, so main() can refuse to run without it. */
#if defined(__SANITIZE_ADDRESS__)
#  define HAVE_ASAN 1
#elif defined(__has_feature)
#  if __has_feature(address_sanitizer)
#    define HAVE_ASAN 1
#  endif
#endif
#ifndef HAVE_ASAN
#  define HAVE_ASAN 0
#endif

/* Prints a message to stderr and exits. Used for internal errors and for
 * running out of memory, which say nothing about the copy under test. */
static noreturn void fatal(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    exit(EXIT_FAILURE);
}

/* One test case: copy n shorts from source offset soff to destination offset doff. */
typedef struct {
    size_t soff;
    size_t n;
    size_t doff;
} copy_case;

/* A copy routine under test. */
typedef void (*copy_fn)(short *restrict to, const short *restrict from, size_t count);

/* Says whether the harness must reject a case. */
typedef bool (*reject_pred)(const copy_case *c);

/* A copy routine, paired with the predicate that says where it must be rejected. */
typedef struct {
    const char *name;
    copy_fn copy;
    reject_pred should_reject;
} mutant;

/* Outcome of one suite run. */
typedef struct {
    size_t cases;       /* cases run */
    size_t rejected;    /* cases the harness rejected */
    size_t mismatches;  /* cases whose outcome differed from the prediction */
} suite_result;

/* Value stored at source index i. Exits if i is out of range. This is an
 * explicit check rather than assert(), so it holds under NDEBUG too. */
static short source_value(size_t i)
{
    if (i >= SRC_LIMIT)
        fatal("internal error: source index %zu out of range\n", i);
    return (short)(SRC_STEP * (int)i + SRC_OFFSET);
}

/* Index of dst[0] within the destination buffer. */
static size_t head_of(const copy_case *c)
{
    return GUARD + c->doff;
}

/* Length of the source block: the soff shorts before the copy start, plus the
 * n shorts that are copied. */
static size_t src_extent_of(const copy_case *c)
{
    return c->soff + c->n;
}

/* Copies count shorts from `from` to `to`.
 *
 * The switch jumps to case count % UNROLL, so the first pass copies the
 * remainder. If the remainder is zero, it jumps to case 0, so the first pass
 * copies a full UNROLL. Every later pass copies a full UNROLL.
 *
 * The fall-throughs are intentional. The case labels sit inside the do-while
 * body, which is why they are not indented like ordinary switch cases. */
static void duff_copy(short *restrict to, const short *restrict from, size_t count)
{
    /* A zero count must return early. Otherwise the zero remainder would
     * enter at case 0 and copy a full UNROLL, and the pass counter would
     * wrap around below. */
    if (count == 0)
        return;

    const size_t rem = count % UNROLL;

    /* Number of passes, counting a partial pass as one. Computed this way
     * rather than as (count + UNROLL - 1) / UNROLL, which can overflow. */
    size_t passes = count / UNROLL + (rem != 0);

    switch (rem) {
    case 0:
        do {
            *to++ = *from++; FALL_THROUGH;
    case 7:
            *to++ = *from++; FALL_THROUGH;
    case 6:
            *to++ = *from++; FALL_THROUGH;
    case 5:
            *to++ = *from++; FALL_THROUGH;
    case 4:
            *to++ = *from++; FALL_THROUGH;
    case 3:
            *to++ = *from++; FALL_THROUGH;
    case 2:
            *to++ = *from++; FALL_THROUGH;
    case 1:
            *to++ = *from++;
        } while (--passes > 0);
    }
}

/* Mutant: drops the last short. Wrong exactly when count >= 1. */
static void drop_last_short(short *restrict to, const short *restrict from, size_t count)
{
    if (count > 0)
        duff_copy(to, from, count - 1);
}

/* Mutant: forgets the partial pass, so the remainder is never copied. Wrong
 * exactly when count % UNROLL != 0. */
static void drop_partial_pass(short *restrict to, const short *restrict from, size_t count)
{
    duff_copy(to, from, count - count % UNROLL);
}

/* Mutant: mishandles only the zero-remainder path, which enters at case 0.
 * Wrong exactly when count is a nonzero multiple of UNROLL. */
static void zero_remainder_drops_one(short *restrict to, const short *restrict from, size_t count)
{
    if (count > 0 && count % UNROLL == 0)
        duff_copy(to, from, count - 1);
    else
        duff_copy(to, from, count);
}

/* Mutant: mishandles only counts that need a partial pass after at least one
 * full pass. Wrong exactly when count > UNROLL and count % UNROLL != 0.
 * Single-pass counts are correct, so only multi-pass cases can catch it. */
static void partial_after_full_drops_one(short *restrict to, const short *restrict from, size_t count)
{
    if (count > UNROLL && count % UNROLL != 0)
        duff_copy(to, from, count - 1);
    else
        duff_copy(to, from, count);
}

/* Mutant: writes CLOBBER at dst[count], just past the end of the copy. Wrong
 * in every case, including count == 0. The slot lies inside buf, so ASan does
 * not report it. The sentinel check does. */
static void write_past_end(short *restrict to, const short *restrict from, size_t count)
{
    duff_copy(to, from, count);
    to[count] = CLOBBER;
}

/* Mutant: writes CLOBBER at dst[-1], just before the copy. Wrong in every case,
 * including count == 0. The slot lies inside buf, since head >= GUARD >= 1, so
 * the sentinel check catches it. */
static void write_before_dst(short *restrict to, const short *restrict from, size_t count)
{
    duff_copy(to, from, count);
    to[-1] = CLOBBER;
}

/* Mutant: changes its own source after copying. The destination is correct, so
 * only the source re-check can catch it. Wrong exactly when count >= 1, since
 * only then is from[0] a copied source short. The new value is not a source
 * value (it is off the source progression mod SRC_STEP), so the re-check sees
 * it. The source block is allocated non-const, so writing through the cast
 * pointer is defined. */
static void write_into_source(short *restrict to, const short *restrict from, size_t count)
{
    duff_copy(to, from, count);
    if (count > 0)
        ((short *)from)[0] = (short)(from[0] + 1);
}

/* Predicates: where each copy must be rejected. */
static bool never_rejected(const copy_case *c)
{
    (void)c;
    return false;
}

static bool always_rejected(const copy_case *c)
{
    (void)c;
    return true;
}

static bool rejected_when_data_copied(const copy_case *c)
{
    return c->n >= 1;
}

static bool rejected_when_remainder(const copy_case *c)
{
    return c->n % UNROLL != 0;
}

static bool rejected_when_full_passes(const copy_case *c)
{
    return c->n > 0 && c->n % UNROLL == 0;
}

static bool rejected_when_partial_after_full(const copy_case *c)
{
    return c->n > UNROLL && c->n % UNROLL != 0;
}

/* Each check returns true if it passes. On failure it writes a one-line
 * description of the problem to why. */

/* Checks that src[0..alloc) still holds what run_case wrote: the source values
 * in [0, len), and SENTINEL in any spare slot after them. */
static bool source_intact(const short *src, size_t alloc, size_t len, char *why)
{
    for (size_t i = 0; i < alloc; i++) {
        if (i < len) {
            const short expected = source_value(i);
            if (src[i] != expected) {
                snprintf(why, WHY_LEN, "source[%zu] modified: %hd, expected %hd",
                         i, src[i], expected);
                return false;
            }
        } else if (src[i] != SENTINEL) {
            snprintf(why, WHY_LEN, "spare source slot modified: %hd, expected sentinel %d",
                     src[i], SENTINEL);
            return false;
        }
    }
    return true;
}

/* Checks that buf holds the expected copy of c->n shorts starting at dst[0],
 * with SENTINEL everywhere else. The expected copy is the source values at
 * indices c->soff .. c->soff + c->n - 1. */
static bool destination_ok(const short *buf, const copy_case *c, char *why)
{
    const size_t head = head_of(c);
    const size_t end  = head + c->n;

    for (size_t i = 0; i < BUF_LEN; i++) {
        if (i >= head && i < end) {
            const size_t k = i - head;
            const short expected = source_value(c->soff + k);
            if (buf[i] != expected) {
                snprintf(why, WHY_LEN, "dst[%zu] = %hd, expected %hd",
                         k, buf[i], expected);
                return false;
            }
        } else if (buf[i] != SENTINEL) {
            snprintf(why, WHY_LEN, "%s: buf[%zu] = %hd, expected sentinel %d",
                     i < head ? "wrote before dst" : "wrote past dst",
                     i, buf[i], SENTINEL);
            return false;
        }
    }
    return true;
}

/* Runs one copy in fresh heap blocks, then checks the destination and the
 * source. Returns true if both pass. Otherwise returns false and describes the
 * first failure in why.
 *
 * Each case gets fresh blocks on purpose. The source block must be exactly
 * sized for AddressSanitizer to catch an overread. */
static bool run_case(const copy_case *c, copy_fn copy, char *why)
{
    /* Number of shorts the source block holds. */
    const size_t src_len = src_extent_of(c);

    /* malloc(0) may return NULL, which would look like an allocation failure,
     * so an empty source block gets one short. */
    const size_t src_alloc = src_len ? src_len : 1;

    /* Where the copy reads from. An empty copy reads nothing, so it is given
     * a pointer one past the end of its block. Any read through it is out of
     * bounds. */
    const size_t src_from = c->n ? c->soff : src_alloc;

    short *src_mem = malloc(src_alloc * sizeof *src_mem);
    short *buf     = malloc(BUF_LEN * sizeof *buf);

    if (src_mem == NULL || buf == NULL)
        fatal("out of memory\n");

    for (size_t i = 0; i < src_alloc; i++)
        src_mem[i] = (i < src_len) ? source_value(i) : SENTINEL;

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = SENTINEL;

    copy(buf + head_of(c), src_mem + src_from, c->n);

    const bool ok = destination_ok(buf, c, why)
                 && source_intact(src_mem, src_alloc, src_len, why);

    free(src_mem);
    free(buf);
    return ok;
}

/* Prints one mismatch: which copy, the case, what the copy did, and what it
 * had to do. */
static void print_mismatch(const char *name, const copy_case *c, bool accepted,
                           bool must_reject, const char *why)
{
    fprintf(stderr, "%s: src offset %zu, count %zu, dst offset %zu: ",
            name, c->soff, c->n, c->doff);
    if (accepted)
        fprintf(stderr, "accepted");
    else
        fprintf(stderr, "rejected (%s)", why);
    fprintf(stderr, ", but it must be %s\n", must_reject ? "rejected" : "accepted");
}

/* Runs every case through copy. A case is a mismatch when its outcome
 * (accepted or rejected) differs from should_reject(case). The first
 * MAX_REPORTS mismatches are printed, and the rest are counted. */
static suite_result run_suite(const char *name, copy_fn copy, reject_pred should_reject)
{
    suite_result result = { .cases = 0, .rejected = 0, .mismatches = 0 };

    /* Every source offset, every length, and every destination offset. The
     * lengths cover every remainder mod UNROLL, and the longer ones cover
     * several passes through the loop. */
    for (size_t soff = 0; soff < UNROLL; soff++) {
        for (size_t n = 0; n <= MAX_LEN; n++) {
            for (size_t doff = 0; doff < UNROLL; doff++) {
                const copy_case c = { .soff = soff, .n = n, .doff = doff };
                char why[WHY_LEN] = "";

                const bool accepted    = run_case(&c, copy, why);
                const bool must_reject = should_reject(&c);

                result.cases++;
                if (!accepted)
                    result.rejected++;

                /* accepted == must_reject means the outcome is the wrong one. */
                if (accepted == must_reject) {
                    result.mismatches++;
                    if (result.mismatches <= MAX_REPORTS)
                        print_mismatch(name, &c, accepted, must_reject, why);
                }
            }
        }
    }

    /* Catches an edit to the loop bounds that would silently change coverage. */
    if (result.cases != TOTAL_CASES)
        fatal("internal error: ran %zu cases, expected %zu\n", result.cases, TOTAL_CASES);

    if (result.mismatches > MAX_REPORTS)
        fprintf(stderr, "%s: (%zu further mismatches not shown)\n",
                name, result.mismatches - MAX_REPORTS);

    return result;
}

/* Runs every mutant and returns how many had a wrong outcome in at least one
 * case. All mutants run, so every failing self-check is reported. */
static size_t run_self_checks(const mutant *mutants, size_t count)
{
    size_t failed = 0;

    for (size_t m = 0; m < count; m++) {
        const suite_result sc =
            run_suite(mutants[m].name, mutants[m].copy, mutants[m].should_reject);

        if (sc.mismatches != 0) {
            failed++;
            fprintf(stderr,
                    "harness self-check failed: %s was wrongly accepted or rejected in %zu cases\n",
                    mutants[m].name, sc.mismatches);
        } else {
            printf("harness self-check: %s rejected in exactly the %zu cases where it is wrong\n",
                   mutants[m].name, sc.rejected);
        }
    }

    return failed;
}

int main(void)
{
    static const mutant mutants[] = {
        { "drop_last_short",              drop_last_short,              rejected_when_data_copied      },
        { "drop_partial_pass",            drop_partial_pass,            rejected_when_remainder        },
        { "zero_remainder_drops_one",     zero_remainder_drops_one,     rejected_when_full_passes      },
        { "partial_after_full_drops_one", partial_after_full_drops_one, rejected_when_partial_after_full },
        { "write_past_end",               write_past_end,               always_rejected                },
        { "write_before_dst",             write_before_dst,             always_rejected                },
        { "write_into_source",            write_into_source,            rejected_when_data_copied      },
    };

    /* Without AddressSanitizer, source overreads go unseen, so a pass would
     * prove less than it claims. Refuse to run rather than report a false pass. */
    if (!HAVE_ASAN) {
        fprintf(stderr, "error: build with -fsanitize=address; without it, "
                        "source overreads go undetected and a pass means nothing\n");
        return EXIT_FAILURE;
    }

    /* A harness that cannot tell broken copies apart says nothing about
     * duff_copy, so the real run is skipped if any self-check fails. */
    const size_t failed = run_self_checks(mutants, ARRAY_LEN(mutants));

    if (failed != 0) {
        fprintf(stderr, "harness self-check failed for %zu of %zu mutants; "
                        "skipping duff_copy\n",
                failed, ARRAY_LEN(mutants));
        return EXIT_FAILURE;
    }

    const suite_result result = run_suite("duff_copy", duff_copy, never_rejected);

    if (result.mismatches == 0) {
        printf("duff_copy: all %zu cases passed "
               "(source offsets 0..%d, sizes 0..%d, destination offsets 0..%d)\n",
               result.cases, UNROLL - 1, MAX_LEN, UNROLL - 1);
        return EXIT_SUCCESS;
    }

    fprintf(stderr, "duff_copy: %zu of %zu cases failed\n",
            result.mismatches, result.cases);
    return EXIT_FAILURE;
}
