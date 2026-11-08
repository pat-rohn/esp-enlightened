#include <unity.h>

#include "Arduino.h"

// Only the class: its .cpp is the WiFi glue.
#include "../../../lib/uplink/src/host_lookup.h"

namespace
{
  int lookups = 0;
  bool lookupWorks = true;
  uint32_t answer = 1234;

  bool fakeResolver(const char *, uint32_t &ip)
  {
    ++lookups;
    if (!lookupWorks)
    {
      return false;
    }
    ip = answer;
    return true;
  }

  uplink::HostLookup freshLookup()
  {
    lookups = 0;
    lookupWorks = true;
    answer = 1234;
    return uplink::HostLookup(fakeResolver, 1000, 8000);
  }
}

void test_a_resolved_host_is_looked_up_once()
{
  auto lookup = freshLookup();
  uint32_t ip = 0;
  TEST_ASSERT_TRUE(lookup.resolve("server", 0, ip));
  TEST_ASSERT_TRUE(lookup.resolve("server", 5000, ip));
  TEST_ASSERT_EQUAL_UINT32(1234, ip);
  TEST_ASSERT_EQUAL_INT(1, lookups);
}

void test_a_failed_lookup_waits_for_its_backoff()
{
  auto lookup = freshLookup();
  lookupWorks = false;
  uint32_t ip = 0;
  TEST_ASSERT_FALSE(lookup.resolve("server", 0, ip));
  TEST_ASSERT_FALSE(lookup.resolve("server", 999, ip));
  TEST_ASSERT_EQUAL_INT(1, lookups);

  lookupWorks = true;
  TEST_ASSERT_FALSE(lookup.resolve("server", 999, ip));
  TEST_ASSERT_TRUE(lookup.resolve("server", 1000, ip));
  TEST_ASSERT_EQUAL_INT(2, lookups);
}

void test_a_failed_connection_looks_the_host_up_again()
{
  auto lookup = freshLookup();
  uint32_t ip = 0;
  TEST_ASSERT_TRUE(lookup.resolve("server", 0, ip));
  lookup.forget();
  answer = 5678;
  TEST_ASSERT_TRUE(lookup.resolve("server", 1, ip));
  TEST_ASSERT_EQUAL_UINT32(5678, ip);
  TEST_ASSERT_EQUAL_INT(2, lookups);
}

void test_another_host_is_not_held_back_by_an_earlier_failure()
{
  auto lookup = freshLookup();
  lookupWorks = false;
  uint32_t ip = 0;
  TEST_ASSERT_FALSE(lookup.resolve("old", 0, ip));
  lookupWorks = true;
  TEST_ASSERT_TRUE(lookup.resolve("new", 1, ip));
}
