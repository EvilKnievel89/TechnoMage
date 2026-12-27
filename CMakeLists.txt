# =============================================================================
# TechnoMage - Hauptprogramm (Windows, 32 Bit) ohne Spielcode; Linux, Android: cmake/Linux.cmake
#
# Enthaelt nur eigenen Code und die Laufzeit von pcrecomp. Der uebersetzte
# Spielcode entsteht beim Spieler als spielcode.dll (konverter/), siehe
# src/getrennt/spielcode.h. Gebaut wird mit paket.cmd.
# =============================================================================
cmake_minimum_required(VERSION 3.20)
if(NOT CMAKE_HOST_WIN32 OR CMAKE_TOOLCHAIN_FILE)     # Toolchain: Android, siehe paket_android.py
  project(TechnoMagePublish C)
  include(cmake/Version.cmake)
  include(cmake/Linux.cmake)
  return()
endif()
project(TechnoMagePublish C CXX RC)
include(cmake/Version.cmake)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "Der Host braucht MSVC fuer 32 Bit (native32 nutzt dessen Inline-Assembler)")
endif()
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# CRT fest einbinden: Beim Spieler ist sonst das VC-Redistributable noetig.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(RT "${CMAKE_SOURCE_DIR}/pcrecomp/runtime")
set(LIBS "${CMAKE_SOURCE_DIR}/werkzeuge/bibliotheken")

file(GLOB HOST_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/host/*.c")
add_executable(tm_recomp ${HOST_SOURCES}
  src/getrennt/spielcode.c
  ${RT}/native32/native32.c          # bindet eh32.c und x87crt.c selbst ein
  ${RT}/recomp32/image_loader.c
  ${RT}/recomp32/recomp_trace.c
  ${RT}/recomp32/crash_report.c)
target_include_directories(tm_recomp PRIVATE src/getrennt src/host ${RT}/native32 ${RT}/recomp32
  ${LIBS}/khronos ${LIBS}/SDL2/include ${LIBS}/openal/include)
target_compile_definitions(tm_recomp PRIVATE TM_SPIELCODE_DLL RECOMP_RETADDR=0u RECOMP_FLAT_MEMORY RECOMP_LOCAL_REGS
  _CRT_SECURE_NO_WARNINGS SDL_MAIN_HANDLED AL_ALEXT_PROTOTYPES)
target_compile_options(tm_recomp PRIVATE /W3 /wd4996)
# /d1trimfile: keine Ordnernamen des Baurechners in __FILE__
target_compile_options(tm_recomp PRIVATE "/d1trimfile:${CMAKE_SOURCE_DIR}/")
set_source_files_properties(${RT}/native32/native32.c PROPERTIES COMPILE_OPTIONS "/FIspielcode.h")

# Der Guest belegt 0x00400000..0x0190C000, der Host liegt weit darueber.
# /NXCOMPAT ist noetig: Rueckrufe von Windows in den Guest laufen ueber den
# DEP-Fehler beim Ausfuehren des (nicht ausfuehrbaren) Originalcodes.
target_link_options(tm_recomp PRIVATE /BASE:0x60000000 /FIXED:NO /DYNAMICBASE:NO /NXCOMPAT
  /LARGEADDRESSAWARE /STACK:0x40000 /MANIFESTUAC:NO /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup /DEBUG:NONE
  "/DEF:${CMAKE_SOURCE_DIR}/src/getrennt/host.def" /DELAYLOAD:SDL2.dll /DELAYLOAD:OpenAL32.dll)

# tm_recomp.lib: damit bindet der Konverter spielcode.dll an das Programm
set_target_properties(tm_recomp PROPERTIES ENABLE_EXPORTS ON LINK_DEPENDS "${CMAKE_SOURCE_DIR}/src/getrennt/host.def")

set(OPENAL_IMPLIB "${CMAKE_BINARY_DIR}/openal32_imp.lib")
add_custom_command(OUTPUT "${OPENAL_IMPLIB}"
  COMMAND lib /nologo /machine:x86 "/def:${CMAKE_SOURCE_DIR}/src/host/openal32.def" "/out:${OPENAL_IMPLIB}"
  DEPENDS "${CMAKE_SOURCE_DIR}/src/host/openal32.def")
add_custom_target(openal_implib DEPENDS "${OPENAL_IMPLIB}")
add_dependencies(tm_recomp openal_implib)
target_link_libraries(tm_recomp PRIVATE kernel32 user32 gdi32 ole32 shell32 winmm dbghelp opengl32 delayimp
  "${LIBS}/SDL2/lib/x86/SDL2.lib" "${OPENAL_IMPLIB}")

# --------------------------------------------------------------- Installer
# Fenster im Stil des Hauptmenues; paket.py haengt den Konverter an die EXE.
# Bilder und Symbol erzeugt paket.py vorher in build/setup.
set(SETUP_BILDER "${CMAKE_BINARY_DIR}/setup")
add_executable(installer WIN32 src/setup/setup.cpp src/setup/zeichnen.cpp src/setup/nutzlast.cpp src/setup/setup.rc)
set_target_properties(installer PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_definitions(installer PRIVATE UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00 _CRT_SECURE_NO_WARNINGS)
target_compile_options(installer PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W3 /EHsc /utf-8>)
target_include_directories(installer PRIVATE src/setup "${SETUP_BILDER}")
set_property(SOURCE src/setup/setup.rc PROPERTY OBJECT_DEPENDS "${SETUP_BILDER}/hintergrund.jpg;${SETUP_BILDER}/setup.ico;${CMAKE_SOURCE_DIR}/src/setup/setup.manifest")
target_link_options(installer PRIVATE /MANIFEST:NO /NXCOMPAT /DYNAMICBASE /DEBUG:NONE)
target_link_libraries(installer PRIVATE gdiplus cabinet shell32 ole32 user32 gdi32)
