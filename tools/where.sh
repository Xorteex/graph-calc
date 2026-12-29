#!/bin/sh
# Cheap symbol lookup so nobody has to open or grep whole files.
#   tools/where.sh <symbol>        -> file:line of the definition(s) of <symbol>
#   tools/where.sh --list <file>   -> every function/class in one file with its line number
# Uses universal-ctags when installed, otherwise a plain grep.
cd "$(dirname "$0")/.." || exit 1
if [ "$1" = "--list" ]; then
  if command -v ctags >/dev/null 2>&1; then ctags -x --c++-kinds=fcs --language-force=c++ "$2" | grep -v __anon | awk '{printf "%5s  %s\n", $3, $1}'
  else grep -nE '^[ ]{0,4}[A-Za-z_][A-Za-z0-9_:<>,\*& ]* [A-Za-z_][A-Za-z0-9_]*\(.*\)[^;]*\{' "$2"; fi
  exit 0
fi
[ -z "$1" ] && { echo "usage: tools/where.sh <symbol> | --list <file>"; exit 1; }
if command -v ctags >/dev/null 2>&1; then
  ctags -x --c++-kinds=fcsm --language-force=c++ src/*.cpp src/*.hpp 2>/dev/null | awk -v s="$1" '$1==s {print $4 ":" $3 "  (" $2 ")"}'
else
  grep -nE "(^|[^A-Za-z0-9_])$1[ ]*\(" src/*.cpp src/*.hpp | grep -vE '^\s*//' | head -20
fi
