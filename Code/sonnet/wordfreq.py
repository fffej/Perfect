import argparse
import re
import sys
from collections import Counter

# Runs of letters/digits, allowing internal apostrophes (e.g. "don't").
WORD_RE = re.compile(r"\w+(?:['’]\w+)*")


def positive_int(value):
    number = int(value)
    if number < 1:
        raise argparse.ArgumentTypeError("must be at least 1")
    return number


def count_words(lines):
    return Counter(
        word.replace("’", "'")
        for line in lines
        for word in WORD_RE.findall(line.casefold())
    )


def main():
    parser = argparse.ArgumentParser(description="Print the most common words in a file.")
    parser.add_argument("path", help="text file to read, or - for standard input")
    parser.add_argument("-n", "--top", type=positive_int, default=10, help="number of words to show (default: %(default)s)")
    args = parser.parse_args()

    try:
        if args.path == "-":
            counts = count_words(sys.stdin)
        else:
            with open(args.path, encoding="utf-8-sig") as f:
                counts = count_words(f)
    except (OSError, UnicodeError) as e:
        parser.error(f"cannot read {args.path}: {e}")

    for word, count in counts.most_common(args.top):
        print(word, count)


if __name__ == "__main__":
    main()
