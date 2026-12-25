from __future__ import annotations

import argparse
import heapq
import os
import re
import sys
from collections import Counter
from collections.abc import Iterable, Sequence
from typing import TextIO

# A run of letters or digits in any script, optionally joined by apostrophes
# ("don't", "o'clock"). \w would include underscore, so [^\W_] excludes it.
WORD_PATTERN = re.compile(r"[^\W_]+(?:'[^\W_]+)*")

# Normalize typographic apostrophes so "don’t" and "don't" count as one word.
APOSTROPHES = str.maketrans({"\u2018": "'", "\u2019": "'"})

EXIT_OK = 0
EXIT_ERROR = 1
EXIT_INTERRUPTED = 130


def count_words(text: str) -> Counter[str]:
    """Count case-insensitive words, treating curly and straight apostrophes alike."""
    normalized = text.casefold().translate(APOSTROPHES)
    return Counter(WORD_PATTERN.findall(normalized))


def top_words(counts: Counter[str], n: int) -> list[tuple[str, int]]:
    """Return the n most common words, sorted by count (desc) then word (asc)."""
    return heapq.nsmallest(n, counts.items(), key=lambda item: (-item[1], item[0]))


def write_rows(rows: Iterable[tuple[str, int]], out: TextIO) -> None:
    """Write (word, count) pairs to `out` as tab-separated lines."""
    for word, count in rows:
        out.write(f"{word}\t{count}\n")
    out.flush()


def positive_int(value: str) -> int:
    """argparse type: an integer >= 1."""
    try:
        n = int(value)
    except ValueError:
        raise argparse.ArgumentTypeError(f"invalid integer: {value!r}") from None
    if n < 1:
        raise argparse.ArgumentTypeError("must be at least 1")
    return n


def parse_args(argv: Sequence[str] | None = None) -> argparse.Namespace:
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
    """Read UTF-8 text from a file path, or from stdin if path is '-'.

    Invalid byte sequences are replaced rather than raising, so a stray
    byte in a large file doesn't abort the whole count.
    """
    if path == "-":
        return sys.stdin.buffer.read().decode("utf-8", errors="replace")
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def silence_stdout() -> None:
    """Redirect stdout to devnull so the interpreter doesn't fail while
    flushing at exit after the reader has closed the pipe (e.g. `| head`)."""
    devnull = os.open(os.devnull, os.O_WRONLY)
    os.dup2(devnull, sys.stdout.fileno())


def main(argv: Sequence[str] | None = None) -> int:
    args = parse_args(argv)
    try:
        text = read_text(args.file)
    except OSError as e:
        print(f"error: {e}", file=sys.stderr)
        return EXIT_ERROR

    rows = top_words(count_words(text), args.top)
    try:
        write_rows(rows, sys.stdout)
    except BrokenPipeError:
        silence_stdout()
    return EXIT_OK


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit(EXIT_INTERRUPTED)
