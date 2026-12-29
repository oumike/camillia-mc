// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0): the time zones its web
// config offers, here for the settings menu too.
#pragma once

#include <string.h>

struct TzOption {
    const char *label;
    const char *posix;   // a POSIX TZ string (McConfig::tzDef); its offsets run west
};

inline constexpr TzOption kTzOptions[] = {
    {"UTC",                              "UTC0"},
    {"US Hawaii (UTC-10)",               "HST10"},
    {"US Alaska (UTC-9/-8)",             "AKST9AKDT,M3.2.0,M11.1.0"},
    {"US Pacific (UTC-8/-7)",            "PST8PDT,M3.2.0,M11.1.0"},
    {"US Arizona (UTC-7)",               "MST7"},
    {"US Mountain (UTC-7/-6)",           "MST7MDT,M3.2.0,M11.1.0"},
    {"US Central (UTC-6/-5)",            "CST6CDT,M3.2.0,M11.1.0"},
    {"US Eastern (UTC-5/-4)",            "EST5EDT,M3.2.0,M11.1.0"},
    {"Canada Atlantic (UTC-4/-3)",       "AST4ADT,M3.2.0,M11.1.0"},
    {"Brazil, Brasilia (UTC-3)",         "BRT3"},
    {"Argentina (UTC-3)",                "ART3"},
    {"UK (UTC+0/+1)",                    "GMT0BST,M3.5.0/1,M10.5.0"},
    {"Central Europe (UTC+1/+2)",        "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Eastern Europe (UTC+2/+3)",        "EET-2EEST,M3.5.0/3,M10.5.0/4"},
    {"Moscow (UTC+3)",                   "MSK-3"},
    {"India (UTC+5:30)",                 "IST-5:30"},
    {"China, Singapore (UTC+8)",         "CST-8"},
    {"Perth (UTC+8)",                    "AWST-8"},
    {"Japan, Korea (UTC+9)",             "JST-9"},
    {"Brisbane (UTC+10)",                "AEST-10"},
    {"Sydney, Melbourne (UTC+10/+11)",   "AEST-10AEDT,M10.1.0,M4.1.0/3"},
    {"New Zealand (UTC+12/+13)",         "NZST-12NZDT,M9.5.0,M4.1.0/3"},
};
inline constexpr int kTzOptionCount = (int)(sizeof(kTzOptions) / sizeof(kTzOptions[0]));

// The option a stored zone is, -1 for one of the user's own (an imported
// settings file can hold any). An empty one is UTC.
inline int tzOptionIndex(const char *posix) {
    if (!posix || !posix[0]) return 0;
    for (int i = 0; i < kTzOptionCount; i++)
        if (strcmp(posix, kTzOptions[i].posix) == 0) return i;
    return -1;
}
