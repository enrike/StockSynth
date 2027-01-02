#!/bin/bash
# ixi audio — build the tests with AddressSanitizer + UndefinedBehaviorSanitizer and run them (Linux, needs xvfb
# and openbox). (From the ixi guide template, StockSynth names.)
# Usage: scripts/asan-build.sh [build dir]      (default: build-asan; a first build takes a while)
# Any ASan / UBSan report stops the test binary with an error, so "ALL OK" from every test is the goal.
#
# JUCE 9.0.6's LV2 *host* (used only by the host test, not by the plugin) reads an uninitialised bool
# (juce_LV2PluginFormat.cpp, ConfiguredEditorComponent::resizingSelf) when it opens an LV2 editor: the host test's
# copy of juce_audio_processors.cpp is compiled again without the bool check, the plugin keeps every check.
# The only C files are JUCE's bundled third-party libraries: libjpeg shifts negative values left (jidctint.c, jfdctint.c;
# harmless), reached when a test reads or writes a JPG. They are built without UBSan's shift check; every C++ file keeps it.
set -eo pipefail   # pipefail: or a test that fails before "| tail -1" would leave the script with exit 0
SRC=$(cd "$(dirname "$0")/.." && pwd)
BUILD=${1:-build-asan}
F="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined"
cmake -S "$SRC" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=OFF \
      -DCMAKE_CXX_FLAGS="$F -O1" -DCMAKE_C_FLAGS="$F -fno-sanitize=shift" -DCMAKE_EXE_LINKER_FLAGS="$F" -DCMAKE_SHARED_LINKER_FLAGS="$F" \
      -DCMAKE_MODULE_LINKER_FLAGS="$F" $CMAKE_ARGS
cmake --build "$BUILD" --target stocksynth_engine_tests stocksynth_plugin_tests stocksynth_host_tests
cd "$BUILD"
HOST=stocksynth_host_tests_artefacts/RelWithDebInfo/stocksynth_host_tests
eval "$(ninja -t commands $HOST | grep -E '^/usr/bin/c\+\+ .*stocksynth_host_tests.dir.*juce_audio_processors\.cpp\.o ' | head -1) -fno-sanitize=bool"
eval "$(ninja -t commands $HOST | tail -1)"
export UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ASAN_OPTIONS=detect_leaks=1
for r in 44100 48000 96000; do ./stocksynth_engine_tests $r | tail -1; done
"$SRC"/scripts/run-gui-tests.sh ./stocksynth_plugin_tests_artefacts/RelWithDebInfo/stocksynth_plugin_tests | tail -1
"$SRC"/scripts/run-gui-tests.sh ./$HOST StockSynth_artefacts/RelWithDebInfo/VST3/StockSynth.vst3 \
    StockSynth_artefacts/RelWithDebInfo/LV2/StockSynth.lv2 | tail -1
