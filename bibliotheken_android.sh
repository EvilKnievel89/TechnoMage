#!/bin/bash
# Nur fuer Entwickler: SDL2, OpenAL Soft und ein ffmpeg nur mit Bink fuer die
# Android-App (arm64-v8a) nach werkzeuge/android/arm64. Einmal noetig, danach
# paket_android.py. Aufruf unter Windows in Git Bash: bibliotheken_android.sh
#
# Voraussetzungen (nichts wird geladen): Android-NDK r28c und CMake aus dem
# Android-SDK, werkzeuge/zig, dazu in werkzeuge/android/download:
#   SDL2-2.32.10.tar.gz openal-soft-1.25.2.tar.bz2 ffmpeg-7.1.3.tar.xz
# Umgebung: ANDROID_SDK_ROOT
set -euo pipefail
R=$(cygpath -m "$(cd "$(dirname "$0")" && pwd)")
SDK=${ANDROID_SDK_ROOT:?Ordner des Android-SDK angeben}
NDK=$(ls -d "$SDK"/ndk/* | sort -V | tail -1)
CM=$(ls -d "$SDK"/cmake/* | sort -V | tail -1)/bin
ZIG=$R/werkzeuge/zig/zig.exe
DL=$R/werkzeuge/android/download
Z=$R/werkzeuge/android
P=$Z/arm64
mkdir -p "$Z/src" "$Z/bau" "$Z/log" "$P"

for a in SDL2-2.32.10.tar.gz openal-soft-1.25.2.tar.bz2 ffmpeg-7.1.3.tar.xz; do
  [ -f "$DL/$a" ] || { echo "Es fehlt $DL/$a"; exit 1; }
  [ -d "$Z/src/${a%.tar.*}" ] || tar -xf "$(cygpath -u "$DL/$a")" -C "$(cygpath -u "$Z/src")"
done

# OpenAL Soft 1.25.2 uebersetzt mit clang 19 und der C-Bibliothek von Android
# an zwei Stellen nicht (tss_set nimmt dort void*, std::ranges::fill auf dem Feld)
python - "$Z/src/openal-soft-1.25.2" <<'PY'
import re, sys
def fix(name, pattern, new, done, count):
    p = sys.argv[1] + '/' + name
    s = open(p, encoding='utf-8').read()
    if done in s:
        return
    s, n = re.subn(pattern, new, s)
    if n != count:
        sys.exit('%s: Stelle nicht gefunden (%d)' % (name, n))
    open(p, 'w', encoding='utf-8', newline='\n').write(s)
fix('common/althreads.h', r'tss_set\(mTss, to_ptr\((\w+)\)\)',
    r'tss_set(mTss, const_cast<void*>(static_cast<const void*>(to_ptr(\1))))', 'tss_set(mTss, const_cast<void*>', 2)
fix('al/auxeffectslot.cpp', r'std::ranges::fill\(\*newarray \| std::views::drop\(newcount\), nullptr\);',
    'std::fill(newarray->begin() + newcount, newarray->end(), nullptr);', 'std::fill(newarray->begin() + newcount', 1)
PY

bau() {  # Name Quellordner Optionen...
  local n=$1 q=$2; shift 2
  "$CM/cmake.exe" -G Ninja "-DCMAKE_MAKE_PROGRAM=$CM/ninja.exe" -S "$Z/src/$q" -B "$Z/bau/$n" \
    "-DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM=android-26 -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$P" \
    "-DCMAKE_FIND_ROOT_PATH=$P" "$@" > "$Z/log/$n.log" 2>&1 \
  && "$CM/ninja.exe" -C "$Z/bau/$n" -j "${TM_JOBS:-6}" install >> "$Z/log/$n.log" 2>&1 \
  || { echo "$n: Fehler, siehe $Z/log/$n.log"; exit 1; }
  echo "$n fertig"
}
bau sdl2 SDL2-2.32.10 -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF
bau openal openal-soft-1.25.2 -DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_INSTALL_CONFIG=OFF \
    -DALSOFT_INSTALL_HRTF_DATA=OFF -DALSOFT_INSTALL_AMBDEC_PRESETS=OFF -DALSOFT_EMBED_HRTF_DATA=ON

# ffmpeg im Quellordner bauen: mit getrenntem Ordner stolpert make ueber die Pfade.
# Zeilen "can't open file" von configure sind harmlos.
cd "$(cygpath -u "$Z/src/ffmpeg-7.1.3")"
mkdir -p tmp
export TMPDIR=tmp ZIG_LOCAL_CACHE_DIR=$Z/bau/zig ZIG_GLOBAL_CACHE_DIR=$Z/bau/zig
export PATH="$(cygpath -u "$NDK/toolchains/llvm/prebuilt/windows-x86_64/bin"):$(cygpath -u "$NDK/prebuilt/windows-x86_64/bin"):$PATH"
{ ./configure --prefix="$P" --target-os=android --arch=aarch64 --enable-cross-compile \
    --cc="clang --target=aarch64-linux-android26" --host-cc="$ZIG cc" \
    --ar=llvm-ar --nm=llvm-nm --ranlib=llvm-ranlib --strip=llvm-strip \
    --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network \
    --enable-demuxer=bink --enable-decoder=bink,binkaudio_rdft,binkaudio_dct --enable-swresample \
    --disable-avdevice --disable-avfilter --disable-swscale --disable-postproc \
    --enable-static --disable-shared --enable-pic \
  && make -j "${TM_JOBS:-6}" && make install; } > "$Z/log/ffmpeg.log" 2>&1 \
  || { echo "ffmpeg: Fehler, siehe $Z/log/ffmpeg.log"; exit 1; }
echo "ffmpeg fertig"
ls "$P/lib"/*.so "$P/lib"/*.a
