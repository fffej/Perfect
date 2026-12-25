import argparse
import re
import sys
from collections import Counter

WORD_PATTERN = re.compile(r"[a-z0-9]+(?:['’][a-z0-9]+)*")


def count_words(text: str) -> Counter[str]:
    return Counter(WORD_PATTERN.findall(text.lower()))


def top_words(counts: Counter[str], n: int) -> list[tuple[str, int]]:
    return sorted(counts.items(), key=lambda item: (-item[1], item[0]))[:n]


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
    if path == "-":
        return sys.stdin.read()
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def main() -> None:
    args = parse_args()
    try:
        counts = count_words(read_text(args.file))
    except OSError as e:
        sys.exit(f"error: {e}")

    for word, count in top_words(counts, args.top):
        print(f"{word} {count}")


if __name__ == "__main__":
    main()
