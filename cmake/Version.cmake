# Versionsnummer fuer das Hauptmenue (src/host/ui.c). Sie steht nur in
# src/setup/setup.rc, dieselbe hat der Installer in seinen Dateieigenschaften.
file(STRINGS "${CMAKE_SOURCE_DIR}/src/setup/setup.rc" TM_ZEILE REGEX "^FILEVERSION [0-9]+,[0-9]+,[0-9]+,[0-9]+")
if(NOT TM_ZEILE MATCHES "^FILEVERSION ([0-9]+),([0-9]+),([0-9]+),")
  message(FATAL_ERROR "In src/setup/setup.rc fehlt FILEVERSION")
endif()
set(TM_VERSION "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/setup/setup.rc")
set_property(SOURCE "${CMAKE_SOURCE_DIR}/src/host/ui.c" APPEND PROPERTY COMPILE_DEFINITIONS "TM_VERSION=\"${TM_VERSION}\"")
