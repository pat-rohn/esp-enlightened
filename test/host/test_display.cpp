#include <initializer_list>
#include <unity.h>

#include "../../../lib/display/src/display_policy.cpp"
#include "../../../lib/display/src/touch_decode.cpp"

// --- AR1021 reports -----------------------------------------------------------

void test_touch_report_decodes_pen_and_12_bit_coordinates()
{
  // X = 0x0ABC, Y = 0x0123, pen down.
  const uint8_t bytes[] = {0x81, 0x3C, 0x15, 0x23, 0x02};
  touch::RawTouch raw{};
  TEST_ASSERT_TRUE(touch::decodeReport(bytes, sizeof(bytes), raw));
  TEST_ASSERT_TRUE(raw.penDown);
  TEST_ASSERT_EQUAL_UINT16(0x0ABC, raw.x);
  TEST_ASSERT_EQUAL_UINT16(0x0123, raw.y);
}

void test_touch_report_with_pen_up_is_still_a_report()
{
  const uint8_t bytes[] = {0x80, 0x00, 0x10, 0x00, 0x10};
  touch::RawTouch raw{};
  TEST_ASSERT_TRUE(touch::decodeReport(bytes, sizeof(bytes), raw));
  TEST_ASSERT_FALSE(raw.penDown);
}

// Polled without IRQ: whatever comes back when nothing is pending must not
// become a touch.
void test_touch_filler_bytes_are_not_a_report()
{
  const uint8_t allOnes[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  const uint8_t allZeros[] = {0x00, 0x00, 0x00, 0x00, 0x00};
  const uint8_t badHighByte[] = {0x81, 0x00, 0x20, 0x00, 0x00};
  touch::RawTouch raw{};
  TEST_ASSERT_FALSE(touch::decodeReport(allOnes, 5, raw));
  TEST_ASSERT_FALSE(touch::decodeReport(allZeros, 5, raw));
  TEST_ASSERT_FALSE(touch::decodeReport(badHighByte, 5, raw));
  TEST_ASSERT_FALSE(touch::decodeReport(allOnes, 4, raw));
  TEST_ASSERT_FALSE(touch::decodeReport(nullptr, 5, raw));
}

void test_touch_maps_corners_in_portrait_and_landscape()
{
  const touch::Calibration calibration = {100, 4000, 100, 4000, false, false};
  const touch::RawTouch topLeft{true, 100, 100};
  const touch::RawTouch bottomRight{true, 4000, 4000};

  touch::Point p = touch::mapToScreen(topLeft, calibration, 0);
  TEST_ASSERT_EQUAL_INT(0, p.x);
  TEST_ASSERT_EQUAL_INT(0, p.y);
  p = touch::mapToScreen(bottomRight, calibration, 0);
  TEST_ASSERT_EQUAL_INT(239, p.x);
  TEST_ASSERT_EQUAL_INT(319, p.y);

  // Landscape: 320 wide, 240 high, and every point stays on the screen.
  for (int rotation = 1; rotation <= 3; rotation += 2)
  {
    for (const touch::RawTouch &raw : {topLeft, bottomRight})
    {
      p = touch::mapToScreen(raw, calibration, rotation);
      TEST_ASSERT_TRUE(p.x >= 0 && p.x < 320);
      TEST_ASSERT_TRUE(p.y >= 0 && p.y < 240);
    }
  }
}

void test_touch_outside_the_calibrated_range_is_clamped()
{
  const touch::Calibration calibration = {500, 3500, 500, 3500, false, true};
  const touch::Point p = touch::mapToScreen(touch::RawTouch{true, 10, 4095}, calibration, 0);
  TEST_ASSERT_EQUAL_INT(0, p.x);
  // invertY: the largest raw Y is the top of the screen.
  TEST_ASSERT_EQUAL_INT(0, p.y);
}

void test_touch_backoff_doubles_up_to_ten_seconds()
{
  TEST_ASSERT_EQUAL_UINT32(1000, touch::nextBackoffMs(0));
  TEST_ASSERT_EQUAL_UINT32(2000, touch::nextBackoffMs(1000));
  TEST_ASSERT_EQUAL_UINT32(4000, touch::nextBackoffMs(2000));
  TEST_ASSERT_EQUAL_UINT32(8000, touch::nextBackoffMs(4000));
  TEST_ASSERT_EQUAL_UINT32(10000, touch::nextBackoffMs(8000));
  TEST_ASSERT_EQUAL_UINT32(10000, touch::nextBackoffMs(10000));
}

// --- Brightness and colours ------------------------------------------------

namespace
{
  display_policy::BrightnessInput dayAt(int hours, int minutes)
  {
    display_policy::BrightnessInput input{};
    input.dayBrightness = 80;
    input.nightBrightness = 5;
    input.timeKnown = true;
    input.nowMinutes = display_policy::minutesOfDay(hours, minutes);
    input.nightFrom = display_policy::minutesOfDay(22, 0);
    input.nightTo = display_policy::minutesOfDay(7, 0);
    input.sunriseProgress = -1.0;
    input.woken = false;
    return input;
  }
}

void test_night_window_wraps_midnight()
{
  const int from = display_policy::minutesOfDay(22, 0);
  const int to = display_policy::minutesOfDay(7, 0);
  TEST_ASSERT_TRUE(display_policy::isNight(display_policy::minutesOfDay(23, 30), from, to));
  TEST_ASSERT_TRUE(display_policy::isNight(display_policy::minutesOfDay(3, 0), from, to));
  TEST_ASSERT_FALSE(display_policy::isNight(display_policy::minutesOfDay(7, 0), from, to));
  TEST_ASSERT_FALSE(display_policy::isNight(display_policy::minutesOfDay(12, 0), from, to));
  TEST_ASSERT_TRUE(display_policy::isNight(display_policy::minutesOfDay(13, 0), 12 * 60, 14 * 60));
  TEST_ASSERT_FALSE(display_policy::isNight(0, 600, 600));
}

void test_brightness_follows_day_and_night()
{
  TEST_ASSERT_EQUAL_INT(80, display_policy::brightness(dayAt(12, 0)));
  TEST_ASSERT_EQUAL_INT(5, display_policy::brightness(dayAt(23, 0)));
}

// Before NTP there is no night: a screen that goes dark because the clock
// reads 00:00 is worse than one that is too bright.
void test_brightness_without_a_clock_is_day_brightness()
{
  display_policy::BrightnessInput input = dayAt(1, 0);
  input.timeKnown = false;
  TEST_ASSERT_EQUAL_INT(80, display_policy::brightness(input));
}

void test_a_tap_wakes_a_dark_night_screen()
{
  display_policy::BrightnessInput input = dayAt(2, 0);
  input.nightBrightness = 0;
  TEST_ASSERT_EQUAL_INT(0, display_policy::brightness(input));
  input.woken = true;
  TEST_ASSERT_EQUAL_INT(display_policy::kWakeBrightness, display_policy::brightness(input));
}

void test_sunrise_ramps_from_the_night_level_to_full()
{
  display_policy::BrightnessInput input = dayAt(6, 30);
  input.sunriseProgress = 0.0;
  TEST_ASSERT_EQUAL_INT(5, display_policy::brightness(input));
  input.sunriseProgress = 0.5;
  TEST_ASSERT_EQUAL_INT(53, display_policy::brightness(input));
  input.sunriseProgress = 1.0;
  TEST_ASSERT_EQUAL_INT(100, display_policy::brightness(input));
  input.sunriseProgress = 3.0;
  TEST_ASSERT_EQUAL_INT(100, display_policy::brightness(input));
}

void test_sunrise_colour_goes_from_black_through_orange_to_warm_white()
{
  const display_policy::Rgb start = display_policy::sunriseColor(0.0);
  const display_policy::Rgb middle = display_policy::sunriseColor(0.5);
  const display_policy::Rgb end = display_policy::sunriseColor(1.0);
  TEST_ASSERT_EQUAL_UINT8(0, start.r);
  TEST_ASSERT_EQUAL_UINT8(0, start.g);
  TEST_ASSERT_EQUAL_UINT8(255, middle.r);
  TEST_ASSERT_EQUAL_UINT8(90, middle.g);
  TEST_ASSERT_EQUAL_UINT8(0, middle.b);
  TEST_ASSERT_EQUAL_UINT8(230, end.g);
  TEST_ASSERT_EQUAL_UINT8(180, end.b);
}

void test_rgb565_packs_the_channels()
{
  TEST_ASSERT_EQUAL_HEX16(0xF800, display_policy::toRgb565({255, 0, 0}));
  TEST_ASSERT_EQUAL_HEX16(0x07E0, display_policy::toRgb565({0, 255, 0}));
  TEST_ASSERT_EQUAL_HEX16(0x001F, display_policy::toRgb565({0, 0, 255}));
}

void test_next_alarm_is_today_tomorrow_or_next_week()
{
  bool active[7] = {true, false, false, false, false, false, false};
  const int minutes[7] = {390, 390, 390, 390, 390, 390, 390}; // 06:30

  // Monday 05:00: today.
  display_policy::NextAlarm next = display_policy::nextAlarm(active, minutes, 0, 300);
  TEST_ASSERT_TRUE(next.exists);
  TEST_ASSERT_EQUAL_INT(0, next.daysAhead);
  // Monday 06:30 exactly: the sunrise starts now, so still today.
  next = display_policy::nextAlarm(active, minutes, 0, 390);
  TEST_ASSERT_EQUAL_INT(0, next.daysAhead);
  // Monday 07:00: next Monday.
  next = display_policy::nextAlarm(active, minutes, 0, 420);
  TEST_ASSERT_EQUAL_INT(7, next.daysAhead);
  // Sunday 22:00: tomorrow.
  next = display_policy::nextAlarm(active, minutes, 6, 1320);
  TEST_ASSERT_EQUAL_INT(1, next.daysAhead);
  TEST_ASSERT_EQUAL_INT(0, next.weekday);

  active[0] = false;
  TEST_ASSERT_FALSE(display_policy::nextAlarm(active, minutes, 0, 0).exists);
}

void test_wifi_quality_is_linear_between_minus_100_and_minus_50_dbm()
{
  TEST_ASSERT_EQUAL_INT(0, display_policy::wifiQuality(-100));
  TEST_ASSERT_EQUAL_INT(0, display_policy::wifiQuality(-110));
  TEST_ASSERT_EQUAL_INT(50, display_policy::wifiQuality(-75));
  TEST_ASSERT_EQUAL_INT(78, display_policy::wifiQuality(-61));
  TEST_ASSERT_EQUAL_INT(100, display_policy::wifiQuality(-50));
  TEST_ASSERT_EQUAL_INT(100, display_policy::wifiQuality(-30));
  // The ESP32 reports 0 dBm without a link.
  TEST_ASSERT_EQUAL_INT(0, display_policy::wifiQuality(0));
}

void test_wifi_bars_go_from_none_to_four()
{
  TEST_ASSERT_EQUAL_INT(0, display_policy::wifiBars(0));
  TEST_ASSERT_EQUAL_INT(1, display_policy::wifiBars(10));
  TEST_ASSERT_EQUAL_INT(2, display_policy::wifiBars(25));
  TEST_ASSERT_EQUAL_INT(3, display_policy::wifiBars(50));
  TEST_ASSERT_EQUAL_INT(4, display_policy::wifiBars(75));
  TEST_ASSERT_EQUAL_INT(4, display_policy::wifiBars(100));
}

void test_uptime_splits_into_days_hours_minutes_seconds()
{
  const display_policy::Uptime up = display_policy::uptime(3 * 86400 + 4 * 3600 + 5 * 60 + 6);
  TEST_ASSERT_EQUAL_INT(3, up.days);
  TEST_ASSERT_EQUAL_INT(4, up.hours);
  TEST_ASSERT_EQUAL_INT(5, up.minutes);
  TEST_ASSERT_EQUAL_INT(6, up.seconds);
  TEST_ASSERT_EQUAL_INT(0, display_policy::uptime(59).minutes);
}
