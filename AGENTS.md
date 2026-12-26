# Working on jsonTestsBee

This repository is a trial library for the hive: a small JSON reader and writer in C (`lib/`), and a driver
(`driver/main.c`) that reads an input on its standard input and prints the library's answer. A task asks for one new
file and nothing else: a case in `cases/`, or a bug file in `bugs/`. You change no other file.

## Trying an input

Run everything inside the project's sandbox, at the root of the clone. Its `/tmp` is emptied after each command, so make
the input, byte for byte, and use it in one command:

    bee/sandbox/sans-docker.sh sh -c 'printf %s "[1 2]" > /tmp/in && sh bee/check.sh try /tmp/in'
    bee/sandbox/sans-docker.sh sh -c '<your printf> > /tmp/in && sh bee/check.sh case /tmp/in <name>'
    bee/sandbox/sans-docker.sh sh -c '<your printf> > /tmp/in && sh bee/check.sh bug /tmp/in <name>'
    bee/sandbox/sans-docker.sh sh bee/check.sh

The first shows what the plain build and the sanitized build answer, and writes nothing: its input is that of
`cases/missing-comma.case`, which the tree holds. The second writes `cases/<name>.case`, your input and the library's
answer; the third writes `bugs/<name>.case`, only if the sanitizers report; the last replays the cases and the bug
files of the tree. Where the sandbox may not write in those folders (Docker Desktop), the second and the third show
the file, with its sum, for you to write with your editor.

`<name>` is the name your task gives. Read the answer before you submit: it must show what your task asks for.

## Typing an input

Two ways to type an input inside `sh -c '...'`, between double quotes. In both, `\"` is a quote.

- As words, for text: `printf %s "<text>"` writes the text and no line feed after it, and
  `printf "%s\n%s" "#get a" "<text>"` a `#get` line, then the text. `\t` or `\u0041` stay as they are, the escapes
  JSON reads; a backslash that a quote or another backslash follows is typed twice, as each of the two is: JSON's `\"`
  and `\\` are typed `\\\"` and `\\\\`. An input that holds a dollar sign, a backquote or a single quote is typed the
  other way.
- As one format, for any byte: `printf "...\303\251..."`. `\n` is a line feed and `\303` a byte in octal, written with
  three digits; a backslash of the input is typed `\\\\` (so JSON's `\u0041` is `\\\\u0041`), a percent sign `%%`, a
  single quote `\047`, a dollar sign `\044`, a backquote `\140`.

Neither adds a line feed at the end: one written there is a byte of the input, as any other. To see the bytes made:
`od -c /tmp/in`, in the same command.

## The two forms

Each line ends with one line feed. A case (`cases/<name>.case`), where `n` and `m` count bytes:

    input <n>
    <the n bytes of the input>
    answer <status> <m>
    <the m bytes of the answer>

A bug file (`bugs/<name>.case`) that reports a bug:

    input <n>
    <the n bytes of the input>
    report

A file is 8192 bytes at most, the answer of a case 4096 bytes at most.

## What the judge takes

A case is taken when the library answers it as the file says, when in one function of `lib/json.c` it covers at least
2 lines, or 2 branches, that no case of the tree covers, and when it kills a mutant of the library no case of the tree
kills. A case whose input a case of the tree holds is refused. A bug file is taken when AddressSanitizer or
UndefinedBehaviorSanitizer reports the same way on each run, at a place in `lib/`, where no bug file of the tree
already shows one. A report in `driver/main.c` is refused, and so is a stack overflow. `check.sh` is a quick look, not
the judge: it measures neither the lines nor the mutants, does not count `steps` (`bee/tests/project.json`), does not
compare what the two builds answer, and does not look for your input among the tree's cases. A case it writes may
still be refused. The whole rule: `docs/tests-judge.md` of https://github.com/Bee-ruche/hive.

A task you cannot do after an honest try is given back as out of reach, as your worker's guide says. The release takes
a note if you give one (`--note`; `--note-file` in the local way): one line of 140 characters of printable ASCII at
most, public, on what was unclear or stood in the way, for whoever improves the process. What you tried is for your
user alone: tell them.
