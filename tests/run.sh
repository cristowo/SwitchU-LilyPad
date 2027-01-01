#!/bin/sh
# The tests run on a computer, not on the console: sh tests/run.sh [name...]
# They need g++ 12 or later, zlib and nlohmann-json (Debian and Ubuntu:
# apt install g++ zlib1g-dev nlohmann-json3-dev).
cd "$(dirname "$0")/.." || exit 1
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
M=projects/menu/src
INC="-std=c++20 -I$M -I$M/core -Itests -Iprojects/common/include -Ilib/nxui/include/nxui -Iprojects/music/module
     -Iprojects/media/online -Iprojects/media -Iprojects/media/upstream -idirafter lib/nxui/include"
[ $# -gt 0 ] || set -- $(cd tests && ls *_test.cpp | sed 's/_test\.cpp$//')
for name in "$@"; do
    case $name in # what each one needs besides itself
        widget_model) with=$M/core/WidgetModel.cpp ;;
        grid_navigation) with=$(grep -l "findGridNavigationTarget(" -r $M --include=*Nav*.cpp | head -n 1) ;;
        backgrounds_config) with=$M/core/Config.cpp ;;
        cover_store) with=$M/launcher/CoverStore.cpp ;;
        ready_icons) with="$M/icons/ReadyIcons.cpp -lz" ;;
        own_theme) with="$M/core/ThemePreset.cpp $M/core/OwnTheme.cpp lib/nxui/src/core/Theme.cpp" ;;
        *) with= ;;
    esac
    (
        if ${CXX:-g++} $INC "tests/${name}_test.cpp" $with -o "$OUT/$name" -lpthread 2>"$OUT/$name.log" &&
            "$OUT/$name" >>"$OUT/$name.log" 2>&1; then
            echo "PASS $name"
        else
            echo "FAIL $name"
            head -n 8 "$OUT/$name.log"
            touch "$OUT/failed"
        fi
    ) &
done
wait
[ ! -e "$OUT/failed" ]
