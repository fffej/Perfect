import argparse
import heapq
import io
import re
import sys
import unicodedata
from collections import Counter

# Combining marks (accents, vowel signs) are part of a word, but \w leaves them out.
# This covers the two lowest planes, where the marks used to write words are found.
MARKS = "".join(c for c in map(chr, range(0x20000)) if unicodedata.category(c).startswith("M"))

# Letters and digits, each optionally followed by marks. Underscores are separators.
SEGMENT = rf"[^\W_]+(?:[{MARKS}]+[^\W_]*)*"

# Segments may be joined by internal apostrophes (e.g. "don't").
WORD_RE = re.compile(rf"{SEGMENT}(?:'{SEGMENT})*")


def positive_int(value):
    try:
        number = int(value)
    except ValueError:
        raise argparse.ArgumentTypeError(f"not a whole number: {value!r}") from None
    if number < 1:
        raise argparse.ArgumentTypeError("must be at least 1")
    return number


def count_words(lines):
    """Count words, ignoring case and differences in how characters are encoded."""
    counts = Counter()
    for line in lines:
        # Case folding can undo normalization, so normalize afterwards.
        text = unicodedata.normalize("NFC", line.casefold())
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

    # Write UTF-8 too, so that non-English words can't fail to print.
    sys.stdout.reconfigure(encoding="utf-8")

    # Most frequent first; ties are listed alphabetically.
    for word, count in heapq.nsmallest(args.top, counts.items(), key=lambda item: (-item[1], item[0])):
        print(word, count)


if __name__ == "__main__":
    main()
