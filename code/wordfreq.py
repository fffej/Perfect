import argparse
import heapq
import re
import sys
from collections import Counter
from collections.abc import Iterable

# A run of ASCII letters/digits, optionally joined by apostrophes ("don't").
WORD_PATTERN = re.compile(r"[a-z0-9]+(?:'[a-z0-9]+)*")


def count_words(text: str) -> Counter[str]:
    """Count case-insensitive words, treating curly and straight apostrophes alike."""
    normalized = text.lower().replace("\u2019", "'")
    return Counter(WORD_PATTERN.findall(normalized))


def top_words(counts: Counter[str], n: int) -> list[tuple[str, int]]:
    """Return the n most common words, sorted by count (desc) then word (asc)."""
    return heapq.nsmallest(n, counts.items(), key=lambda item: (-item[1], item[0]))


def format_rows(rows: Iterable[tuple[str, int]]) -> str:
    """Format (word, count) pairs as tab-separated lines."""
    return "\n".join(f"{word}\t{count}" for word, count in rows)


def positive_int(value: str) -> int:
    """argparse type: an integer >= 1."""
    try:
        n = int(value)
    except ValueError:
        raise argparse.ArgumentTypeError(f"invalid integer: {value!r}") from None
    if n < 1:
        raise argparse.ArgumentTypeError("must be at least 1")
    return n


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
        type=positive_int,
        default=10,
        help="number of words to show (default: %(default)s)",
    )
    return parser.parse_args(argv)


def read_text(path: str) -> str:
    """Read UTF-8 text from a file path, or from stdin if path is '-'."""
    if path == "-":
        return sys.stdin.buffer.read().decode("utf-8", errors="replace")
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
        try:
            print(format_rows(rows))
        except BrokenPipeError:
            # Output was piped into something that closed early (e.g. `| head`).
            return 0
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit(130)
