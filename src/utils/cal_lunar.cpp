#include "cal_lunar.h"
#include <cstring>
#include <cstdio>

struct LunarYearInfo {
    int year;
    uint32_t data;
};

struct FestivalRule {
    int month;
    int day;
    const char *name;
};

static constexpr LunarYearInfo kLunarYears[] = {
    {2023, 0x05b52}, {2024, 0x04b60}, {2025, 0x0a6e6}, {2026, 0x0a4e0},
    {2027, 0x0d260}, {2028, 0x0ea65}, {2029, 0x0d530}, {2030, 0x05aa0},
    {2031, 0x076a3}, {2032, 0x096d0}, {2033, 0x04afb}, {2034, 0x04ad0},
    {2035, 0x0a4d0},
};

static const char *const kLunarDayNames[] = {
    "", "初一","初二","初三","初四","初五","初六","初七","初八","初九","初十",
    "十一","十二","十三","十四","十五","十六","十七","十八","十九","二十",
    "廿一","廿二","廿三","廿四","廿五","廿六","廿七","廿八","廿九","三十",
};

static const char *const kLunarMonthNames[] = {
    "", "正月","二月","三月","四月","五月","六月",
    "七月","八月","九月","十月","冬月","腊月",
};

static const char *const kSolarTermNames[] = {
    "小寒","大寒","立春","雨水","惊蛰","春分","清明","谷雨",
    "立夏","小满","芒种","夏至","小暑","大暑","立秋","处暑",
    "白露","秋分","寒露","霜降","立冬","小雪","大雪","冬至",
};

static constexpr int kLunarLeapMonthMask = 0x0f;
static constexpr uint32_t kLunarLeapMonthDaysMask = 0x10000;
static constexpr uint32_t kLunarMonthDaysBaseMask = 0x10000;
static constexpr int kLunarYearDaysFirstMask = 0x8000;
static constexpr int kLunarYearDaysLastMask = 0x8;
static constexpr int kLunarBaseYear = 2023;
static constexpr int kLunarBaseMonth = 1;
static constexpr int kLunarBaseDay = 22;
static constexpr int kLunarSmallMonthDays = 29;
static constexpr int kLunarLargeMonthDays = 30;
static constexpr int kLunarYearBaseDays = 12 * 29;

static constexpr uint8_t kSolarTermDays[12][24] = {
    {6,20,4,19,5,20,4,19,5,20,5,21,6,22,7,22,7,22,8,23,7,22,6,21},
    {5,20,3,18,5,20,4,20,5,21,5,21,7,22,7,23,7,23,8,23,7,22,7,21},
    {5,20,4,18,5,20,5,20,5,21,5,21,7,23,7,23,7,23,8,23,7,22,7,22},
    {5,20,4,19,6,21,5,20,6,21,6,21,7,23,8,23,8,23,8,23,7,22,7,22},
    {6,20,4,19,5,20,4,19,5,20,5,21,6,22,7,22,7,22,8,23,7,22,6,21},
    {5,20,3,18,5,20,4,20,5,21,5,21,7,22,7,23,7,23,8,23,7,22,7,21},
    {5,20,4,18,5,20,5,20,5,21,5,21,7,23,7,23,7,23,8,23,7,22,7,22},
    {5,20,4,19,6,21,5,20,6,21,6,21,7,23,8,23,8,23,8,23,7,22,7,22},
    {6,20,4,19,5,20,4,19,5,20,5,21,6,22,7,22,7,22,8,23,7,22,6,21},
    {5,20,3,18,5,20,4,20,5,21,5,21,7,22,7,23,7,23,8,23,7,22,7,21},
    {5,20,4,18,5,20,5,20,5,21,5,21,7,23,7,23,7,23,8,23,7,22,7,22},
    {5,20,4,19,6,21,5,20,5,21,6,21,7,23,7,23,8,23,8,23,7,22,7,22},
};

static const int kSolarTermYears[12] = {2024,2025,2026,2027,2028,2029,2030,2031,2032,2033,2034,2035};

static const FestivalRule kGregorianFestivals[] = {
    {1,1,"元旦"},{2,14,"情人节"},{3,8,"妇女节"},{5,1,"劳动节"},
    {6,1,"儿童节"},{9,10,"教师节"},{10,1,"国庆"},{12,25,"圣诞"},
};

static const FestivalRule kLunarFestivals[] = {
    {1,1,"春节"},{1,15,"元宵"},{5,5,"端午"},{7,7,"七夕"},
    {8,15,"中秋"},{9,9,"重阳"},{12,8,"腊八"},
};

static int days_from_civil(int year, unsigned month, unsigned day) {
    year -= month <= 2;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = (unsigned)(year - era * 400);
    const unsigned doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int)doe - 719468;
}

static const LunarYearInfo* find_lunar_year(int year) {
    for (const auto &item : kLunarYears) if (item.year == year) return &item;
    return nullptr;
}

static bool is_leap_year(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

static int leap_month(uint32_t data) { return (int)(data & kLunarLeapMonthMask); }
static int leap_month_days(uint32_t data) {
    if (leap_month(data) == 0) return 0;
    return (data & kLunarLeapMonthDaysMask) ? kLunarLargeMonthDays : kLunarSmallMonthDays;
}
static int lunar_month_days(uint32_t data, int month) {
    return (data & (kLunarMonthDaysBaseMask >> month)) ? kLunarLargeMonthDays : kLunarSmallMonthDays;
}
static int lunar_year_days(uint32_t data) {
    int days = kLunarYearBaseDays;
    for (int mask = kLunarYearDaysFirstMask; mask > kLunarYearDaysLastMask; mask >>= 1)
        if (data & mask) ++days;
    return days + leap_month_days(data);
}

int cal_days_in_month(int year, int month) {
    if (month < 1 || month > 12) return 30;
    if (month == 2) return is_leap_year(year) ? 29 : 28;
    static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return days[month - 1];
}

int cal_first_weekday(int year, int month) {
    int days = days_from_civil(year, (unsigned)month, 1);
    int w = (days + 4) % 7;
    return w < 0 ? w + 7 : w;
}

static bool lunar_from_date(int year, int month, int day, CalDayInfo *info) {
    int offset = days_from_civil(year, (unsigned)month, (unsigned)day)
               - days_from_civil(kLunarBaseYear, kLunarBaseMonth, kLunarBaseDay);
    if (offset < 0) return false;

    int lunar_year = kLunarBaseYear;
    const LunarYearInfo *yi = find_lunar_year(lunar_year);
    while (yi) {
        int days = lunar_year_days(yi->data);
        if (offset < days) break;
        offset -= days;
        ++lunar_year;
        yi = find_lunar_year(lunar_year);
    }
    if (!yi) return false;

    int lunar_month = 1;
    bool is_leap = false;
    int leap = leap_month(yi->data);
    for (;;) {
        int days = is_leap ? leap_month_days(yi->data) : lunar_month_days(yi->data, lunar_month);
        if (offset < days) break;
        offset -= days;
        if (leap == lunar_month && !is_leap) is_leap = true;
        else { is_leap = false; ++lunar_month; }
        if (lunar_month > 12) return false;
    }

    info->lunar_year = lunar_year;
    info->lunar_month = lunar_month;
    info->lunar_day = offset + 1;
    info->lunar_leap = is_leap;
    return true;
}

static const char* gregorian_festival(int m, int d) {
    for (auto &f : kGregorianFestivals) if (f.month == m && f.day == d) return f.name;
    return nullptr;
}
static const char* lunar_festival(int lm, int ld) {
    for (auto &f : kLunarFestivals) if (f.month == lm && f.day == ld) return f.name;
    return nullptr;
}

static const char* solar_term(int year, int month, int day) {
    for (int i = 0; i < 12; i++) {
        if (kSolarTermYears[i] == year) {
            int first = (month - 1) * 2;
            if (kSolarTermDays[i][first] == day) return kSolarTermNames[first];
            if (kSolarTermDays[i][first + 1] == day) return kSolarTermNames[first + 1];
            break;
        }
    }
    return nullptr;
}

const char* cal_lunar_day_text(const CalDayInfo &info) {
    return (info.lunar_day >= 1 && info.lunar_day <= 30) ? kLunarDayNames[info.lunar_day] : "--";
}
const char* cal_lunar_month_text(const CalDayInfo &info) {
    return (info.lunar_month >= 1 && info.lunar_month <= 12) ? kLunarMonthNames[info.lunar_month] : "--";
}
const char* cal_solar_term(const CalDayInfo &info) {
    return solar_term(info.year, info.month, info.day);
}

bool cal_day_info(const struct tm &local, CalDayInfo *info) {
    if (!info) return false;
    memset(info, 0, sizeof(*info));
    info->year = local.tm_year + 1900;
    info->month = local.tm_mon + 1;
    info->day = local.tm_mday;

    if (info->year < 2024 || info->year > 2035) {
        info->subtext[0] = '-'; info->subtext[1] = '-';
        return false;
    }

    bool lunar_ok = lunar_from_date(info->year, info->month, info->day, info);

    const char *text = gregorian_festival(info->month, info->day);
    if (!text) text = solar_term(info->year, info->month, info->day);
    if (!text && lunar_ok && !info->lunar_leap) text = lunar_festival(info->lunar_month, info->lunar_day);

    if (!text && lunar_ok) {
        if (info->lunar_day == 1 && info->lunar_month >= 1 && info->lunar_month <= 12) {
            snprintf(info->subtext, kCalSubtextSize, "%s%s", info->lunar_leap ? "闰" : "", kLunarMonthNames[info->lunar_month]);
            return true;
        }
        if (info->lunar_day >= 1 && info->lunar_day <= 30) text = kLunarDayNames[info->lunar_day];
    }

    if (text) snprintf(info->subtext, kCalSubtextSize, "%s", text);
    else { info->subtext[0] = '-'; info->subtext[1] = '-'; }
    return lunar_ok;
}