#pragma once

#include <string>

namespace core {

struct LunarDate {
    int year = 1900;
    int month = 1; // 1..12
    int day = 1;   // 1..30
    bool leapMonth = false;
    bool valid = false;
};

LunarDate solarToLunar(int year, int month, int day);
std::wstring lunarMonthName(int month, bool leapMonth);
std::wstring lunarDayName(int day);
std::wstring lunarDateText(int year, int month, int day);

} // namespace core