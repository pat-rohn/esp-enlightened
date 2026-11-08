#include <unity.h>

#include "domain/alarm_trigger.h"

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
