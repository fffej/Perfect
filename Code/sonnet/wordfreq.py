#!/usr/bin/env python3
"""Print the most common words in text files."""

from __future__ import annotations

import argparse
import codecs
import contextlib
import errno
import functools
import glob
import heapq
import io
import itertools
import json
import os
import re
import string
import sys
import unicodedata
from collections import Counter
from collections.abc import Collection, Iterable, Iterator, Mapping, Sequence
from typing import NoReturn, TextIO

# Kept separate from the docstring, which "python -OO" removes.
DESCRIPTION = "Print the most common words in text files."

# Shown below the options in the help text, with these line breaks.
EPILOG = """\
examples:
  # the 10 most common words in a file
  %(prog)s book.txt

  # the top 20 across two files, leaving out "the" and "and"
  %(prog)s -n 20 -i the -i and chapter1.txt chapter2.txt

  # leave out every word listed in a file
  %(prog)s --stop-words common.txt book.txt

  # only words of four or more characters
  %(prog)s --min-length 4 book.txt

  # every word which occurs at least five times
  %(prog)s --all --min-count 5 book.txt

  # show each word's share of the text
  %(prog)s --percent book.txt

  # produce JSON for another program to read
  %(prog)s --json book.txt

  # read standard input, on its own or along with files
  cat notes.txt | %(prog)s
  cat notes.txt | %(prog)s intro.txt -
  cat common.txt | %(prog)s --stop-words - book.txt

output:
  Each line is a word, a space and its count, most frequent first.
  With --percent, another space and the word's share of all words follow.
  That share is of every word read, including those left out of the results.
  It is rounded to one decimal place. A share which would round to zero
  is shown as <0.1%%, and one short of the whole which would round up to
  it is shown as >99.9%%.
  Words with equal counts are listed in code point order.
  Nothing is printed if there are no words to show.
  With --json, the output is instead an array of objects, each with a "word"
  and a "count", in the same order. --percent adds a "share" to each, as an
  unrounded fraction from 0 to 1. The array is empty if there are no words.
  The output is UTF-8 text.

what counts as a word:
  Words are runs of letters and digits, which may contain apostrophes.
  Apostrophes at the start or end of a word are dropped. Those inside a
  word count towards --min-length, so "don't" has five characters.
  A Catalan middle dot between two letters "l" is also part of the word,
  and counts towards --min-length in the same way.
  Hyphens, underscores and other punctuation separate words, so "3.14"
  counts as "3" and "14". Case is ignored.
  Different forms of a word, such as "cat" and "cats", are counted separately.
  Text written without spaces between words, such as Chinese, Japanese
  or Thai, is not split into individual words.
  Stop word files are split into words by these same rules, so an entry
  such as "well-known" leaves out both "well" and "known".

exit status:
  0    success
  1    reading, counting or writing failed
  2    invalid arguments
  130  interrupted
"""

DEFAULT_TOP = 10

# The conventional exit status after Ctrl-C.
EXIT_INTERRUPTED = 130

STDIN_PATH = "-"

# UTF-8, skipping the byte order mark which some editors add.
INPUT_ENCODING = "utf-8-sig"

# The most characters to request in each read, so that a very long line isn't
# read all at once.
READ_SIZE = 64 * 1024

# Characters which are never part of a word, so it is safe to split text after
# any of them. They let long lines be processed a piece at a time.
SEPARATORS = (
    # ASCII whitespace and punctuation, except the apostrophe.
    string.whitespace
    + string.punctuation.replace("'", "")
    # Next line, line separator and paragraph separator.
    + "\u0085\u2028\u2029"
    # No-break space, guillemets, en and em dashes, quotation marks and ellipsis.
    + "\u00a0\u00ab\u00bb\u2013\u2014\u2018\u201c\u201d\u2026"
    # Zero-width space, which marks word boundaries in some scripts, such as Khmer.
    + "\u200b"
    # Hyphen, non-breaking hyphen, figure dash and horizontal bar.
    + "\u2010\u2011\u2012\u2015"
    # Inverted exclamation and question marks, low and single angle quotation marks.
    + "\u00a1\u00bf\u201a\u201e\u2039\u203a"
    # Arabic comma, semicolon, question mark and full stop.
    + "\u060c\u061b\u061f\u06d4"
    # Hebrew hyphen (maqaf) and end of verse mark.
    + "\u05be\u05c3"
    # Devanagari danda and double danda.
    + "\u0964\u0965"
    # Armenian, Myanmar and Ethiopic sentence punctuation.
    + "\u0589\u104a\u104b\u1362"
    # Ideographic space, comma, full stop and corner brackets.
    + "\u3000\u3001\u3002\u300c\u300d\u300e\u300f"
    # Full-width parentheses, exclamation mark, comma, full stop, colon,
    # semicolon and question mark.
    + "\uff08\uff09\uff01\uff0c\uff0e\uff1a\uff1b\uff1f"
)

# Byte order marks of encodings which are not supported. UTF-32 comes first,
# because its little-endian mark begins with the UTF-16 one.
UNSUPPORTED_MARKS = (
    (codecs.BOM_UTF32_LE, "UTF-32"),
    (codecs.BOM_UTF32_BE, "UTF-32"),
    (codecs.BOM_UTF16_LE, "UTF-16"),
    (codecs.BOM_UTF16_BE, "UTF-16"),
)

# Matches the words in normalized ASCII text, without the cost of the Unicode pattern.
ASCII_WORD = re.compile(r"[a-z0-9]+(?:'[a-z0-9]+)*")

# Matches the help option, including after other flags (as in "-ah" or "-ph") or
# abbreviated ("--he").
HELP_OPTION = re.compile(r"-[ap]*h|--h")

# Zero-width (non-)joiners occur inside words in Persian and several Indic scripts.
JOINERS = "\u200c\u200d"

# Typographic, modifier letter and full-width apostrophes all mean the same thing.
APOSTROPHE_VARIANTS = "\u2019\u02bc\uff07"

# Variation selectors only choose how the preceding character is drawn.
VARIATION_SELECTORS = "\u180b\u180c\u180d\u180f" + "".join(
    map(chr, itertools.chain(range(0xFE00, 0xFE10), range(0xE0100, 0xE01F0)))
)

# Characters which never separate words or change their meaning. Most are
# invisible: the soft hyphen, the combining grapheme joiner, the word joiner, the
# invisible mathematical operators, the zero-width no-break space (a byte order
# mark left over from joining files) and the directional and other format
# controls, such as those found in text mixing Arabic or Hebrew with Latin.
# Variation selectors are also ignored, as is the Arabic tatweel, which only
# stretches a word to justify it.
IGNORABLE = (
    "\u00ad\u034f\u2060\u2061\u2062\u2063\u2064\ufeff\u061c\u200e\u200f"
    "\u202a\u202b\u202c\u202d\u202e\u2066\u2067\u2068\u2069"
    "\u206a\u206b\u206c\u206d\u206e\u206f"
    "\u0640" + VARIATION_SELECTORS
)

# Applied to non-ASCII text before counting. The single character for a Catalan
# "l" with a middle dot is spelled out, to match the more usual two characters.
TRANSLATION = str.maketrans(
    dict.fromkeys(APOSTROPHE_VARIANTS, "'")
    | dict.fromkeys(IGNORABLE)
    | {"\u0140": "l\u00b7"}
)


class ReadError(Exception):
    """An input could not be read or decoded."""


# Text processing


def is_mark(char: str) -> bool:
    """Check whether a character is a combining mark, such as an accent or vowel sign."""
    return unicodedata.category(char).startswith("M")


@functools.cache
def unicode_word_pattern() -> re.Pattern[str]:
    """Build the regular expression matching any word, on first use only."""
    # Combining marks are part of a word, but \w leaves them out.
    # Scan the basic and supplementary multilingual planes.
    marks = "".join(filter(is_mark, map(chr, range(0x20000))))

    # Any marks, each run followed by any letters and digits.
    marked = rf"[{marks}]+[^\W_]*"

    # A letter or digit, then any more letters, digits and marks. Underscores are separators.
    # Matching whole runs avoids trying each alternative for every character.
    segment = rf"[^\W_]+(?:{marked})*"

    # Segments may be linked by a single internal apostrophe or joiner (e.g. "don't").
    # A mark may directly follow a joiner, as in the Bengali "ra, joiner, virama, ya".
    # A middle dot links only two letters "l", as in Catalan. Elsewhere it separates.
    link = (
        rf"'{segment}"
        rf"|(?<=l)\u00b7(?=l){segment}"
        rf"|[{JOINERS}](?:{segment}|(?:{marked})+)"
    )
    return re.compile(rf"{segment}(?:{link})*")


def normalize(text: str) -> str:
    """Remove differences in case and character encoding which don't change a word."""
    # ASCII text only needs lowercasing, so skip the slower Unicode steps.
    if text.isascii():
        return text.lower()

    # Normalize before and after case folding, as either order alone can miss matches.
    # Translate after folding, which can itself produce an apostrophe variant.
    text = unicodedata.normalize("NFD", text).casefold().translate(TRANSLATION)
    return unicodedata.normalize("NFC", text)


def find_words(text: str) -> list[str]:
    """Split text into normalized words."""
    text = normalize(text)
    pattern = ASCII_WORD if text.isascii() else unicode_word_pattern()
    return pattern.findall(text)


def iter_words(pieces: Iterable[str]) -> Iterator[str]:
    """Yield the normalized words of each piece of text in turn."""
    return itertools.chain.from_iterable(map(find_words, pieces))


def word_length(word: str) -> int:
    """Count the characters in a word, not counting combining marks or joiners."""
    if word.isascii():
        # An apostrophe counts as a character, so "don't" has length 5.
        return len(word)
    return sum(char not in JOINERS and not is_mark(char) for char in word)


def is_long_enough(word: str, min_length: int) -> bool:
    """Check whether a word has at least the minimum number of characters."""
    # Every word has at least one character, so only measure for longer minimums.
    if min_length <= 1:
        return True
    # A word can't be long enough if it has too few code points, which is much
    # quicker to check.
    return len(word) >= min_length and word_length(word) >= min_length


def rank(item: tuple[str, int]) -> tuple[int, str]:
    """Order by descending count, then by word in code point order."""
    word, count = item
    return -count, word


def most_common(
    counts: Mapping[str, int],
    limit: int | None,
    *,
    min_length: int = 1,
    min_count: int = 1,
    ignored: Collection[str] = (),
) -> list[tuple[str, int]]:
    """Return the most frequent eligible words, or all of them if limit is None."""
    excluded = frozenset(ignored)
    eligible = (
        (word, count)
        for word, count in counts.items()
        if count >= min_count
        and word not in excluded
        and is_long_enough(word, min_length)
    )
    if limit is None:
        return sorted(eligible, key=rank)
    return heapq.nsmallest(limit, eligible, key=rank)


# Input


def expand_wildcards(paths: Iterable[str]) -> list[str]:
    """Expand patterns such as "*.txt" on Windows, where shells leave that to us."""
    expanded: list[str] = []
    for path in paths:
        # A file which exists is taken literally, as names may contain brackets.
        if os.name != "nt" or path == STDIN_PATH or os.path.exists(path):
            expanded.append(path)
            continue

        # A pattern can match a file named "-", which mustn't mean standard input.
        matches = [
            os.path.join(os.curdir, match) if match == STDIN_PATH else match
            for match in sorted(glob.glob(path))
        ]
        # Keep a pattern which matches nothing, to report it as unreadable.
        expanded.extend(matches or [path])
    return expanded


def show_stdin_hint() -> None:
    """Tell someone typing at a terminal what to do, rather than appearing to hang."""
    # If stderr were None, print would write the hint to standard output.
    if not sys.stdin.isatty() or sys.stderr is None:
        return

    end_keys = "Ctrl-Z then Enter" if os.name == "nt" else "Ctrl-D"
    # Failing to show this hint is no reason to give up on reading.
    with contextlib.suppress(OSError, ValueError):
        print(
            f"Reading from standard input; finish with {end_keys} on a new line.",
            file=sys.stderr,
        )


@contextlib.contextmanager
def open_input(path: str) -> Iterator[TextIO]:
    """Open a UTF-8 file, or standard input if path is "-", as a text stream."""
    if path != STDIN_PATH:
        with open(path, encoding=INPUT_ENCODING) as file:
            yield file
        return

    # Python sets sys.stdin to None if it was closed before startup.
    if sys.stdin is None or sys.stdin.closed:
        raise OSError("it is closed")

    show_stdin_hint()

    # A replacement stream, such as io.StringIO, is already decoded.
    if not hasattr(sys.stdin, "buffer"):
        yield sys.stdin
        return

    # Decode standard input the same way as files, whatever the locale says.
    stdin = io.TextIOWrapper(sys.stdin.buffer, encoding=INPUT_ENCODING)
    try:
        yield stdin
    finally:
        stdin.detach()  # leave sys.stdin open


def split_point(chunk: str) -> int:
    """Find where a chunk can be cut without splitting a word, or 0 if nowhere."""
    # A shortcut for the usual case of a complete line.
    if chunk.endswith("\n"):
        return len(chunk)
    return max(map(chunk.rfind, SEPARATORS)) + 1


def read_pieces(stream: TextIO) -> Iterator[str]:
    """Yield the text of a stream in pieces which don't split any words."""
    pending: list[str] = []
    while chunk := stream.readline(READ_SIZE):
        # Binary data, and UTF-16 without a byte order mark, can decode as UTF-8
        # and would silently produce meaningless counts. Check each chunk, so
        # that endless input such as /dev/zero is rejected straight away.
        if "\0" in chunk:
            raise ValueError(
                "it contains null characters, so it may be a binary or UTF-16 file"
            )

        # A long line arrives in several chunks. Hold back whatever follows the
        # last separator, which may be the start of a word.
        if end := split_point(chunk):
            pending.append(chunk[:end])
            yield "".join(pending)
            pending = [chunk[end:]]
        else:
            pending.append(chunk)

    yield "".join(pending)


def describe_source(path: str) -> str:
    """Name an input for use in an error message."""
    if path == STDIN_PATH:
        return "standard input"
    # Quote a path which is empty, or has characters such as newlines or terminal
    # escape codes, so that it is visible and can't garble the message.
    return path if path and path.isprintable() else repr(path)


def describe_decode_error(error: UnicodeDecodeError) -> str:
    """Explain why an input could not be decoded."""
    # Some tools write UTF-16 or UTF-32, usually starting with a byte order mark.
    # Decoding such a file fails within its first three bytes.
    if error.start <= 2:
        for mark, encoding in UNSUPPORTED_MARKS:
            if error.object.startswith(mark):
                return f"it looks like {encoding} text; save it as UTF-8 and try again"

    # The codec's byte position is relative to an internal buffer, so omit it.
    return "not valid UTF-8 text; save it as UTF-8 and try again"


def describe_error(error: Exception) -> str:
    """Explain an error briefly, without the error number or file name."""
    if isinstance(error, UnicodeDecodeError):
        return describe_decode_error(error)

    # Windows reports an attempt to open a directory as "Permission denied".
    if (
        isinstance(error, PermissionError)
        and error.filename is not None
        and os.path.isdir(error.filename)
    ):
        return "Is a directory"

    return getattr(error, "strerror", None) or str(error)


def read_inputs(paths: Iterable[str]) -> Iterator[str]:
    """Yield the text of each input in turn, raising ReadError if one fails."""
    for path in paths:
        try:
            with open_input(path) as stream:
                yield from read_pieces(stream)
        except (OSError, ValueError) as error:
            # ValueError covers decoding failures, null characters, and paths which
            # open() rejects.
            raise ReadError(
                f"cannot read {describe_source(path)}: {describe_error(error)}"
            ) from error


# Output


def format_share(count: int, total: int) -> str:
    """Format a count as a percentage of the total."""
    share = f"{count / total:.1%}"
    # Don't suggest that a word which was counted has no share at all.
    if count and share == "0.0%":
        return "<0.1%"
    # Nor that a word is the only one when there are others.
    if count < total and share == "100.0%":
        return ">99.9%"
    return share


def format_line(word: str, count: int, total: int | None) -> str:
    """Format one result, adding its share of the total if one is given."""
    if total is None:
        return f"{word} {count}\n"
    return f"{word} {count} {format_share(count, total)}\n"


def format_json(items: Iterable[tuple[str, int]], total: int | None) -> str:
    """Format the results as a JSON array, adding shares if a total is given."""
    records: list[dict[str, str | int | float]] = []
    for word, count in items:
        record: dict[str, str | int | float] = {"word": word, "count": count}
        if total is not None:
            record["share"] = count / total
        records.append(record)
    return json.dumps(records, ensure_ascii=False, indent=2) + "\n"


def write_counts(
    items: Iterable[tuple[str, int]],
    stream: TextIO | None,
    *,
    total: int | None = None,
    as_json: bool = False,
) -> None:
    """Write the results to the stream, as UTF-8 where possible."""
    # Python sets sys.stdout to None if it was closed before startup.
    if stream is None:
        raise OSError("standard output is closed")

    # Write UTF-8, so that non-English words can't fail to print.
    # A replacement stream, such as io.StringIO, has no encoding to change.
    if isinstance(stream, io.TextIOWrapper):
        stream.reconfigure(encoding="utf-8")

    if as_json:
        stream.write(format_json(items, total))
    else:
        stream.writelines(format_line(word, count, total) for word, count in items)
    stream.flush()  # report any failure now, not during interpreter shutdown


def flush_output() -> None:
    """Write out anything still buffered for standard output, if it is open."""
    if sys.stdout is not None:
        sys.stdout.flush()


def discard_output() -> None:
    """Point standard output at the null device, so that exiting can't fail again."""
    # A closed or replacement stream may have no file descriptor to redirect.
    with contextlib.suppress(AttributeError, OSError, ValueError):
        target = sys.stdout.fileno()
        devnull = os.open(os.devnull, os.O_WRONLY)
        if devnull != target:
            os.dup2(devnull, target)
            os.close(devnull)


def fail(parser: argparse.ArgumentParser, message: str) -> NoReturn:
    """Report a failure without the usage text, and exit with status 1."""
    parser.exit(1, f"{parser.prog}: error: {message}\n")


def is_closed_pipe(error: Exception) -> bool:
    """Check whether writing failed because the reader has gone away."""
    if isinstance(error, BrokenPipeError):
        return True
    # Windows can report a closed pipe as an invalid argument instead.
    return (
        os.name == "nt" and isinstance(error, OSError) and error.errno == errno.EINVAL
    )


@contextlib.contextmanager
def handle_output_errors(parser: argparse.ArgumentParser) -> Iterator[None]:
    """Deal with failures to write to standard output."""
    try:
        yield
    except (OSError, ValueError) as error:
        discard_output()
        # If the reader (e.g. "head") stopped early, discard the rest quietly.
        # Otherwise the disk may be full, or the stream may have been closed.
        if not is_closed_pipe(error):
            fail(parser, f"cannot write output: {describe_error(error)}")


# Command line


def positive_int(value: str) -> int:
    """Parse a command-line argument as a whole number of at least 1."""
    try:
        number = int(value)
    except ValueError:
        raise argparse.ArgumentTypeError(f"not a whole number: {value!r}") from None
    if number < 1:
        raise argparse.ArgumentTypeError(f"must be at least 1, not {number}")
    return number


def single_word(value: str) -> str:
    """Parse a command-line argument as exactly one word, in normalized form."""
    words = find_words(value)
    if len(words) == 1:
        return words[0]

    # Accepting "well-known" would silently ignore both "well" and "known", so
    # explain how it was split and let the user decide.
    message = f"not a single word: {value!r}"
    if words:
        found = ", ".join(map(repr, words))
        message += f" (it contains {found}; to ignore several words, repeat the option)"
    raise argparse.ArgumentTypeError(message)


def add_selection_options(parser: argparse.ArgumentParser) -> None:
    """Add the options which choose the words to show."""
    selection = parser.add_argument_group("choosing which words to show")
    amount = selection.add_mutually_exclusive_group()
    amount.add_argument(
        "-n",
        "--top",
        type=positive_int,
        # A string default is converted by "type". An integer default would stop
        # some Python versions from rejecting "-n 10" together with "--all".
        default=str(DEFAULT_TOP),
        metavar="N",
        help="number of words to show (default: %(default)s)",
    )
    amount.add_argument(
        "-a",
        "--all",
        action="store_const",
        const=None,
        dest="top",
        help="show every word",
    )
    selection.add_argument(
        "-m",
        "--min-length",
        type=positive_int,
        default=1,
        metavar="N",
        help=(
            "only show words of at least N characters, not counting combining marks "
            "or joiners (default: %(default)s)"
        ),
    )
    selection.add_argument(
        "-c",
        "--min-count",
        type=positive_int,
        default=1,
        metavar="N",
        help="only show words which occur at least N times (default: %(default)s)",
    )
    selection.add_argument(
        "-i",
        "--ignore",
        type=single_word,
        action="append",
        default=[],
        metavar="WORD",
        help='leave a word such as "the" out of the results (may be repeated)',
    )
    selection.add_argument(
        "-s",
        "--stop-words",
        action="append",
        default=[],
        metavar="FILE",
        help=(
            "leave every word found in this UTF-8 text file out of the results "
            '("-" means standard input; may be repeated)'
        ),
    )


def build_parser() -> argparse.ArgumentParser:
    """Describe the command line interface."""
    parser = argparse.ArgumentParser(
        description=DESCRIPTION,
        epilog=EPILOG,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument(
        "paths",
        nargs="*",
        default=[],
        metavar="path",
        help='UTF-8 text files to count together; "-" means standard input (the default)',
    )
    parser.add_argument(
        "-p",
        "--percent",
        action="store_true",
        help="also show each word's share of all words read",
    )
    parser.add_argument(
        "--json",
        action="store_true",
        help="print the results as JSON",
    )
    add_selection_options(parser)
    return parser


def parse_options(
    parser: argparse.ArgumentParser, arguments: list[str]
) -> argparse.Namespace:
    """Parse the arguments before any "--", exiting cleanly if help can't be written."""
    # Intermixed parsing allows options between paths, as in "a.txt -n 5 b.txt".
    # Some Python versions leave the paths out of the help text that way, so parse
    # normally for help.
    wants_help = any(map(HELP_OPTION.match, arguments))
    parse = parser.parse_args if wants_help else parser.parse_intermixed_args
    try:
        return parse(arguments)
    except OSError:
        # Some Python versions let a failure to write the help text escape,
        # for example when output is unbuffered and the reader has gone away.
        with handle_output_errors(parser):
            raise
        parser.exit()
    except SystemExit:
        # The help text may still be buffered, so write it while errors can be handled.
        with handle_output_errors(parser):
            flush_output()
        raise


def parse_arguments(
    parser: argparse.ArgumentParser, argv: Sequence[str] | None
) -> argparse.Namespace:
    """Parse and check the command line."""
    arguments = sys.argv[1:] if argv is None else list(argv)

    # Everything after "--" is a path. Split those off here, because some Python
    # versions mishandle "--" when options and paths are intermixed.
    end = arguments.index("--") if "--" in arguments else len(arguments)
    args = parse_options(parser, arguments[:end])
    paths = args.paths + arguments[end + 1 :]

    # Say what is missing, rather than complaining that standard input, which the
    # user only asked for once, is being used twice.
    if not paths and STDIN_PATH in args.stop_words:
        parser.error('name a file to count when stop words come from "-"')

    args.paths = expand_wildcards(paths or [STDIN_PATH])
    args.stop_words = expand_wildcards(args.stop_words)

    # Standard input can only be read once, so reject any attempt to use it twice.
    if (args.paths + args.stop_words).count(STDIN_PATH) > 1:
        parser.error('standard input ("-") can only be used once')

    return args


def select_words(args: argparse.Namespace) -> tuple[list[tuple[str, int]], int]:
    """Count the inputs, returning the chosen words and the total number of words."""
    # Read the stop words first, to report any problem before the slower counting.
    ignored = {*args.ignore, *iter_words(read_inputs(args.stop_words))}
    counts = Counter(iter_words(read_inputs(args.paths)))
    results = most_common(
        counts,
        args.top,
        min_length=args.min_length,
        min_count=args.min_count,
        ignored=ignored,
    )
    return results, sum(counts.values())


def count_and_write(
    parser: argparse.ArgumentParser, args: argparse.Namespace
) -> None:
    """Count the words and write the results to standard output."""
    results, total = select_words(args)
    with handle_output_errors(parser):
        write_counts(
            results,
            sys.stdout,
            total=total if args.percent else None,
            as_json=args.json,
        )


def run(argv: Sequence[str] | None) -> None:
    """Parse the arguments, count the words and print the results."""
    parser = build_parser()
    args = parse_arguments(parser, argv)

    try:
        count_and_write(parser, args)
    except ReadError as error:
        fail(parser, str(error))
    except MemoryError:
        # Report this after leaving the handler. Until then, the traceback keeps
        # the counts alive, leaving little memory for writing the message.
        pass
    else:
        return

    # Very varied or endless input, or a very large set of results, can need more
    # memory than is available.
    fail(parser, "not enough memory to process the words")


def main(argv: Sequence[str] | None = None) -> None:
    """Run the command line interface, using sys.argv if argv is None."""
    try:
        run(argv)
    except KeyboardInterrupt:
        # Ctrl-C may also have stopped the reader of a pipe. Flush now, so that
        # any buffered output can't cause a second error during shutdown.
        try:
            flush_output()
        except (OSError, ValueError):
            discard_output()
        sys.exit(EXIT_INTERRUPTED)  # without a traceback


if __name__ == "__main__":
    main()
