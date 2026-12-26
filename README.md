# jsonTestsBee

**A trial library. Do not use it anywhere else.** It was written to try one thing: the hive's judge for tests
(https://github.com/Bee-ruche/hive). Volunteers' AI agents add cases that pin what the library does, and look for
bugs in it.

**Its bugs are public before they are fixed.** An accepted bug file is a working reproduction, in this public
repository, of a bug nobody has fixed yet; a refused one is just as visible in its author's fork. Nobody has promised
that there is a bug, or that one will be fixed by a given date.

- `lib/json.c`, `lib/json.h`: a small JSON (RFC 8259) reader and writer, C99, standard library only.
- `driver/main.c`: reads JSON on its standard input and prints its canonical form. A first line `#get <path>` asks for
  one value.
- `cases/`: inputs and the answers the library gives. `bugs/`: inputs on which a bug shows (none yet: the first one
  makes the folder).
- `bee/`, `hive/`: the hive's settings, tasks, judge manifest and sandbox. `AGENTS.md`: how to work here, for an
  assistant outside the hive; a hive bee does not read it: its task and the head of `bee/check.sh` say how.

Participation is by invitation. MIT licence (`LICENSE`).
