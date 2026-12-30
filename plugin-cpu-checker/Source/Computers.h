#pragma once
#include "Checker.h"

// The computers a result can be shown for. Speed is Geekbench 7's single-core score (browser.geekbench.com, December 2026).
// Only the ratio between two of them matters. Cores leaves out the slow ones that save battery.
struct Computer { const char* name; const char* detail; double speed; int cores; };
inline const Computer computers[] =
{
    { "Typical computer",   "about as fast as a Mac with an M1",     2190, 4 },
    { "This computer",      "measured, not estimated",               0,    0 },
    { "Older Intel Mac",    "a Mac mini or MacBook Pro from 2018 or 2019", 1350, 6 },
    { "Mac with M2",        "2022 and 2023",                         2350, 4 },
    { "Mac with M3",        "2023 and 2024",                         2770, 4 },
    { "Mac with M4",        "2024 and 2025",                         3250, 4 },
    { "Mac with M5",        "2025 and 2026",                         3600, 4 },
    { "Older PC",           "like a Core i5-10400 or Ryzen 5 3600",  1480, 6 },
    { "Mid-range PC",       "like a Core i5-12400 or Ryzen 5 5600X", 1940, 6 },
    { "Fast PC",            "like a Core i7-13700K or Ryzen 7 7700X", 2490, 8 },
};
constexpr int thisComputer = 1;
