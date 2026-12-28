#!/bin/sh
# TechnoMage-Installer fuer Linux (@PROZESSOR@). Start: sh TechnoMage-Installer-Linux-@NAME@.run
# Installer for Linux (@PROZESSOR@). To start:           sh TechnoMage-Installer-Linux-@NAME@.run
#
# Diese Datei ist ein Skript mit angehaengtem Inhalt (paket_linux.py). Es packt
# Python, SDL2 und das Fenster in einen eigenen Ordner aus und startet es; beim
# Beenden wird der Ordner geloescht. Es braucht kein Root und aendert nichts am System.
set -eu
ab=@AB@
laenge=@LAENGE@

# getconf: Auf dem Raspberry Pi gibt es 32-Bit-Systeme mit 64-Bit-Kernel
case "$(uname -s) $(uname -m) $(getconf LONG_BIT 2>/dev/null || echo 64)" in
"Linux @PROZESSOR@ 64") ;;
"Linux x86_64 64") echo "TechnoMage: Für diesen Rechner ist TechnoMage-Installer-Linux-AMD64.run richtig. / Please use TechnoMage-Installer-Linux-AMD64.run on this computer." >&2; exit 1 ;;
"Linux aarch64 64") echo "TechnoMage: Für diesen Rechner ist TechnoMage-Installer-Linux-ARM64.run richtig. / Please use TechnoMage-Installer-Linux-ARM64.run on this computer." >&2; exit 1 ;;
*) echo "TechnoMage: Gebraucht wird ein Linux mit 64 Bit (x86_64 oder ARM64). / This needs 64-bit Linux (x86_64 or ARM64)." >&2; exit 1 ;;
esac
glibc=$(getconf GNU_LIBC_VERSION 2>/dev/null | sed 's/.* //') || glibc=
if [ -z "$glibc" ] || [ "$(printf '%s\n' 2.38 "$glibc" | sort -V | head -n 1)" != 2.38 ]; then
    echo "TechnoMage: Dieses Linux ist zu alt (gebraucht wird glibc 2.38, vorhanden: ${glibc:-keine}). / This Linux is too old (glibc 2.38 needed, found: ${glibc:-none})." >&2
    exit 1
fi

datei=$(readlink -f -- "$0")
case "${XDG_CACHE_HOME:-}" in
/*) basis=$XDG_CACHE_HOME ;;
*) basis=${HOME:-/tmp}/.cache ;;
esac
mkdir -p -- "$basis"
ordner=$(mktemp -d -- "$basis/TechnoMage-Installer.XXXXXX")
trap 'rm -rf -- "$ordner"' EXIT
trap 'exit 1' HUP INT TERM
tail -c "+$ab" -- "$datei" | head -c "$laenge" | tar -xzf - -C "$ordner" --no-same-owner
"$ordner/start/python/bin/python3" -X utf8 -I -B "$ordner/start/fenster.py" "$datei" "$ordner" "$@" && e=0 || e=$?
exit "$e"
