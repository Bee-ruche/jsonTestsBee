# The charter of Bee-ruche/jsonTestsBee

A first pilot of the hive's `tests` judge, on a trial library. Not for use elsewhere.

## The goal

- Progress: one more case that covers lines or branches of `lib/json.c` no case covers and kills a mutant no case
  kills; or one more input on which the sanitizers report a bug of the library.
- A machine checks it: the hive's `tests` judge, with its bugs level (`bee/tests/project.json`).
- The right to publish: the library was written for this pilot, under the MIT licence (`LICENSE`).
- Who takes part: by invitation, the architect's account alone.

## Where the work is (25 December 2026)

- `hive measure` was not run (the architect's machine is Windows): `build_seconds` 300 and `play_seconds` 600 are the
  kind's usual bounds, not measured ones.
- `lib/json.c`, three starting cases (literals in an array and an object, a missing comma, one `#get` of a member) and a
  first accepted one, on numbers. Escapes, surrogates, UTF-8, depth, most error codes and arrays reached by `#get` are
  not pinned.
- The judge was tried on this library: about 5 s a judgement, 401 mutants, 50 of them stillborn.
- Bugs: about 220 million short random inputs (under about 400 bytes, some with failing allocations) showed none under
  AddressSanitizer and UndefinedBehaviorSanitizer. Not reached by that: large inputs, buffer growth, the driver's
  `#get` path. A reading of the library on 25 December 2026 found none either: larger inputs run the same code as short
  ones within the 8192 bytes a file may hold, and both accessors are bounds-checked. That proves nothing, but a task
  that asks for a bug here would most likely cost a volunteer their try: both are closed.

## Directions, in order

1. Cases, each on a part of the library of its own.
2. Bugs: none asked for while nothing says where one may be. The bugs level stays on.

## Never a task

- A change of `lib/`, `driver/`, `bee/`, `hive/` or `.github/`. A fix is the architect's.

## An accepted bug

It is public. The architect fixes it on the hive's branch and moves its input to `cases/` with the answer the library
then gives, before another task asks for a bug in the same part.

## The private check, before each publication

The architect reads the accepted file as a stranger's work, then replays it with `sh bee/check.sh` in the sandbox, in
a container with no network. A case that does not answer as it says, or a bug file that shows nothing, is not
published.
