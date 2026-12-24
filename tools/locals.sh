#!/bin/bash
# Trial: guest registers in C++ locals (NOTES 67, 68). Needs the SDK branch `locals` for the generator. Players' builds don't change.
#   tools/locals.sh gen     generates generated/locals (options on) and generated/plain (options off, to compare with generated/default)
#   tools/locals.sh build   builds the normal program and the one with generated/locals: out/build/.../locals/knightscontract.exe
#   tools/locals.sh test    the SDK's instruction tests with registers in ctx, in locals, and in locals with a planted fault
#   tools/locals.sh done    switches the trial's options off in the build folder again and builds the normal program
#   tools/locals.sh same    is generated/plain the same as generated/default? (the generator changes nothing while the options are off)
cd "$(dirname "$0")/.." || exit 2
manifest() {  # name, options
  mkdir -p "work/$1"
  { printf '[project]\nname = "knightscontract"\nsdk_version = "0.10.0"\ngame_root = "../../game"\n\n[entrypoint]\nfile_path = "../../game/Default.xex"\n'
    printf 'out_directory_path = "../../generated/%s"\n%b' "$1" "$2"
    printf 'includes = ["../../config/knightscontract_functions.toml", "../../config/knightscontract_scanned.toml"%s]\n' "$3"
  } > "work/$1/knightscontract_manifest.toml"
}
case "$1" in
  gen)
    manifest plain ''
    manifest locals 'ctr_as_local = true\nxer_as_local = true\ncr_as_local = true\nnon_argument_as_local = true\nnon_volatile_as_local = true\n' ', "../../config/knightscontract_locals.toml"'
    KC_CODEGEN='work\plain\knightscontract_manifest.toml work\locals\knightscontract_manifest.toml' KC_CMAKE_ARGS="-DREXGLUE_BUILD_TESTS=ON -DREXGLUE_PPC_TESTS_FAULT=ON" bash tools/build.sh "${2:-kc_gen}" \
      --target rexglue ppc_tests ppc_tests_locals ppc_tests_locals_fault;;
  test)  # the instruction tests three times: registers in ctx, in locals, and in locals with a planted fault (has to fail)
    cd third_party/rexglue-sdk/out/win-amd64 || exit 2
    for t in ppc_tests ppc_tests_locals ppc_tests_locals_fault; do
      timeout 100 ./$t.exe --reporter compact > "../../../../work/lists/$t.txt" 2>&1 &
    done; wait
    for t in ppc_tests ppc_tests_locals ppc_tests_locals_fault; do echo "$t: $(grep "^test cases" "../../../../work/lists/$t.txt")"; done;;
  done)  # the trial's options off again: the release is packed from this build folder
    KC_CMAKE_ARGS="-DKC_LOCALS=OFF -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_PPC_TESTS_FAULT=OFF" bash tools/build.sh "${2:-kc_done}";;
  build) KC_CMAKE_ARGS="-DKC_LOCALS=ON" bash tools/build.sh "${2:-kc_locals}" --target knightscontract knightscontract_locals kc_memory_test;;
  same) python tools/same_code.py generated/default generated/plain;;
  *) sed -n 2,8p "$0"; exit 2;;
esac
