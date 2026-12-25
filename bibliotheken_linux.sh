#!/bin/sh
# Nur fuer Entwickler: SDL2 und ein ffmpeg nur mit Bink fuer das Hauptprogramm
# unter Linux bauen. Aufruf: bibliotheken_linux.sh SDL-QUELLORDNER ZIEL
# Ergebnis: ZIEL/sdl2 und ZIEL/ffmpeg. Was schon da ist, bleibt.
# Debian/Ubuntu: build-essential cmake ninja-build nasm pkg-config dpkg-dev
# libsdl2-dev (bringt die Header von X11, Wayland, Pulse, ALSA mit) libopenal-dev
set -eu
SDL=$(readlink -f "$1")
mkdir -p "$2"
ZIEL=$(readlink -f "$2")

if [ ! -f "$ZIEL/sdl2/lib/libSDL2-2.0.so.0" ]; then
    # X11, Wayland, Ton und libdecor erst zur Laufzeit laden: Was dem Rechner
    # des Spielers fehlt, stoert dann nicht.
    B=$(mktemp -d)
    cmake -S "$SDL" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$ZIEL/sdl2" -DCMAKE_INSTALL_LIBDIR=lib \
        -DSDL_STATIC=OFF -DSDL_TEST=OFF -DSDL_X11_SHARED=ON -DSDL_WAYLAND_SHARED=ON -DSDL_WAYLAND_LIBDECOR_SHARED=ON \
        -DSDL_PULSEAUDIO_SHARED=ON -DSDL_ALSA_SHARED=ON -DSDL_PIPEWIRE_SHARED=ON -DSDL_LIBSAMPLERATE=OFF -DSDL_RPATH=OFF >/dev/null
    cmake --build "$B"
    cmake --install "$B" --strip >/dev/null
    rm -rf "$B"
fi

if [ ! -f "$ZIEL/ffmpeg/lib/libavformat.a" ]; then
    # Aus dem Debian-Quellpaket, mit eigener, voruebergehender Paketliste
    T=$(mktemp -d)
    . /etc/os-release
    mkdir -p "$T/lists/partial" "$T/cache/archives/partial" "$T/src"
    S=/usr/share/keyrings/debian-archive-keyring
    [ -f $S.gpg ] && S=$S.gpg || S=$S.pgp
    echo "deb-src [signed-by=$S] https://deb.debian.org/debian $VERSION_CODENAME main" > "$T/src.list"
    cd "$T/src"
    apt_eigen() {
        apt-get -o Dir::Etc::sourcelist="$T/src.list" -o Dir::Etc::sourceparts=/dev/null \
                -o Dir::State::lists="$T/lists" -o Dir::Cache="$T/cache" "$@"
    }
    apt_eigen update
    apt_eigen source ffmpeg
    cd ffmpeg-*/
    ./configure --prefix="$ZIEL/ffmpeg" --disable-everything --disable-autodetect --disable-programs \
        --disable-doc --disable-network --enable-demuxer=bink \
        --enable-decoder=bink,binkaudio_rdft,binkaudio_dct --enable-swresample \
        --enable-static --disable-shared --enable-pic
    make -j"$(nproc)"
    make install
    cd /
    rm -rf "$T"
fi
