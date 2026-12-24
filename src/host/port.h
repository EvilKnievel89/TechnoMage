#ifndef TM_PORT_H
#define TM_PORT_H
/* Namen der Microsoft-CRT, die der gemeinsame Host-Code benutzt, unter Linux
 * auf die POSIX-Entsprechungen (Linux-Port, NOTES "Schritt 3"). _snprintf
 * schreibt bei Ueberlauf keine 0; die Aufrufer setzen sie selbst, snprintf
 * schadet dort nicht. */
#ifndef _WIN32
#include <stdio.h>
#include <strings.h>
#define _stricmp  strcasecmp
#define _strnicmp strncasecmp
#define _snprintf snprintf
#endif
#endif
