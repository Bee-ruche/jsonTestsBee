#!/bin/sh
# The project's check, run inside the sandbox, from the root of the clone. It builds the library and the driver twice,
# as the judge does: plain, and with AddressSanitizer and UndefinedBehaviorSanitizer. Nothing is written in the tree
# but the file you name with "case" or "bug".
#
#   sh bee/check.sh                     every case of cases/ answered as it says; what each bug file of bugs/ shows
#   sh bee/check.sh try INPUT           INPUT's answer and status from the plain build, then the sanitized build's
#   sh bee/check.sh case INPUT NAME     write cases/NAME.case: INPUT and the library's answer to it
#   sh bee/check.sh bug INPUT NAME      write bugs/NAME.case (the report form), only if the sanitizers report on INPUT
#
# Where the sandbox may not write in cases/ or bugs/ (Docker Desktop), "case" and "bug" show the file to write, and end
# with 3.
#
# INPUT is a file holding the input's bytes and nothing else. The sandbox's /tmp is emptied after each command: make the
# file there and use it in one command. For instance, with the input of cases/missing-comma.case ("try" writes nothing):
#
#   bee/sandbox/sans-docker.sh sh -c 'printf %s "[1 2]" > /tmp/in && sh bee/check.sh try /tmp/in'
#
# then the same with your own input, and with "case" or "bug" and the name your task gives.
#
# Two ways to type an input inside sh -c '...', between double quotes; in both, \" is a quote:
#   - as words, for text: printf %s "<text>" writes the text and no line feed after it, and
#     printf "%s\n%s" "#get a" "<text>" a "#get" line, then the text. \t or \u0041 stay as they are, the escapes JSON
#     reads; a backslash that a quote or another backslash follows is typed twice, as each of the two is: JSON's \"
#     and \\ are typed \\\" and \\\\. An input that holds a dollar sign, a backquote or a single quote is typed the
#     other way;
#   - as one format, for any byte: printf "...\303\251...". \n is a line feed and \303 a byte in octal, written with
#     three digits; a backslash of the input is typed \\\\ (so JSON's \u0041 is \\\\u0041), a percent sign %%, a
#     single quote \047, a dollar sign \044, a backquote \140.
# Neither adds a line feed at the end: one written there is a byte of the input, as any other. To see the bytes made:
# od -c /tmp/in, in the same command.
#
# A quick look, not the judge: it measures neither the lines and branches covered nor the mutants killed, does not
# count "steps" (bee/tests/project.json), does not compare what the two builds answer, and does not look for INPUT
# among the tree's cases. A case it writes may still be refused.
set -u
export LC_ALL=C
[ -f lib/json.c ] || { echo "run it from the root of the clone" >&2; exit 2; }
build=$(mktemp -d) || exit 2
trap 'rm -rf "$build"' EXIT
gcc -std=c99 -O0 -Ilib lib/json.c driver/main.c -o "$build/plain" || exit 2
gcc -std=c99 -O0 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Ilib lib/json.c driver/main.c \
  -o "$build/sanitized" || exit 2
# The options the judge gives its sanitized build.
OPTIONS=exitcode=86:halt_on_error=1:print_stacktrace=1
export ASAN_OPTIONS=detect_leaks=0:abort_on_error=0:allocator_may_return_null=1:handle_abort=0:$OPTIONS
export UBSAN_OPTIONS=$OPTIONS

run() { # run BUILD INPUT OUTPUT: sets status; bounded in time (124 or 137) and in what it writes (153)
  ( ulimit -c 0; ulimit -f 4096; exec timeout -k 2 10 "$build/$1" < "$2" > "$3" 2> "$build/errors" )
  status=$?
}

size() { wc -c < "$1" | tr -d ' '; }

extract() { # extract FILE OUTPUT: the input's bytes of a case or bug file
  first=$(head -n 1 "$1")
  count=${first#input }
  tail -c +$((${#first} + 2)) "$1" | head -c "$count" > "$2"
}

frame_case() { # frame_case INPUT ANSWER STATUS
  printf 'input %s\n' "$(size "$1")"
  cat "$1"
  printf '\nanswer %s %s\n' "$3" "$(size "$2")"
  cat "$2"
  printf '\n'
}

named() { # named FOLDER NAME: a name the judge takes, that no file of the folder has
  case $2 in
    ''|[!a-z0-9]*|*[!a-z0-9_-]*) echo "a name is of lower-case letters, digits, - and _, a letter or a digit first" >&2; exit 2 ;;
  esac
  [ ${#2} -le 64 ] || { echo "a name is 64 characters at most" >&2; exit 2; }
  [ ! -e "$1/$2.case" ] || { echo "$1/$2.case exists already: keep the name your task gives; if the file is your own earlier try, remove it first" >&2; exit 2; }
}

fits() { # fits FILE: a case file is at most 8192 bytes
  [ "$(size "$1")" -le 8192 ] || { echo "$1 is $(size "$1") bytes, over the 8192 the judge takes" >&2; exit 1; }
}

keep() { # keep FOLDER NAME: $build/new becomes FOLDER/NAME.case, or is shown where the sandbox may not write there
  mkdir -p "$1" 2> /dev/null
  if cp "$build/new" "$1/$2.case" 2> /dev/null; then echo "written: $1/$2.case"; return 0; fi
  echo "NOT written: this sandbox may not write in $1/. Write $1/$2.case yourself, with your file editor: exactly the"
  echo "$(size "$build/new") bytes between the two marks, the line feed of the last line included (sha256 $(sha256sum < "$build/new" | cut -d" " -f1));"
  echo "then: sha256sum $1/$2.case, in the sandbox, says whether it holds them."
  if LC_ALL=C grep -q "[^ -~]" "$build/new"; then
    echo "It holds bytes other than printable ASCII, which an editor may change: if the sum differs, choose another input."
  fi
  echo "----- begin"; cat "$build/new"; echo "----- end"
  return 3
}

case ${1:-all} in
  all)
    failed=0
    for file in cases/*.case; do
      [ -f "$file" ] || continue
      extract "$file" "$build/in"
      run plain "$build/in" "$build/out"
      frame_case "$build/in" "$build/out" "$status" > "$build/again"
      if cmp -s "$file" "$build/again"; then echo "ok   $file"; else echo "FAIL $file (status $status)"; failed=1; fi
      run sanitized "$build/in" "$build/out"
      [ "$status" != 86 ] || { echo "FAIL $file: the sanitizers report on it"; failed=1; }
    done
    for file in bugs/*.case; do
      [ -f "$file" ] || continue
      extract "$file" "$build/in"
      run sanitized "$build/in" "$build/out"
      if [ "$status" = 86 ]; then echo "shows $file"; else echo "quiet $file (status $status)"; fi
    done
    exit $failed
    ;;
  try)
    [ -f "${2:-}" ] || { echo "usage: sh bee/check.sh try INPUT" >&2; exit 2; }
    run plain "$2" "$build/out"
    echo "plain build: status $status, $(size "$build/out") bytes of answer (the judge takes 4096 at most for a case):"
    head -c 4096 "$build/out"
    run sanitized "$2" "$build/out"
    echo "sanitized build: status $status"
    cat "$build/errors"
    ;;
  case)
    [ -f "${2:-}" ] && [ $# -eq 3 ] || { echo "usage: sh bee/check.sh case INPUT NAME" >&2; exit 2; }
    named cases "$3"
    run plain "$2" "$build/out"
    [ "$status" -le 63 ] || { echo "the run ended with status $status: no answer a case may expect" >&2; exit 1; }
    [ "$(size "$build/out")" -le 4096 ] || { echo "the answer is over 4096 bytes" >&2; exit 1; }
    frame_case "$2" "$build/out" "$status" > "$build/new"
    fits "$build/new"
    run sanitized "$2" "$build/again"
    [ "$status" != 86 ] || { echo "the sanitizers report on it: no case the judge takes (a bug file, if your task asks for one)" >&2; exit 1; }
    keep cases "$3" || exit 3
    ;;
  bug)
    [ -f "${2:-}" ] && [ $# -eq 3 ] || { echo "usage: sh bee/check.sh bug INPUT NAME" >&2; exit 2; }
    named bugs "$3"
    run sanitized "$2" "$build/out"
    [ "$status" = 86 ] || { echo "the sanitizers report nothing on it (status $status): no bug file" >&2; exit 1; }
    cat "$build/errors"
    { printf 'input %s\n' "$(size "$2")"; cat "$2"; printf '\nreport\n'; } > "$build/new"
    fits "$build/new"
    echo "(read the report above: the judge takes one in lib/ alone)"
    keep bugs "$3" || exit 3
    ;;
  *)
    echo "usage: sh bee/check.sh [try INPUT | case INPUT NAME | bug INPUT NAME]" >&2
    exit 2
    ;;
esac
