#include <unity.h>

#include <atomic>
#include <map>
#include <string>
#include <thread>

#include "Arduino.h"
#include "LittleFS.h"
#include "configman.h"
#include "readings.h"

#include "../../../lib/core/src/readings.cpp"

namespace
{
  // Longer than any small-string buffer, so a reassignment reallocates.
  const char kIdA[] = "sensor-node-with-a-long-name-aaaaaaaaaaaaaaaaaaaaaaaaaaaa";
  const char kIdB[] = "sensor-node-with-a-long-name-bbbbbbbbbbbbbbbbbbbbbbbbbbbb";

  std::map<String, sensor::SensorData> readingsNamed(const char *name)
  {
    sensor::SensorData reading;
    reading.name = name;
    reading.isValid = true;
    std::map<String, sensor::SensorData> values;
    values[String("first")] = reading;
    values[String("second")] = reading;
    return values;
  }
}

void test_cached_values_are_copied_and_aged()
{
  hostMillis = 1000;
  sensor::cacheValues(readingsNamed(kIdA));
  auto copy = sensor::copyCachedValues();

  sensor::cacheValues(readingsNamed(kIdB));
  hostMillis = 4000;

  TEST_ASSERT_EQUAL_STRING(kIdA, copy[String("first")].name.c_str());
  TEST_ASSERT_EQUAL_STRING(kIdB, sensor::copyCachedValues()[String("first")].name.c_str());
  TEST_ASSERT_EQUAL_INT32(3, sensor::getCachedValuesAgeSeconds());
}

// The two tasks of an ESP32: the web handlers against loop(). A torn read shows
// up here as a wrong value or a crash, and under ThreadSanitizer as a race
// (see the note in CODE_REVIEW_WORKBOOK.md, P1).
void test_web_task_reads_while_loop_replaces_config_and_readings()
{
  hostFsFaults = HostFsFaults();
  configman::Configuration start;
  start.SensorID = kIdA;
  configman::setConfig(start);
  sensor::cacheValues(readingsNamed(kIdA));

  std::atomic<bool> webDone{false};
  std::atomic<int> wrongConfig{0};
  std::atomic<int> wrongReadings{0};
  std::atomic<int> refused{0};

  std::thread webTask([&]()
                      {
    const std::string bodyA = std::string("{\"SensorID\":\"") + kIdA + "\"}";
    const std::string bodyB = std::string("{\"SensorID\":\"") + kIdB + "\"}";
    for (int i = 0; i < 400; ++i)
    {
      if (!configman::stageConfig((i % 2 == 0 ? bodyB : bodyA).c_str()))
      {
        ++refused;
      }
      {
        configman::ReadLock lock;
        const String &id = configman::getConfig().SensorID;
        if (!(id == kIdA) && !(id == kIdB))
        {
          ++wrongConfig;
        }
      }
      for (const auto &entry : sensor::copyCachedValues())
      {
        if (!(entry.second.name == kIdA) && !(entry.second.name == kIdB))
        {
          ++wrongReadings;
        }
      }
      sensor::getCachedValuesAgeSeconds();
    }
    webDone = true; });

  bool useA = false;
  while (!webDone)
  {
    configman::applyStagedConfig();
    sensor::cacheValues(readingsNamed(useA ? kIdA : kIdB));
    useA = !useA;
  }
  webTask.join();
  configman::applyStagedConfig();

  TEST_ASSERT_EQUAL_INT(0, refused.load());
  TEST_ASSERT_EQUAL_INT(0, wrongConfig.load());
  TEST_ASSERT_EQUAL_INT(0, wrongReadings.load());
  TEST_ASSERT_EQUAL_STRING(kIdA, configman::getConfig().SensorID.c_str());
}
