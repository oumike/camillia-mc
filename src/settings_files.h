// SPDX-License-Identifier: GPL-3.0-or-later
// When a settings file on the card was made, and the order the import menu
// lists them in: newest first.
#pragma once

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

// The local date and time in a name like mc-config-20261229-141510.yaml (or
// wadamesh's meshcore-backup-YYYYMMDD-HHMMSS.json), 0 when it has none.
inline time_t settingsNameTime(const char *name) {
    for (const char *p = name; p && *p; p++) {
        if (!isdigit((unsigned char)*p) || (p > name && isdigit((unsigned char)p[-1]))) continue;
        size_t run = 0;
        while (isdigit((unsigned char)p[run])) run++;
        if (run != 8 || (p[8] != '-' && p[8] != '_')) continue;
        size_t clock = 0;
        while (isdigit((unsigned char)p[9 + clock])) clock++;
        if (clock != 6) continue;
        int y, mo, d, h, mi, s;
        if (sscanf(p, "%4d%2d%2d%*c%2d%2d%2d", &y, &mo, &d, &h, &mi, &s) != 6) continue;
        if (y < 2020 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 59) continue;
        struct tm t = {};
        t.tm_year = y - 1900;
        t.tm_mon = mo - 1;
        t.tm_mday = d;
        t.tm_hour = h;
        t.tm_min = mi;
        t.tm_sec = s;
        t.tm_isdst = -1;
        const time_t at = mktime(&t);
        return at > 0 ? at : 0;
    }
    return 0;
}

// The name's stamp wins: copying a file can change its date on the card. A file
// date before 2020 was written with no clock set, so it counts as none (0).
inline time_t settingsFileTime(const char *name, time_t modified) {
    const time_t stamped = settingsNameTime(name);
    if (stamped) return stamped;
    return modified >= (time_t)1577836800 ? modified : 0;
}

// Puts `item` in its place in list[0..count), newest first and undated last,
// then by name. A full list drops its oldest. T has `when` and `label`.
template <typename T>
int settingsFileInsert(T *list, int count, int cap, const T &item) {
    int at = count;
    while (at > 0 && (item.when > list[at - 1].when ||
                      (item.when == list[at - 1].when && strcmp(item.label, list[at - 1].label) < 0))) {
        at--;
    }
    if (at >= cap) return count;
    if (count < cap) count++;
    for (int i = count - 1; i > at; i--) list[i] = list[i - 1];
    list[at] = item;
    return count;
}

// "2026-12-29 14:15", or "2026-12-29 2:15 PM"; empty for 0.
inline void settingsFileDateText(char *out, size_t cap, time_t when, bool hour12) {
    if (!cap) return;
    out[0] = '\0';
    if (!when) return;
    struct tm t;
    localtime_r(&when, &t);
    char day[16];
    strftime(day, sizeof day, "%Y-%m-%d", &t);
    if (hour12) {
        snprintf(out, cap, "%s %d:%02d %s", day, (t.tm_hour + 11) % 12 + 1, t.tm_min, t.tm_hour < 12 ? "AM" : "PM");
    } else {
        snprintf(out, cap, "%s %02d:%02d", day, t.tm_hour, t.tm_min);
    }
}
