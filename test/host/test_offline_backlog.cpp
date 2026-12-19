#include <ArduinoJson.h>
#include <unity.h>

#include "../../../lib/uplink/src/offline_backlog.cpp"

// Readings kept while the server is out of reach and sent later to
// POST /timeseries/save (protocol vectors: upload-data).

namespace
{
  constexpr uint32_t kNight = 1797717600; // 2026-12-19 22:00:00 UTC
}

void test_backlog_iso_utc_matches_firmware_timestamps()
{
  TEST_ASSERT_EQUAL_STRING("2026-12-19T22:00:00.000Z", timeseries::isoUtc(kNight).c_str());
}

void test_backlog_keeps_one_reading_per_sensor_and_minute()
{
  timeseries::COfflineBacklog backlog;
  TEST_ASSERT_TRUE(backlog.add("kitchenTemperature", 21.5, kNight));
  TEST_ASSERT_TRUE(backlog.add("kitchenHumidity", 40, kNight));
  TEST_ASSERT_FALSE(backlog.add("kitchenTemperature", 21.6, kNight + 30));
  TEST_ASSERT_TRUE(backlog.add("kitchenTemperature", 21.7, kNight + 60));
  // The clock stepped back (NTP correction): still stored.
  TEST_ASSERT_TRUE(backlog.add("kitchenTemperature", 21.8, kNight + 10));
  TEST_ASSERT_EQUAL_UINT32(4, backlog.size());
}

void test_backlog_upload_body_groups_by_tag_oldest_first()
{
  timeseries::COfflineBacklog backlog;
  backlog.add("kitchenTemperature", 21.5, kNight);
  backlog.add("kitchenCO2", 786, kNight);
  backlog.add("kitchenTemperature", 21.25, kNight + 60);
  backlog.add("kitchenCO2", 790, kNight + 60);

  TEST_ASSERT_EQUAL_STRING(
      "[{\"Tag\":\"kitchenTemperature\",\"Timestamps\":[\"2026-12-19T22:00:00.000Z\",\"2026-12-19T22:01:00.000Z\"],"
      "\"Values\":[\"21.5000\",\"21.2500\"]},"
      "{\"Tag\":\"kitchenCO2\",\"Timestamps\":[\"2026-12-19T22:00:00.000Z\"],\"Values\":[\"786.0000\"]}]",
      backlog.uploadBody(3).c_str());

  backlog.drop(3);
  TEST_ASSERT_EQUAL_UINT32(1, backlog.size());
  TEST_ASSERT_EQUAL_STRING(
      "[{\"Tag\":\"kitchenCO2\",\"Timestamps\":[\"2026-12-19T22:01:00.000Z\"],\"Values\":[\"790.0000\"]}]",
      backlog.uploadBody(60).c_str());
  backlog.drop(60);
  TEST_ASSERT_TRUE(backlog.empty());
}

void test_backlog_drops_the_oldest_when_full()
{
  timeseries::COfflineBacklog backlog;
  const size_t capacity = timeseries::COfflineBacklog::kCapacity;
  for (size_t i = 0; i < capacity + 5; i++)
  {
    backlog.add("t", static_cast<double>(i), kNight + static_cast<uint32_t>(i) * 60);
  }
  TEST_ASSERT_EQUAL_UINT32(capacity, backlog.size());
  TEST_ASSERT_EQUAL_UINT32(5, backlog.dropped());
  JsonDocument doc;
  const String body = backlog.uploadBody(1);
  TEST_ASSERT_FALSE(deserializeJson(doc, body.c_str()));
  TEST_ASSERT_EQUAL_STRING(timeseries::isoUtc(kNight + 5 * 60).c_str(), doc[0]["Timestamps"][0]);
  TEST_ASSERT_EQUAL_STRING("5.0000", doc[0]["Values"][0]);
}

void test_backlog_limits_the_number_of_tags()
{
  timeseries::COfflineBacklog backlog;
  for (size_t i = 0; i < timeseries::COfflineBacklog::kMaxTags; i++)
  {
    TEST_ASSERT_TRUE(backlog.add(String(std::to_string(i).c_str()), 1, kNight));
  }
  TEST_ASSERT_FALSE(backlog.add("one-too-many", 1, kNight));
}
