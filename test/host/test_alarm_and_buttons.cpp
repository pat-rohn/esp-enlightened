#include <ArduinoJson.h>
#include <cstring>
#include <unity.h>

#include "domain/alarm_trigger.h"
#include "domain/light_command.h"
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

void test_a_light_command_reads_every_field()
{
  LightCommand command;
  TEST_ASSERT_TRUE(parseLightCommand(R"({"state":"ON","brightness":40,"color":{"r":1,"g":2,"b":3}})", command));
  TEST_ASSERT_TRUE(command.hasState);
  TEST_ASSERT_TRUE(command.on);
  TEST_ASSERT_EQUAL_INT(40, command.brightness);
  TEST_ASSERT_EQUAL_INT(1, command.red);
  TEST_ASSERT_EQUAL_INT(2, command.green);
  TEST_ASSERT_EQUAL_INT(3, command.blue);
}

// A command with no colour used to replay the cached {0,0,0}: a black lamp.
void test_a_partial_light_command_leaves_the_rest_alone()
{
  LightCommand command;
  TEST_ASSERT_TRUE(parseLightCommand(R"({"brightness":40})", command));
  TEST_ASSERT_FALSE(command.hasState);
  TEST_ASSERT_FALSE(command.hasColor);
  TEST_ASSERT_TRUE(parseLightCommand(R"({"state":"OFF"})", command));
  TEST_ASSERT_TRUE(command.hasState);
  TEST_ASSERT_FALSE(command.on);
  TEST_ASSERT_FALSE(command.hasBrightness);
}

void test_light_command_numbers_are_clamped()
{
  LightCommand command;
  TEST_ASSERT_TRUE(parseLightCommand(R"({"brightness":255,"color":{"r":300,"g":-5,"b":10}})", command));
  TEST_ASSERT_EQUAL_INT(100, command.brightness);
  TEST_ASSERT_EQUAL_INT(255, command.red);
  TEST_ASSERT_EQUAL_INT(0, command.green);
  TEST_ASSERT_EQUAL_INT(10, command.blue);
  TEST_ASSERT_TRUE(parseLightCommand(R"({"brightness":-1})", command));
  TEST_ASSERT_EQUAL_INT(0, command.brightness);
}

void test_a_bad_light_command_is_ignored()
{
  LightCommand command;
  TEST_ASSERT_FALSE(parseLightCommand("toggle", command));
  TEST_ASSERT_FALSE(parseLightCommand("[1]", command));
  TEST_ASSERT_FALSE(parseLightCommand("{}", command));
  TEST_ASSERT_FALSE(parseLightCommand(R"({"state":"MAYBE"})", command));
  TEST_ASSERT_FALSE(parseLightCommand(R"({"brightness":"high"})", command));
}
