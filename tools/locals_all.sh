#!/bin/bash
# The whole trial of registers in locals in one go (NOTES 68): generator and instruction tests, new code, its checks, both programs, the
# memory test. Stops at the first thing that is wrong. In the background; each build waits its turn.   tools/locals_all.sh <label>
cd "$(dirname "$0")/.." || exit 2
L="${1:?label}"; B=out/build/win-amd64-relwithdebinfo/locals
bash tools/locals.sh gen "${L}_gen" || exit 1
bash tools/locals.sh test
[ "$(grep -c '^test cases.* 2 failed' work/lists/ppc_tests.txt)$(grep -c '^test cases.* 2 failed' work/lists/ppc_tests_locals.txt)" = 11 ] || { echo "the instruction tests differ from the 2 known failures"; exit 1; }
grep -a "Registers in locals" "work/lists/${L}_gen.log" | cut -c1-260
python tools/check_locals_code.py || exit 1
bash tools/locals.sh same || exit 1
bash tools/locals.sh build "${L}_build" || exit 1
$B/kc_memory_test.exe
