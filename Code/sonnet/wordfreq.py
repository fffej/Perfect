import argparse
from collections import Counter


def main():
    parser = argparse.ArgumentParser(description="Print the most common words in a file.")
    parser.add_argument("path", help="text file to read")
    parser.add_argument("-n", "--top", type=int, default=10, help="number of words to show (default: 10)")
    args = parser.parse_args()

    with open(args.path, encoding="utf-8") as f:
        counts = Counter(word.lower() for line in f for word in line.split())

    for word, count in counts.most_common(args.top):
        print(word, count)


if __name__ == "__main__":
    main()
