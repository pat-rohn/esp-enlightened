#include <unity.h>
#include "domain/reset_log.h"

void test_reset_log_numbers_boots_and_keeps_the_reason()
{
  reset_log::History history;
  TEST_ASSERT_TRUE(history.valid());
  TEST_ASSERT_EQUAL_UINT32(1, history.record(reset_log::PowerOn).boot);
  TEST_ASSERT_EQUAL_UINT32(2, history.record(reset_log::Brownout).boot);
  TEST_ASSERT_EQUAL_UINT8(2, history.count);
  TEST_ASSERT_EQUAL_UINT8(reset_log::Brownout, history.entries[1].reason);
}

void test_reset_log_drops_the_oldest_when_full()
{
  reset_log::History history;
  for (int i = 0; i < reset_log::History::kCapacity + 3; i++)
  {
    history.record(reset_log::Software);
  }
  TEST_ASSERT_EQUAL_UINT8(reset_log::History::kCapacity, history.count);
  TEST_ASSERT_EQUAL_UINT32(4, history.entries[0].boot);
  TEST_ASSERT_EQUAL_UINT32(reset_log::History::kCapacity + 3,
                           history.entries[reset_log::History::kCapacity - 1].boot);
}

void test_reset_log_reports_oldest_unreported_first()
{
  reset_log::History history;
  history.record(reset_log::PowerOn);
  history.record(reset_log::Brownout);
  TEST_ASSERT_EQUAL_UINT32(1, history.nextUnreported()->boot);
  history.markReported(1);
  TEST_ASSERT_EQUAL_UINT32(2, history.nextUnreported()->boot);
  history.markReported(2);
  TEST_ASSERT_NULL(history.nextUnreported());
}

void test_reset_log_rejects_a_foreign_blob()
{
  reset_log::History history;
  history.version = 99;
  TEST_ASSERT_FALSE(history.valid());
  history.clear();
  history.count = reset_log::History::kCapacity + 1;
  TEST_ASSERT_FALSE(history.valid());
}

void test_reset_log_supply_problems_warn_and_crashes_are_errors()
{
  TEST_ASSERT_EQUAL_INT(reset_log::Warning, reset_log::severity(reset_log::Brownout));
  TEST_ASSERT_EQUAL_INT(reset_log::Warning, reset_log::severity(reset_log::PowerGlitch));
  TEST_ASSERT_EQUAL_INT(reset_log::Error, reset_log::severity(reset_log::Panic));
  TEST_ASSERT_EQUAL_INT(reset_log::Error, reset_log::severity(reset_log::TaskWatchdog));
  TEST_ASSERT_EQUAL_INT(reset_log::Info, reset_log::severity(reset_log::PowerOn));
  TEST_ASSERT_EQUAL_INT(reset_log::Info, reset_log::severity(reset_log::Software));
  TEST_ASSERT_EQUAL_STRING("unknown", reset_log::reasonName(200));
}

void test_reset_log_text_says_when_it_is_reported_late()
{
  reset_log::Entry entry{};
  entry.boot = 12;
  entry.reason = reset_log::Brownout;
  TEST_ASSERT_EQUAL_STRING("Reset #12: brownout", reset_log::describe(entry, 12).c_str());
  TEST_ASSERT_EQUAL_STRING("Reset #12: brownout (reported 1 boot later)",
                           reset_log::describe(entry, 13).c_str());
  TEST_ASSERT_EQUAL_STRING("Reset #12: brownout (reported 3 boots later)",
                           reset_log::describe(entry, 15).c_str());
}
