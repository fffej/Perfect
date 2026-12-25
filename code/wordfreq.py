from __future__ import annotations

import argparse
import heapq
import os
import re
import sys
from collections import Counter
from collections.abc import Iterable

# A run of letters/digits in any script, optionally joined by apostrophes ("don't").
# \w includes underscore, so it is excluded explicitly.
WORD_PATTERN = re.compile(r"[^\W_]+(?:'[^\W_]+)*")

# Map typographic single quotes to the straight apostrophe.
APOSTROPHES = str.maketrans({"\u2018": "'", "\u2019": "'"})


def count_words(text: str) -> Counter[str]:
    """Count case-insensitive words, treating curly and straight apostrophes alike."""
    normalized = text.casefold().translate(APOSTROPHES)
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
    if not rows:
        return 0

    try:
        print(format_rows(rows))
        sys.stdout.flush()
    except BrokenPipeError:
        # The reader closed early (e.g. `| head`). Point stdout at devnull so
        # the interpreter doesn't raise again while flushing at exit.
        devnull = os.open(os.devnull, os.O_WRONLY)
        os.dup2(devnull, sys.stdout.fileno())
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit(130)
