import re
import sys
from collections import Counter

WORD_PATTERN = re.compile(r"[a-z0-9]+(?:'[a-z0-9]+)*")
TOP_N = 10


def count_words(text):
    return Counter(WORD_PATTERN.findall(text.lower()))


def top_words(counts, n):
    return sorted(counts.items(), key=lambda item: (-item[1], item[0]))[:n]


def main():
    if len(sys.argv) != 2:
        sys.exit(f"usage: {sys.argv[0]} FILE")

    try:
        with open(sys.argv[1], encoding="utf-8", errors="replace") as f:
            counts = count_words(f.read())
    except OSError as e:
        sys.exit(f"error: {e}")

    for word, count in top_words(counts, TOP_N):
        print(f"{word} {count}")


if __name__ == "__main__":
    main()
