"""The "--name value" option parser of the build's data tools (asm_filter.py).

'python3 -I check_support.py --self-test' checks it, the refusals included,
and exits non-zero on a failure.
"""

import sys


def parse_options(args, allowed):
    """(options, the arguments after them): the leading '--name value' pairs
    of args. allowed maps each option name to the tuple of values it takes,
    or to None for any value. Parsing stops at the first argument that is
    not an allowed option with an allowed value, so the caller's check that
    nothing (or the right number of things) is left rejects the rest."""
    options = {}
    while len(args) >= 2 and args[0] in allowed and (allowed[args[0]] is None or args[1] in allowed[args[0]]):
        options[args[0]] = args[1]
        args = args[2:]
    return options, args


def self_test():
    failures = []

    def expect(name, actual, wanted):
        if actual != wanted:
            failures.append("%s\n  expected %r\n  got      %r" % (name, wanted, actual))

    allowed = {"--list": None, "--width": ("4", "8")}
    expect("options", parse_options(["--list", "a", "--width", "8", "o.o"], allowed),
           ({"--list": "a", "--width": "8"}, ["o.o"]))
    expect("options: a value not allowed stops the parse", parse_options(["--width", "3", "o.o"], allowed),
           ({}, ["--width", "3", "o.o"]))
    expect("options: an unknown option stops the parse", parse_options(["--other", "1"], allowed),
           ({}, ["--other", "1"]))
    expect("options: a missing value stops the parse", parse_options(["--list"], allowed), ({}, ["--list"]))
    for failure in failures:
        sys.stderr.write("check_support self-test: %s\n" % failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(self_test() if sys.argv[1:] == ["--self-test"] else 2)
