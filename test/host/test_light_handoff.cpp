#include <ArduinoJson.h>
#include <unity.h>

#include <atomic>
#include <string>
#include <thread>

#include "Arduino.h"

#include "../../../lib/lamp/src/domain/light_handoff.cpp"

namespace
{
  const int kModeOn = 0;
  const int kModeMax = 5;

  LightValues published()
  {
    LightValues values;
    values.red = 10;
    values.green = 20;
    values.blue = 30;
    values.brightness = 40.0;
    values.mode = kModeOn;
    values.owner = "sunrise";
    return values;
  }

  JsonDocument parsed(const String &answer)
  {
    JsonDocument doc;
    deserializeJson(doc, answer.c_str());
    return doc;
  }
}

void test_a_light_request_answers_the_complete_requested_state()
{
  LightHandoff handoff(kModeOn, kModeMax, "manual");
  handoff.publish(published());
  String answer;
  TEST_ASSERT_TRUE(handoff.request(R"({"Brightness":57})", answer));

  JsonDocument doc = parsed(answer);
  TEST_ASSERT_EQUAL_INT(10, doc["Red"].as<int>());
  TEST_ASSERT_EQUAL_INT(20, doc["Green"].as<int>());
  TEST_ASSERT_EQUAL_INT(30, doc["Blue"].as<int>());
  TEST_ASSERT_EQUAL_INT(57, doc["Brightness"].as<int>());
  TEST_ASSERT_EQUAL_INT(kModeOn, doc["Mode"].as<int>());
  TEST_ASSERT_EQUAL_STRING("manual", doc["Owner"].as<const char *>());
  TEST_ASSERT_EQUAL_STRING("Success", doc["Message"].as<const char *>());
}

void test_partial_light_requests_merge_before_loop_applies_them()
{
  LightHandoff handoff(kModeOn, kModeMax, "manual");
  handoff.publish(published());
  String answer;
  TEST_ASSERT_TRUE(handoff.request(R"({"Brightness":57})", answer));
  TEST_ASSERT_TRUE(handoff.request(R"({"Red":99})", answer));

  LightValues taken;
  TEST_ASSERT_TRUE(handoff.take(taken));
  TEST_ASSERT_EQUAL_INT(99, taken.red);
  TEST_ASSERT_EQUAL_INT(57, brightnessPercent(taken.brightness));
  TEST_ASSERT_FALSE(handoff.take(taken));
}

void test_a_refused_light_request_changes_nothing_and_says_why()
{
  LightHandoff handoff(kModeOn, kModeMax, "manual");
  handoff.publish(published());
  const char *const refused[] = {R"({"Mode":6})",     R"({"Mode":-1})",        R"({"Red":256})",
                                 R"({"Blue":-1})",    R"({"Brightness":101})", R"({"Red":"abc"})",
                                 R"({"Brightness":"x"})", R"(not json)",       R"([1])"};
  for (const char *body : refused)
  {
    String answer;
    TEST_ASSERT_FALSE_MESSAGE(handoff.request(body, answer), body);
    JsonDocument doc = parsed(answer);
    TEST_ASSERT_EQUAL_INT_MESSAGE(10, doc["Red"].as<int>(), body);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("sunrise", doc["Owner"].as<const char *>(), body);
    TEST_ASSERT_TRUE_MESSAGE(std::string(doc["Message"].as<const char *>()).rfind("Error", 0) == 0, body);
  }
  LightValues taken;
  TEST_ASSERT_FALSE(handoff.take(taken));
}

void test_a_message_with_quotes_stays_valid_json()
{
  LightHandoff handoff(kModeOn, kModeMax, "manual");
  String answer;
  TEST_ASSERT_TRUE(handoff.request(R"({"Message":"a \"quoted\" word"})", answer));
  TEST_ASSERT_EQUAL_STRING("Success - a \"quoted\" word", parsed(answer)["Message"].as<const char *>());
}

void test_a_read_shows_a_waiting_request_and_not_the_old_state()
{
  LightHandoff handoff(kModeOn, kModeMax, "manual");
  handoff.publish(published());
  String answer;
  TEST_ASSERT_TRUE(handoff.request(R"({"Red":99})", answer));
  TEST_ASSERT_EQUAL_INT(99, handoff.current().red);

  // loop() publishes the strip on every pass; it has not applied the request.
  handoff.publish(published());
  TEST_ASSERT_EQUAL_INT(99, handoff.current().red);

  LightValues taken;
  TEST_ASSERT_TRUE(handoff.take(taken));
  TEST_ASSERT_EQUAL_INT(99, handoff.current().red);
  TEST_ASSERT_EQUAL_STRING("manual", handoff.current().owner);
}

void test_brightness_rounds_so_a_requested_value_reads_back_the_same()
{
  for (int percent = 0; percent <= 100; ++percent)
  {
    const double factor = percent / 100.0;
    TEST_ASSERT_EQUAL_INT(percent, brightnessPercent(factor * 100.0));
  }
}

void test_web_task_requests_light_while_loop_applies_and_publishes()
{
  LightHandoff handoff(kModeOn, kModeMax, "manual");
  handoff.publish(published());
  std::atomic<bool> webDone{false};
  std::atomic<int> refused{0};
  std::atomic<int> wrongRed{0};

  std::thread webTask([&]()
                      {
    for (int i = 0; i < 2000; ++i)
    {
      String answer;
      if (!handoff.request(i % 2 == 0 ? R"({"Red":1})" : R"({"Red":2})", answer))
      {
        ++refused;
      }
      const int red = handoff.current().red;
      if (red != 1 && red != 2 && red != 10)
      {
        ++wrongRed;
      }
    }
    webDone = true; });

  LightValues strip = published();
  while (!webDone)
  {
    LightValues taken;
    if (handoff.take(taken))
    {
      strip = taken;
    }
    handoff.publish(strip);
  }
  webTask.join();

  TEST_ASSERT_EQUAL_INT(0, refused.load());
  TEST_ASSERT_EQUAL_INT(0, wrongRed.load());
}
