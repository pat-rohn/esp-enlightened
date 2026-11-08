#include <unity.h>

#include "Arduino.h"

#include "../../../lib/lamp/src/button_inputs.cpp"

namespace
{
  const int kPin = 4;

  void startWith(int level)
  {
    hostPinLevels.clear();
    hostPinLevels[kPin] = level;
    hostMillis = 1000;
    button_inputs::button1.pin = kPin;
    button_inputs::button2.pin = -1;
    button_inputs::start();
  }

  void sampleAt(unsigned long now)
  {
    hostMillis = now;
    button_inputs::update();
  }

  void releaseAndArm()
  {
    hostPinLevels[kPin] = HIGH;
    sampleAt(hostMillis + 1);
  }
}

void test_a_held_button_counts_once_after_it_is_stable()
{
  startWith(HIGH);
  button_inputs::update();
  hostPinLevels[kPin] = LOW;
  sampleAt(1000);
  sampleAt(1000 + button_inputs::stableTime - 1);
  TEST_ASSERT_FALSE(button_inputs::button1.pressed);
  sampleAt(1000 + button_inputs::stableTime);
  TEST_ASSERT_TRUE(button_inputs::button1.pressed);
}

void test_a_short_spike_is_not_a_press()
{
  startWith(HIGH);
  button_inputs::update();
  hostPinLevels[kPin] = LOW;
  sampleAt(1000);
  hostPinLevels[kPin] = HIGH;
  sampleAt(1010);
  hostPinLevels[kPin] = LOW;
  sampleAt(1020);
  sampleAt(1020 + button_inputs::stableTime - 1);
  TEST_ASSERT_FALSE(button_inputs::button1.pressed);
}

// The phantom press on every restart: a pin not settled yet read as a press.
void test_a_pin_low_at_boot_is_not_a_press()
{
  startWith(LOW);
  sampleAt(1000);
  sampleAt(5000);
  TEST_ASSERT_FALSE(button_inputs::button1.pressed);

  releaseAndArm();
  hostPinLevels[kPin] = LOW;
  sampleAt(6000);
  sampleAt(6000 + button_inputs::stableTime);
  TEST_ASSERT_TRUE(button_inputs::button1.pressed);
}

void test_a_button_must_be_released_before_the_next_press()
{
  startWith(HIGH);
  button_inputs::update();
  hostPinLevels[kPin] = LOW;
  sampleAt(1000);
  sampleAt(1000 + button_inputs::stableTime);
  TEST_ASSERT_TRUE(button_inputs::button1.pressed);
  button_inputs::button1.pressed = false;

  sampleAt(9000);
  TEST_ASSERT_FALSE(button_inputs::button1.pressed);

  releaseAndArm();
  hostPinLevels[kPin] = LOW;
  sampleAt(10000);
  sampleAt(10000 + button_inputs::stableTime);
  TEST_ASSERT_TRUE(button_inputs::button1.pressed);
}

void test_a_button_without_a_pin_is_ignored()
{
  startWith(HIGH);
  button_inputs::button1.pin = -1;
  hostPinLevels[-1] = LOW;
  sampleAt(1000);
  sampleAt(9000);
  TEST_ASSERT_FALSE(button_inputs::button1.pressed);
}
