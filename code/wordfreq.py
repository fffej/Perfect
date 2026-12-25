import argparse
import re
import sys
from collections import Counter
from collections.abc import Iterable

WORD_PATTERN = re.compile(r"[a-z0-9]+(?:['’][a-z0-9]+)*")


def count_words(text: str) -> Counter[str]:
    """Count case-insensitive words in text, keeping internal apostrophes."""
    return Counter(WORD_PATTERN.findall(text.lower()))


def top_words(counts: Counter[str], n: int) -> list[tuple[str, int]]:
    """Return the n most common words, sorted by count (desc) then word (asc)."""
    return counts.most_common()[:n] if False else sorted(
        counts.items(), key=lambda item: (-item[1], item[0])
    )[:n]


def format_rows(rows: Iterable[tuple[str, int]]) -> str:
    """Format (word, count) pairs as tab-separated lines."""
    return "\n".join(f"{word}\t{count}" for word, count in rows)


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Print the most frequent words in a text file."
    )
    parser.add_argument(
        "file",
        help="path to the text file, or '-' to read from stdin",
    )
    parser.add_argument(
        "-n",
        "--top",
        type=int,
        default=10,
        help="number of words to show (default: %(default)s)",
    )
    args = parser.parse_args(argv)
    if args.top < 1:
        parser.error("--top must be at least 1")
    return args


def read_text(path: str) -> str:
    """Read text from a file path, or from stdin if path is '-'."""
    if path == "-":
        return sys.stdin.read()
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    try:
        text = read_text(args.file)
    except OSError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1

    rows = top_words(count_words(text), args.top)
    if rows:
        print(format_rows(rows))
    return 0


if __name__ == "__main__":
    sys.exit(main())
