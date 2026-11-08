#include <unity.h>

#include "domain/alarm_trigger.h"
#include "domain/button_levels.h"

void test_an_alarm_fires_once_in_its_minute()
{
  AlarmTrigger trigger;
  TEST_ASSERT_TRUE(trigger.shouldFire(0, 6, 45, true));
  // The button stopped it, or it was shorter than a minute.
  TEST_ASSERT_FALSE(trigger.shouldFire(0, 6, 45, true));
  TEST_ASSERT_FALSE(trigger.shouldFire(0, 6, 45, true));
}

// Only one day active: same weekday, same time, one week on.
void test_an_alarm_fires_again_the_next_week()
{
  AlarmTrigger trigger;
  TEST_ASSERT_TRUE(trigger.shouldFire(0, 6, 45, true));
  TEST_ASSERT_FALSE(trigger.shouldFire(0, 6, 46, false));
  TEST_ASSERT_TRUE(trigger.shouldFire(0, 6, 45, true));
}

void test_an_alarm_does_not_fire_when_not_due()
{
  AlarmTrigger trigger;
  TEST_ASSERT_FALSE(trigger.shouldFire(0, 6, 44, false));
  TEST_ASSERT_TRUE(trigger.shouldFire(0, 6, 45, true));
}

void test_button_steps_up_through_the_levels()
{
  TEST_ASSERT_TRUE(nextLightLevel(light_level::off, true, false) == light_level::low);
  TEST_ASSERT_TRUE(nextLightLevel(light_level::low, false, false) == light_level::medium);
  TEST_ASSERT_TRUE(nextLightLevel(light_level::medium, false, false) == light_level::high);
  TEST_ASSERT_TRUE(nextLightLevel(light_level::high, false, false) == light_level::off);
}

void test_button_after_a_pause_turns_a_lit_strip_off()
{
  TEST_ASSERT_TRUE(nextLightLevel(light_level::low, false, true) == light_level::off);
  TEST_ASSERT_TRUE(nextLightLevel(light_level::high, false, true) == light_level::off);
}

void test_button_turns_on_from_off_whatever_the_pause()
{
  TEST_ASSERT_TRUE(nextLightLevel(light_level::off, false, true) == light_level::low);
  // Something else turned the strip off while the level said high.
  TEST_ASSERT_TRUE(nextLightLevel(light_level::high, true, true) == light_level::low);
}
