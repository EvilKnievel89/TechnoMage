#!/bin/sh
# TechnoMage-Installer fuer Linux (x86_64). Start: sh TechnoMage-Installer-Linux-AMD64.run
# Installer for Linux (x86_64). To start:           sh TechnoMage-Installer-Linux-AMD64.run
#
# Diese Datei ist ein Skript mit angehaengtem Inhalt (paket_linux.py). Es packt
# Python, SDL2 und das Fenster in einen eigenen Ordner aus und startet es; beim
# Beenden wird der Ordner geloescht. Es braucht kein Root und aendert nichts am System.
set -eu
ab=@AB@
laenge=@LAENGE@

case "$(uname -s) $(uname -m)" in
"Linux x86_64") ;;
*) echo "TechnoMage: Gebraucht wird Linux auf einem PC mit 64 Bit. / This needs 64-bit Linux on a PC (x86_64)." >&2; exit 1 ;;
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
