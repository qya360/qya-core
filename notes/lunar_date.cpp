#include "notes/lunar_date.h"

namespace core {

namespace {

// Lunar size/leap table for 1900..2100. Bits: leap month (low 4), month sizes (bits
// 0x8000..0x10), leap month size (bit 0x10000).
const unsigned int kLunarInfo[201] = {
    0x04bd8, 0x04ae0, 0x0a570, 0x054d5, 0x0d260, 0x0d950, 0x16554, 0x056a0, 0x09ad0, 0x055d2, // 1900-1909
    0x04ae0, 0x0a5b6, 0x0a4d0, 0x0d250, 0x1d255, 0x0b540, 0x0d6a0, 0x0ada2, 0x095b0, 0x14977, // 1910-1919
    0x04970, 0x0a4b0, 0x0b4b5, 0x06a50, 0x06d40, 0x1ab54, 0x02b60, 0x09570, 0x052f2, 0x04970, // 1920-1929
    0x06566, 0x0d4a0, 0x0ea50, 0x06e95, 0x05ad0, 0x02b60, 0x186e3, 0x092e0, 0x1c8d7, 0x0c950, // 1930-1939
    0x0d4a0, 0x1d8a6, 0x0b550, 0x056a0, 0x1a5b4, 0x025d0, 0x092d0, 0x0d2b2, 0x0a950, 0x0b557, // 1940-1949
    0x06ca0, 0x0b550, 0x15355, 0x04da0, 0x0a5b0, 0x14573, 0x052b0, 0x0a9a8, 0x0e950, 0x06aa0, // 1950-1959
    0x0aea6, 0x0ab50, 0x04b60, 0x0aae4, 0x0a570, 0x05260, 0x0f263, 0x0d950, 0x05b57, 0x056a0, // 1960-1969
    0x096d0, 0x04dd5, 0x04ad0, 0x0a4d0, 0x0d4d4, 0x0d250, 0x0d558, 0x0b540, 0x0b6a0, 0x195a6, // 1970-1979
    0x095b0, 0x049b0, 0x0a974, 0x0a4b0, 0x0b27a, 0x06a50, 0x06d40, 0x0af46, 0x0ab60, 0x09570, // 1980-1989
    0x04af5, 0x04970, 0x064b0, 0x074a3, 0x0ea50, 0x06b58, 0x055c0, 0x0ab60, 0x096d5, 0x092e0, // 1990-1999
    0x0c960, 0x0d954, 0x0d4a0, 0x0da50, 0x07552, 0x056a0, 0x0abb7, 0x025d0, 0x092d0, 0x0cab5, // 2000-2009
    0x0a950, 0x0b4a0, 0x0baa4, 0x0ad50, 0x055d9, 0x04ba0, 0x0a5b0, 0x15176, 0x052b0, 0x0a930, // 2010-2019
    0x07954, 0x06aa0, 0x0ad50, 0x05b52, 0x04b60, 0x0a6e6, 0x0a4e0, 0x0d260, 0x0ea65, 0x0d530, // 2020-2029
    0x05aa0, 0x076a3, 0x096d0, 0x04afb, 0x04ad0, 0x0a4d0, 0x1d0b6, 0x0d250, 0x0d520, 0x0dd45, // 2030-2039
    0x0b5a0, 0x056d0, 0x055b2, 0x049b0, 0x0a577, 0x0a4b0, 0x0aa50, 0x1b255, 0x06d20, 0x0ada0, // 2040-2049
    0x14b63, 0x09370, 0x049f8, 0x04970, 0x064b0, 0x168a6, 0x0ea50, 0x06b20, 0x1a6c4, 0x0aae0, // 2050-2059
    0x0a2e0, 0x0d2e3, 0x0c960, 0x0d557, 0x0d4a0, 0x0da50, 0x05d55, 0x056a0, 0x0a6d0, 0x055d4, // 2060-2069
    0x052d0, 0x0a9b8, 0x0a950, 0x0b4a0, 0x0b6a6, 0x0ad50, 0x055a0, 0x0aba4, 0x0a5b0, 0x052b0, // 2070-2079
    0x0b273, 0x06930, 0x07337, 0x06aa0, 0x0ad50, 0x14b55, 0x04b60, 0x0a570, 0x054e4, 0x0d160, // 2080-2089
    0x0e968, 0x0d520, 0x0daa0, 0x16aa6, 0x056d0, 0x04ae0, 0x0a9d4, 0x0a2d0, 0x0d150, 0x0f252, // 2090-2099
    0x0d520                                                                                    // 2100
};

int leapMonthOf(int year)
{
    return static_cast<int>(kLunarInfo[year - 1900] & 0xfU);
}

int leapDaysOf(int year)
{
    if (leapMonthOf(year) == 0) {
        return 0;
    }
    return (kLunarInfo[year - 1900] & 0x10000U) != 0 ? 30 : 29;
}

int monthDaysOf(int year, int month)
{
    return (kLunarInfo[year - 1900] & (0x10000U >> month)) != 0 ? 30 : 29;
}

int yearDaysOf(int year)
{
    int sum = 348;
    for (unsigned int bit = 0x8000U; bit > 0x8U; bit >>= 1) {
        if ((kLunarInfo[year - 1900] & bit) != 0) {
            ++sum;
        }
    }
    return sum + leapDaysOf(year);
}

long long daysFromCivil(int y, int m, int d)
{
    y -= m <= 2 ? 1 : 0;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned int yoe = static_cast<unsigned int>(y - era * 400);
    const unsigned int doy =
        (153U * static_cast<unsigned int>(m + (m > 2 ? -3 : 9)) + 2U) / 5U + static_cast<unsigned int>(d) - 1U;
    const unsigned int doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
    return static_cast<long long>(era) * 146097LL + static_cast<long long>(doe) - 719468LL;
}

} // namespace

LunarDate solarToLunar(int year, int month, int day)
{
    LunarDate result;
    if (year < 1900 || year > 2100 || month < 1 || month > 12 || day < 1 || day > 31) {
        return result;
    }
    const long long base = daysFromCivil(1900, 1, 31);
    long long offset = daysFromCivil(year, month, day) - base;
    if (offset < 0) {
        return result;
    }
    int lunarYear = 1900;
    int yearDays = 0;
    while (lunarYear < 2100) {
        yearDays = yearDaysOf(lunarYear);
        if (offset < yearDays) {
            break;
        }
        offset -= yearDays;
        ++lunarYear;
    }
    if (lunarYear >= 2100) {
        return result;
    }
    const int leap = leapMonthOf(lunarYear);
    int lunarMonth = 1;
    bool isLeap = false;
    for (int m = 1; m <= 12; ++m) {
        const int days = monthDaysOf(lunarYear, m);
        if (offset < days) {
            lunarMonth = m;
            isLeap = false;
            break;
        }
        offset -= days;
        if (leap == m) {
            const int leapDays = leapDaysOf(lunarYear);
            if (offset < leapDays) {
                lunarMonth = m;
                isLeap = true;
                break;
            }
            offset -= leapDays;
        }
    }
    result.year = lunarYear;
    result.month = lunarMonth;
    result.day = static_cast<int>(offset) + 1;
    result.leapMonth = isLeap;
    result.valid = true;
    return result;
}

std::wstring lunarMonthName(int month, bool leapMonth)
{
    static const wchar_t* const names[12] = { L"正月", L"二月", L"三月", L"四月", L"五月", L"六月",
                                              L"七月", L"八月", L"九月", L"十月", L"冬月", L"腊月" };
    if (month < 1 || month > 12) {
        return std::wstring();
    }
    return std::wstring(leapMonth ? L"闰" : L"") + names[month - 1];
}

std::wstring lunarDayName(int day)
{
    static const wchar_t* const tens[3] = { L"初", L"十", L"廿" };
    static const wchar_t* const digits[10] = { L"", L"一", L"二", L"三", L"四", L"五", L"六", L"七", L"八", L"九" };
    if (day < 1 || day > 30) {
        return std::wstring();
    }
    if (day == 10) {
        return L"初十";
    }
    if (day == 20) {
        return L"二十";
    }
    if (day == 30) {
        return L"三十";
    }
    const int group = (day - 1) / 10;
    const int index = day % 10;
    return std::wstring(tens[group]) + digits[index];
}

std::wstring lunarDateText(int year, int month, int day)
{
    const LunarDate lunar = solarToLunar(year, month, day);
    if (!lunar.valid) {
        return std::wstring();
    }
    return lunarMonthName(lunar.month, lunar.leapMonth) + lunarDayName(lunar.day);
}

} // namespace core