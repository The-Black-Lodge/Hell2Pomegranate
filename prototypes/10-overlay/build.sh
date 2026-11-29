#!/bin/bash
# Builds the proxy libsdkencryptedappticket.dylib: loader + re-export of the renamed original.
set -euo pipefail
cd "$(dirname "$0")"
GAME="${GAME:-$HOME/Library/Application Support/Steam/steamapps/common/Hades II/Hades II.app}"
ORIG_NAME=libsdkencryptedappticket.orig.dylib
mkdir -p build
SRC="$GAME/Contents/Frameworks/$ORIG_NAME"
[ -f "$SRC" ] || SRC="$GAME/Contents/Frameworks/libsdkencryptedappticket.dylib"
# Link stub: an arm64 copy of the original whose install name points at the renamed file next to the proxy.
lipo "$SRC" -thin arm64 -output build/link-stub.dylib
install_name_tool -id "@loader_path/$ORIG_NAME" build/link-stub.dylib 2>/dev/null
IM=deps/imgui
mkdir -p build/obj
for f in $IM/imgui.cpp $IM/imgui_draw.cpp $IM/imgui_tables.cpp $IM/imgui_widgets.cpp $IM/imgui_demo.cpp; do
  o=build/obj/$(basename "$f" .cpp).o
  [ -f "$o" ] || clang++ -arch arm64 -mmacosx-version-min=11.0 -std=c++17 -O2 -I$IM -c "$f" -o "$o"
done
[ -f build/obj/imgui_impl_metal.o ] || clang++ -arch arm64 -mmacosx-version-min=11.0 -std=c++17 -O2 -fobjc-arc -I$IM -c $IM/backends/imgui_impl_metal.mm -o build/obj/imgui_impl_metal.o
rm -f build/obj/overlay.o
for f in frame render input; do
  clang++ -arch arm64 -mmacosx-version-min=11.0 -std=c++17 -O2 -fobjc-arc -Wall -I$IM -Ideps/SDL2/include -c $f.mm -o build/obj/$f.o
done
clang -arch arm64 -mmacosx-version-min=11.0 -O2 -Wall -Ideps/frida -c loader.c -o build/obj/loader.o
clang++ -arch arm64 -mmacosx-version-min=11.0 -dynamiclib \
  -install_name @rpath/libsdkencryptedappticket.dylib -compatibility_version 1.0.0 -current_version 1.0.0 \
  -Wl,-reexport_library,build/link-stub.dylib \
  -o build/libsdkencryptedappticket.dylib build/obj/*.o deps/frida/libfrida-gum.a -lresolv -Wl,-dead_strip \
  -framework Metal -framework QuartzCore -framework Foundation -framework AppKit
codesign -f -s - build/libsdkencryptedappticket.dylib
echo "built build/libsdkencryptedappticket.dylib"
otool -L build/libsdkencryptedappticket.dylib
