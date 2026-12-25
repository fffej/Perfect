import argparse
import io
import re
import sys
import unicodedata
from collections import Counter

# Runs of letters/digits, allowing internal apostrophes (e.g. "don't").
# Underscores count as separators, so "_emphasis_" is read as "emphasis".
WORD_RE = re.compile(r"[^\W_]+(?:['’][^\W_]+)*")


def positive_int(value):
    try:
        number = int(value)
    except ValueError:
        raise argparse.ArgumentTypeError(f"not a whole number: {value!r}") from None
    if number < 1:
        raise argparse.ArgumentTypeError("must be at least 1")
    return number


def count_words(lines):
    counts = Counter()
    for line in lines:
        # NFC joins letters with their combining accents, so both spellings of "é" match.
        text = unicodedata.normalize("NFC", line.casefold())
        counts.update(WORD_RE.findall(text.replace("’", "'")))
    return counts


def read_counts(path):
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
    parser.add_argument("path", nargs="?", default="-", help="text file to read (default: standard input)")
    parser.add_argument("-n", "--top", type=positive_int, default=10, help="number of words to show (default: %(default)s)")
    args = parser.parse_args()

    try:
        counts = read_counts(args.path)
    except (OSError, UnicodeError) as e:
        source = "standard input" if args.path == "-" else args.path
        parser.error(f"cannot read {source}: {e}")

    # Most frequent first; ties are listed alphabetically.
    ranked = sorted(counts.items(), key=lambda item: (-item[1], item[0]))
    for word, count in ranked[:args.top]:
        print(word, count)


if __name__ == "__main__":
    main()
