# =============================================================================
# TechnoMage - Hauptprogramm fuer Linux (64 Bit, x86_64 und ARM64) ohne Spielcode, aus
# CMakeLists.txt eingebunden. Gebaut wird mit paket_linux.py.
#
# Statt native32 dient win32hle aus pcrecomp als Ersatz fuer Windows. Der
# Speicher des Spiels ist ein 4-GB-Block bei RECOMP_MEM_BASE. Der uebersetzte
# Spielcode entsteht beim Spieler als spielcode.so (konverter/).
#
# Fuer Android (paket_android.py) wird daraus libmain.so der App-Huelle. Spielcode
# und Spieldaten fuegt der Konverter beim Spieler ein (konverter/android.py).
# =============================================================================
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Das Hauptprogramm fuer Linux ist 64 Bit (Speicher des Spiels als Block)")
endif()
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(TM_SDL "" CACHE PATH "Prefix der eigenen SDL2 (bibliotheken_linux.sh)")
set(TM_FFMPEG "" CACHE PATH "Prefix des ffmpeg nur mit Bink (bibliotheken_linux.sh)")
set(TM_WINE "" CACHE PATH "include/wine/windows aus libwine-dev: Typen von Windows und DirectX")
if(ANDROID)                             # alles aus bibliotheken_android.sh
  set(TM_SDL "${TM_ANDROID_LIBS}")
  set(TM_FFMPEG "${TM_ANDROID_LIBS}")
endif()
foreach(f "${TM_SDL}/include/SDL2/SDL.h" "${TM_FFMPEG}/lib/libavformat.a" "${TM_WINE}/windows.h")
  if(NOT EXISTS "${f}")
    message(FATAL_ERROR "Fehlt: ${f} (siehe README, Selbst bauen)")
  endif()
endforeach()

set(RT "${CMAKE_SOURCE_DIR}/pcrecomp/runtime")
file(GLOB HLE_SOURCES CONFIGURE_DEPENDS "${RT}/win32hle/*.c")
file(GLOB HOST_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/host/*.c" "${CMAKE_SOURCE_DIR}/src/host/lin/*.c")
# nur Windows: Start, Import-Umleitung, Fenster, COM, Spielstandordner
list(FILTER HOST_SOURCES EXCLUDE REGEX "/host/(main|shims|savedir|glwin|hcom_win|plat_win)\\.c$")
if(ANDROID)
  add_library(tm_recomp SHARED ${HOST_SOURCES} ${HLE_SOURCES})
  set_target_properties(tm_recomp PROPERTIES OUTPUT_NAME main)
  # 128 GB statt 16 TB: manche Kernel kennen nur Orte unter 512 GB (auch in konverter/spielcode.py)
  set(MEM_BASE 0x2000000000ull)
else()
  list(APPEND HOST_SOURCES "${CMAKE_SOURCE_DIR}/src/getrennt/linux/spielcode_lin.c")
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(OPENAL REQUIRED IMPORTED_TARGET openal)
  add_executable(tm_recomp ${HOST_SOURCES} ${HLE_SOURCES})
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    set(MEM_BASE 0x1000000000ull)       # 64 GB: unter 512 GB (Raspberry Pi 4), auch in konverter/spielcode.py
  else()
    set(MEM_BASE 0x100000000000ull)
  endif()
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
  # char mit Vorzeichen und getrenntes Multiplizieren/Addieren wie auf x86; ohne
  # WINE_UNIX_LIB belegen die Wine-Header das Register x18
  target_compile_options(tm_recomp PRIVATE -fsigned-char -ffp-contract=off)
  target_compile_definitions(tm_recomp PRIVATE WINE_UNIX_LIB)
endif()
target_include_directories(tm_recomp PRIVATE
  src/getrennt/linux src/getrennt src/host src/host/lin ${RT}/recomp32 ${RT}/win32hle
  "${TM_FFMPEG}/include" "${TM_SDL}/include" "${TM_SDL}/include/SDL2" "${TM_KHRONOS}")
target_compile_definitions(tm_recomp PRIVATE TM_SPIELCODE_DLL RECOMP_RETADDR=0u RECOMP_LOCAL_REGS
  RECOMP_MEM_BASE=${MEM_BASE} HLE_WITH_FFMPEG)
# -fno-strict-aliasing, -fwrapv: Speicher und Ueberlauf wie im Original.
# -ffile-prefix-map: keine Ordnernamen des Baurechners in __FILE__
target_compile_options(tm_recomp PRIVATE -O2 -fno-strict-aliasing -fwrapv "-ffile-prefix-map=${CMAKE_SOURCE_DIR}/=")
set_source_files_properties(${HLE_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
# Tabelle der Funktionen aus spielcode.so statt aus dem Programm (spielcode.h)
set_source_files_properties(${RT}/win32hle/host_lite.c PROPERTIES COMPILE_OPTIONS
  "-w;-include;${CMAKE_SOURCE_DIR}/src/getrennt/spielcode.h")
# Wine-Header hinter denen des Systems
set_source_files_properties(${HOST_SOURCES} PROPERTIES COMPILE_OPTIONS
  "-Wall;-Wno-unused-function;-Wno-unknown-pragmas;-Wno-nonnull;-Wno-format-truncation;-idirafter;${TM_WINE}")
set_source_files_properties(${CMAKE_SOURCE_DIR}/src/host/audio.c PROPERTIES COMPILE_DEFINITIONS AL_ALEXT_PROTOTYPES)

target_link_libraries(tm_recomp PRIVATE
  ${TM_FFMPEG}/lib/libavformat.a ${TM_FFMPEG}/lib/libavcodec.a ${TM_FFMPEG}/lib/libswresample.a ${TM_FFMPEG}/lib/libavutil.a)
if(ANDROID)
  target_link_libraries(tm_recomp PRIVATE "${TM_SDL}/lib/libSDL2.so" "${TM_SDL}/lib/libopenal.so" android log dl m z)
  # -Bsymbolic: Der Assembler von ffmpeg spricht seine Tabellen direkt an
  target_link_options(tm_recomp PRIVATE -Wl,-Bsymbolic -Wl,-soname,libmain.so)
  # Spieldaten kommen aus der APK (src/host/lin/apkfs.c)
  foreach(f open __open_2 fopen stat lstat access opendir readdir closedir realpath chdir getcwd)
    target_link_options(tm_recomp PRIVATE -Wl,--wrap=${f})
  endforeach()
  return()
endif()
target_link_libraries(tm_recomp PRIVATE
  "${TM_SDL}/lib/libSDL2-2.0.so.0" PkgConfig::OPENAL pthread dl m)
# -rdynamic: spielcode.so holt sich Register und Funktionen aus dem Programm.
# Bibliotheken liegen beim Spieler in lib/ neben dem Programm.
target_link_options(tm_recomp PRIVATE -rdynamic -Wl,--as-needed -s)
set_target_properties(tm_recomp PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN/lib")
