import argparse
import heapq
import io
import os
import re
import sys
import unicodedata
from collections import Counter

# Combining marks (accents, vowel signs) are part of a word, but \w leaves them out.
# Scan the basic and supplementary multilingual planes, plus the variation selectors.
MARKS = "".join(
    c
    for block in (range(0x20000), range(0xE0100, 0xE01F0))
    for c in map(chr, block)
    if unicodedata.category(c).startswith("M")
)

# Zero-width (non-)joiners occur inside words in Persian and several Indic scripts.
JOINERS = "\u200c\u200d"

# A letter or digit, then any more letters, digits and marks. Underscores are separators.
SEGMENT = rf"[^\W_](?:[^\W_]|[{MARKS}])*"

# Segments may be linked by a single internal apostrophe or joiner (e.g. "don't").
WORD_RE = re.compile(rf"{SEGMENT}(?:['{JOINERS}]{SEGMENT})*")


def positive_int(value):
    try:
        number = int(value)
    except ValueError:
        raise argparse.ArgumentTypeError(f"not a whole number: {value!r}") from None
    if number < 1:
        raise argparse.ArgumentTypeError("must be at least 1")
    return number


def count_words(lines):
    """Count words, ignoring case and canonical differences in character encoding."""
    counts = Counter()
    for line in lines:
        # Normalize before and after case folding, as either order alone can miss matches.
        text = unicodedata.normalize("NFD", line).casefold()
        text = unicodedata.normalize("NFC", text)
        counts.update(WORD_RE.findall(text.replace("’", "'")))
    return counts


def read_counts(path):
    """Count the words in a UTF-8 file, or in standard input if path is "-"."""
    if path != "-":
        with open(path, encoding="utf-8-sig") as f:
            return count_words(f)

    # Decode standard input the same way as files, whatever the locale says.
    stdin = io.TextIOWrapper(sys.stdin.buffer, encoding="utf-8-sig")
    try:
        return count_words(stdin)
    finally:
        stdin.detach()  # leave sys.stdin open


def main():
    parser = argparse.ArgumentParser(description="Print the most common words in a file.")
    parser.add_argument("path", nargs="?", default="-", help="UTF-8 text file to read (default: standard input)")
    parser.add_argument("-n", "--top", type=positive_int, default=10, help="number of words to show (default: %(default)s)")
    args = parser.parse_args()

    try:
        counts = read_counts(args.path)
    except (OSError, UnicodeError) as e:
        source = "standard input" if args.path == "-" else args.path
        parser.error(f"cannot read {source}: {e}")
    except KeyboardInterrupt:
        sys.exit(130)

    # Write UTF-8 too, so that non-English words can't fail to print.
    sys.stdout.reconfigure(encoding="utf-8")

    # Most frequent first; ties are listed in code point order.
    top = heapq.nsmallest(args.top, counts.items(), key=lambda item: (-item[1], item[0]))
    try:
        for word, count in top:
            print(word, count)
        sys.stdout.flush()
    except BrokenPipeError:
        # The reader (e.g. "head") stopped early. Discard the rest quietly.
        os.dup2(os.open(os.devnull, os.O_WRONLY), sys.stdout.fileno())


if __name__ == "__main__":
    main()
