#pragma once
#include <stdint.h>
#include <time.h>

namespace market {
// NYSE core equity sessions, https://www.nyse.com/trade/hours-calendars
// Extend the exceptions when NYSE publishes the next calendar.
constexpr bool holiday(int date) {
  return date == 20260101 || date == 20260119 || date == 20260216 ||
         date == 20260403 || date == 20260525 || date == 20260619 ||
         date == 20260703 || date == 20260907 || date == 20261126 ||
         date == 20261225 || date == 20270101 || date == 20270118 ||
         date == 20270215 || date == 20270326 || date == 20270531 ||
         date == 20270618 || date == 20270705 || date == 20270906 ||
         date == 20271125 || date == 20271224 || date == 20280117 ||
         date == 20280221 || date == 20280414 || date == 20280529 ||
         date == 20280619 || date == 20280704 || date == 20280904 ||
         date == 20281123 || date == 20281225;
}
constexpr bool earlyClose(int date) {
  return date == 20261127 || date == 20261224 || date == 20271126 ||
         date == 20280703 || date == 20281124;
}
// Trading hours never cross UTC midnight. On weekdays the previous Sunday
// determines whether New York observes daylight time.
constexpr bool daylight(int month, int day, int weekday) {
  return (month > 3 && month < 11) || (month == 3 && day - weekday >= 8) ||
         (month == 11 && day - weekday < 1);
}
constexpr bool open(int date, int weekday, int easternMinute) {
  return weekday > 0 && weekday < 6 && !holiday(date) &&
         easternMinute >= 570 && easternMinute < (earlyClose(date) ? 780 : 960);
}
constexpr int interval(int date, int weekday, int utcMinute) {
  return open(date, weekday, utcMinute -
      (daylight(date / 100 % 100, date % 100, weekday) ? 240 : 300)) ? 15 : 60;
}
inline int pollSeconds(time_t now) {
  tm utc{};
  gmtime_r(&now, &utc);
  return interval((utc.tm_year + 1900) * 10000 + (utc.tm_mon + 1) * 100 +
                  utc.tm_mday, utc.tm_wday, utc.tm_hour * 60 + utc.tm_min);
}
static_assert(interval(20260306, 5, 869) == 60, "before winter open");
static_assert(interval(20260306, 5, 870) == 15, "winter open");
static_assert(interval(20260309, 1, 810) == 15, "spring DST");
static_assert(interval(20260706, 1, 1199) == 15, "before summer close");
static_assert(interval(20260706, 1, 1200) == 60, "summer close");
static_assert(interval(20261102, 1, 810) == 60, "autumn DST");
static_assert(interval(20261219, 6, 930) == 60, "Saturday");
static_assert(interval(20261225, 5, 930) == 60, "Christmas");
static_assert(interval(20261127, 5, 1079) == 15, "before early close");
static_assert(interval(20261127, 5, 1080) == 60, "early close");
} // namespace market
