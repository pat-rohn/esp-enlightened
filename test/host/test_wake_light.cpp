#include <ArduinoJson.h>
#include <unity.h>

#include "Arduino.h"
#include "domain/configuration_codec.h"
#include "domain/wake_light.h"

using configuration::Time;
using configuration::WakeLightSettings;
using configuration::WakeSwitch;
using wake_light::Status;

namespace
{
  long at(int hours, int minutes, int seconds = 0)
  {
    return hours * 3600L + minutes * 60L + seconds;
  }

  // 06:45 orange, 07:30 green with a 15 min fade, 19:30 red with a 15 min fade.
  WakeLightSettings morningAndEvening()
  {
    WakeLightSettings settings;
    settings.Leds = 2;
    settings.Red = configuration::Light(20, 0, 0);
    settings.Orange = configuration::Light(60, 20, 0);
    settings.Green = configuration::Light(0, 40, 0);
    settings.Schedule = {WakeSwitch(Time(19, 30), configuration::WakeRed, 15),
                         WakeSwitch(Time(6, 45), configuration::WakeOrange, 0),
                         WakeSwitch(Time(7, 30), configuration::WakeGreen, 15)};
    return settings;
  }
}

void test_wake_light_with_no_leds_is_disabled()
{
  WakeLightSettings settings = morningAndEvening();
  settings.Leds = 0;
  TEST_ASSERT_TRUE(wake_light::evaluate(settings, at(12, 0)).State == Status::Disabled);
}

void test_wake_light_without_a_clock_shows_red()
{
  const auto out = wake_light::evaluate(morningAndEvening(), -1);
  TEST_ASSERT_TRUE(out.State == Status::NoClock);
  TEST_ASSERT_EQUAL_UINT8(20, out.Color.Red);
  TEST_ASSERT_EQUAL_UINT8(0, out.Color.Green);
}

void test_wake_light_follows_the_schedule_across_midnight()
{
  const WakeLightSettings settings = morningAndEvening();
  // Before the day's first entry, yesterday's last one holds.
  TEST_ASSERT_TRUE(wake_light::evaluate(settings, at(2, 0)).State == Status::Red);
  TEST_ASSERT_TRUE(wake_light::evaluate(settings, at(23, 59)).State == Status::Red);
  // No fade into orange: it switches at 06:45 sharp.
  TEST_ASSERT_TRUE(wake_light::evaluate(settings, at(6, 44, 59)).State == Status::Red);
  TEST_ASSERT_FALSE(wake_light::evaluate(settings, at(6, 44, 59)).Fading);
  TEST_ASSERT_TRUE(wake_light::evaluate(settings, at(6, 45)).State == Status::Orange);
  TEST_ASSERT_TRUE(wake_light::evaluate(settings, at(12, 0)).State == Status::Green);
}

void test_wake_light_fade_ends_at_the_switch_time()
{
  const WakeLightSettings settings = morningAndEvening();
  const auto before = wake_light::evaluate(settings, at(7, 14, 59));
  TEST_ASSERT_FALSE(before.Fading);
  TEST_ASSERT_EQUAL_UINT8(60, before.Color.Red);

  const auto half = wake_light::evaluate(settings, at(7, 22, 30));
  TEST_ASSERT_TRUE(half.Fading);
  TEST_ASSERT_TRUE(half.State == Status::Orange);
  TEST_ASSERT_EQUAL_UINT8(30, half.Color.Red);
  TEST_ASSERT_EQUAL_UINT8(30, half.Color.Green);

  const auto done = wake_light::evaluate(settings, at(7, 30));
  TEST_ASSERT_FALSE(done.Fading);
  TEST_ASSERT_TRUE(done.State == Status::Green);
  TEST_ASSERT_EQUAL_UINT8(0, done.Color.Red);
  TEST_ASSERT_EQUAL_UINT8(40, done.Color.Green);
}

// Orange at 06:45 and green at 06:50 with a 15 minute fade: the fade cannot
// start before orange does.
void test_wake_light_fade_is_cut_to_the_previous_switch()
{
  WakeLightSettings settings = morningAndEvening();
  settings.Schedule[2].At = Time(6, 50);
  const auto start = wake_light::evaluate(settings, at(6, 45));
  TEST_ASSERT_TRUE(start.Fading);
  TEST_ASSERT_EQUAL_UINT8(60, start.Color.Red);
  TEST_ASSERT_EQUAL_UINT8(30, wake_light::evaluate(settings, at(6, 47, 30)).Color.Red);
}

void test_wake_light_with_one_entry_holds_all_day()
{
  WakeLightSettings settings = morningAndEvening();
  settings.Schedule = {WakeSwitch(Time(8, 0), configuration::WakeGreen, 30)};
  TEST_ASSERT_TRUE(wake_light::evaluate(settings, at(3, 0)).State == Status::Green);
  TEST_ASSERT_EQUAL_UINT8(40, wake_light::evaluate(settings, at(7, 45)).Color.Green);
}

void test_wake_light_with_an_empty_schedule_is_dark()
{
  WakeLightSettings settings = morningAndEvening();
  settings.Schedule.clear();
  const auto out = wake_light::evaluate(settings, at(12, 0));
  TEST_ASSERT_TRUE(out.State == Status::Off);
  TEST_ASSERT_TRUE(out.Color == wake_light::Rgb{});
}

void test_wake_light_settings_survive_a_serialize_parse_round_trip()
{
  configuration::Configuration original;
  original.WakeLight = morningAndEvening();
  const String json = configuration::serializeConfig(&original);
  const auto parsed = configuration::deserializeConfig(
      json.c_str(), configuration::Configuration(), configuration::ParseMode::Strict);
  TEST_ASSERT_TRUE(parsed.first);
  const WakeLightSettings &wake = parsed.second.WakeLight;
  TEST_ASSERT_EQUAL_INT(2, wake.Leds);
  TEST_ASSERT_EQUAL_INT(60, wake.Orange.Red);
  TEST_ASSERT_EQUAL_INT(3, static_cast<int>(wake.Schedule.size()));
  TEST_ASSERT_EQUAL_INT(19, wake.Schedule[0].At.Hours);
  TEST_ASSERT_EQUAL_INT(configuration::WakeRed, wake.Schedule[0].State);
  TEST_ASSERT_EQUAL_INT(15, wake.Schedule[0].FadeMinutes);
}

void test_wake_light_write_replaces_the_schedule_and_keeps_the_colours()
{
  configuration::Configuration stored;
  stored.WakeLight = morningAndEvening();
  const auto parsed = configuration::deserializeConfig(
      R"({"WakeLight":{"Schedule":[{"At":"7:00","State":"green"}]}})", stored,
      configuration::ParseMode::Strict);
  TEST_ASSERT_TRUE(parsed.first);
  TEST_ASSERT_EQUAL_INT(1, static_cast<int>(parsed.second.WakeLight.Schedule.size()));
  TEST_ASSERT_EQUAL_INT(0, parsed.second.WakeLight.Schedule[0].FadeMinutes);
  TEST_ASSERT_EQUAL_INT(60, parsed.second.WakeLight.Orange.Red);
  TEST_ASSERT_EQUAL_INT(2, parsed.second.WakeLight.Leds);
}

void test_strict_mode_refuses_a_bad_wake_light_schedule()
{
  const configuration::Configuration stored;
  const char *bad[] = {
      R"({"WakeLight":{"Schedule":[{"At":"25:00","State":"green"}]}})",
      R"({"WakeLight":{"Schedule":[{"At":"07:00","State":"blue"}]}})",
      R"({"WakeLight":{"Schedule":[{"At":"07:00","State":"red","FadeMinutes":121}]}})",
      R"({"WakeLight":{"Schedule":[{"At":"07:00","State":"red"},{"At":"7:00","State":"green"}]}})",
      R"({"WakeLight":{"Leds":-1}})",
      R"({"WakeLight":{"Schedule":"07:00"}})",
  };
  for (const char *document : bad)
  {
    String error;
    const auto parsed = configuration::deserializeConfig(
        document, stored, configuration::ParseMode::Strict, &error);
    TEST_ASSERT_FALSE_MESSAGE(parsed.first, document);
    TEST_ASSERT_FALSE_MESSAGE(error.isEmpty(), document);
  }
}

void test_lenient_mode_skips_a_bad_wake_light_entry()
{
  const auto parsed = configuration::deserializeConfig(
      R"({"WakeLight":{"Schedule":[{"At":"07:00","State":"blue"},{"At":"19:00","State":"red"}]}})",
      configuration::Configuration(), configuration::ParseMode::Lenient);
  TEST_ASSERT_TRUE(parsed.first);
  TEST_ASSERT_EQUAL_INT(1, static_cast<int>(parsed.second.WakeLight.Schedule.size()));
  TEST_ASSERT_EQUAL_INT(19, parsed.second.WakeLight.Schedule[0].At.Hours);
}

void test_wake_light_changes_apply_live()
{
  const configuration::Configuration current;
  configuration::Configuration next = current;
  next.WakeLight = morningAndEvening();
  TEST_ASSERT_FALSE(configuration::requiresRestart(current, next));
}
