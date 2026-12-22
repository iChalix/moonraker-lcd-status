#pragma once
// Uhrzeit aus dem HTTP-Kopf "Date", z. B. "Tue, 22 Dec 2026 11:25:47 GMT".
// So braucht das Display für die Uhr weder Internet noch einen Zeitserver.

#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Sekunden seit 1970 (UTC), 0 = nicht lesbar
inline int64_t parseHttpDate(const char *s) {
  int d, y, h, mi, sec;
  char mon[4] = "";
  if (!s || sscanf(s, "%*3s, %2d %3s %4d %2d:%2d:%2d GMT", &d, mon, &y, &h, &mi, &sec) != 6) return 0;
  static const char names[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  const char *p = strlen(mon) == 3 ? strstr(names, mon) : nullptr;
  if (!p || (p - names) % 3 || y < 2024 || d < 1 || d > 31 || h > 23 || mi > 59 || sec > 60) return 0;
  // Tage seit 1970: das Jahr beginnt dafür im März, der Schalttag liegt am Ende
  int m = (int)(p - names) / 3 + 1;
  if (m <= 2) { m += 12; y--; }
  const int64_t days = 365LL * y + y / 4 - y / 100 + y / 400 + (153 * (m - 3) + 2) / 5 + d - 719469;
  return days * 86400 + h * 3600 + mi * 60 + sec;
}
