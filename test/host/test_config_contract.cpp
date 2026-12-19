#include <ArduinoJson.h>
#include <fstream>
#include <sstream>
#include <string>
#include <unity.h>

void test_config_rejects_invalid_json();
void test_legacy_config_uses_documented_defaults();
void test_partial_light_config_defaults_each_omitted_channel();
void test_missing_sunrise_day_uses_alarm_weekday_default();
void test_null_secrets_are_treated_as_absent();
void test_non_string_secrets_are_treated_as_absent();
void test_absent_keys_keep_every_stored_value();
void test_arming_the_alarm_keeps_every_day_schedule();
void test_toggling_one_day_keeps_its_time_and_the_other_days();
void test_a_single_light_channel_leaves_the_others_alone();
void test_absent_secret_keeps_the_stored_value();
void test_an_explicit_empty_secret_clears_it();
void test_redacted_output_omits_secrets_so_a_round_trip_keeps_them();
void test_ingest_token_is_a_secret_like_the_api_token();
void test_ingest_token_change_needs_a_restart();
void test_no_ingest_token_sends_no_authorization();
void test_ingest_token_is_sent_as_bearer();
void test_strict_mode_refuses_a_wrong_typed_field();
void test_lenient_mode_keeps_the_stored_value_for_a_wrong_typed_field();
void test_a_body_that_is_not_an_object_is_refused();
void test_alarm_and_preset_changes_apply_live();
void test_hardware_and_network_changes_need_a_restart();
void test_an_unchanged_config_needs_no_restart();
void test_deadline_reached_before_rollover();
void test_wifi_quality_is_linear_between_minus_100_and_minus_50_dbm();
void test_wifi_bars_go_from_none_to_four();
void test_uptime_splits_into_days_hours_minutes_seconds();
void test_deadline_reached_after_millis_rollover();
void test_backoff_is_ready_before_any_failure();
void test_backoff_doubles_up_to_the_cap();
void test_backoff_waits_the_delay_after_a_failure();
void test_backoff_success_starts_over();
void test_backoff_survives_millis_rollover();
void test_backoff_cap_below_the_minimum_uses_the_minimum();
void test_reset_log_numbers_boots_and_keeps_the_reason();
void test_reset_log_drops_the_oldest_when_full();
void test_reset_log_reports_oldest_unreported_first();
void test_reset_log_rejects_a_foreign_blob();
void test_reset_log_supply_problems_warn_and_crashes_are_errors();
void test_reset_log_text_says_when_it_is_reported_late();
void test_body_chunk_fitting_the_declared_length_is_kept_whole();
void test_body_split_across_chunks_is_reassembled_completely();
void test_body_longer_than_content_length_is_clamped_to_the_buffer();
void test_body_chunk_starting_past_the_declared_end_is_dropped();
void test_final_body_chunk_overshooting_is_trimmed();
void test_zero_length_body_writes_nothing();
void test_writable_chunk_never_reaches_the_terminating_byte();
void test_alarm_time_is_serialized_zero_padded();
void test_alarm_time_parser_accepts_padded_and_legacy_forms();
void test_alarm_time_parser_refuses_everything_else();
void test_strict_mode_refuses_a_config_with_an_unreadable_alarm_time();
void test_lenient_mode_keeps_the_stored_alarm_time_and_still_loads();
void test_a_valid_alarm_time_survives_a_serialize_parse_round_trip();
void test_display_settings_survive_a_serialize_parse_round_trip();
void test_a_config_without_display_keys_has_no_display();
void test_strict_mode_refuses_out_of_range_display_values();
void test_lenient_mode_keeps_the_stored_display_value_when_out_of_range();
void test_display_pins_need_a_restart_but_brightness_does_not();
void test_touch_report_decodes_pen_and_12_bit_coordinates();
void test_touch_report_with_pen_up_is_still_a_report();
void test_touch_filler_bytes_are_not_a_report();
void test_touch_maps_corners_in_portrait_and_landscape();
void test_touch_outside_the_calibrated_range_is_clamped();
void test_night_window_wraps_midnight();
void test_brightness_follows_day_and_night();
void test_brightness_without_a_clock_is_day_brightness();
void test_a_tap_wakes_a_dark_night_screen();
void test_sunrise_ramps_from_the_night_level_to_full();
void test_sunrise_colour_goes_from_black_through_orange_to_warm_white();
void test_rgb565_packs_the_channels();
void test_next_alarm_is_today_tomorrow_or_next_week();
void test_wake_light_with_no_leds_is_disabled();
void test_wake_light_without_a_clock_shows_red();
void test_wake_light_follows_the_schedule_across_midnight();
void test_wake_light_fade_ends_at_the_switch_time();
void test_wake_light_fade_is_cut_to_the_previous_switch();
void test_wake_light_with_one_entry_holds_all_day();
void test_wake_light_with_an_empty_schedule_is_dark();
void test_wake_light_settings_survive_a_serialize_parse_round_trip();
void test_wake_light_write_replaces_the_schedule_and_keeps_the_colours();
void test_strict_mode_refuses_a_bad_wake_light_schedule();
void test_lenient_mode_skips_a_bad_wake_light_entry();
void test_wake_light_changes_apply_live();
void test_init_device_body();
void test_health_body();
void test_upload_body_sends_values_as_text();
void test_log_body();
void test_small_values_keep_their_digits();
void test_server_url_adds_http_only_to_a_bare_address();
void test_protocol_init_device_vectors();
void test_protocol_health_vectors();
void test_protocol_upload_vectors();
void test_protocol_log_vectors();
void test_series_keeps_readings_in_order();
void test_backlog_iso_utc_matches_firmware_timestamps();
void test_backlog_keeps_one_reading_per_sensor_and_minute();
void test_backlog_upload_body_groups_by_tag_oldest_first();
void test_backlog_drops_the_oldest_when_full();
void test_backlog_limits_the_number_of_tags();
void test_series_skips_readings_without_a_timestamp();
void test_full_series_drops_the_oldest_reading();
void test_saving_replaces_the_stored_config_and_leaves_no_temp_file();
void test_a_write_cut_short_keeps_the_stored_config();
void test_a_failed_rename_keeps_the_stored_config();
void test_a_staged_config_that_cannot_be_saved_stays_staged_and_is_retried();
void test_a_config_that_never_saves_is_applied_until_restart_without_touching_the_file();
void test_an_unreadable_stored_config_is_kept_before_defaults_replace_it();
void test_a_new_device_is_named_with_the_generated_id();
void test_a_stored_sensor_id_wins_over_the_generated_one();
void test_without_a_generated_id_the_default_name_is_enlightened_device();

namespace
{
  std::string readFixture(const char *path)
  {
    std::ifstream file(path);
    std::stringstream contents;
    contents << file.rdbuf();
    return contents.str();
  }

  JsonDocument parseFixture(const char *path)
  {
    JsonDocument document;
    const std::string contents = readFixture(path);
    TEST_ASSERT_FALSE_MESSAGE(contents.empty(), path);
    TEST_ASSERT_TRUE(deserializeJson(document, contents) == DeserializationError::Ok);
    return document;
  }
}

void test_current_config_fixture_has_the_complete_public_contract()
{
  JsonDocument document =
      parseFixture("test/host/fixtures/current-redacted-config.json");
  const char *requiredFields[] = {
      "IsConfigured", "ServerAddress", "SensorID", "WiFiName",
      "HasWiFiPassword", "HasApiToken", "HasIngestToken",
      "DhtPin", "SerialRX", "SerialTX", "AnalogSensorPin0",
      "AnalogSensorPin1", "WindSensorPin", "RainfallSensorPin", "RainMmPerClick", "LEDPin",
      "OneWirePin", "Button1", "Button2", "Button2GetURL", "NumberOfLEDs",
      "FindSensors", "IsOfflineMode", "ShowWebpage", "UseMQTT", "MQTTTopic",
      "MQTTPort", "DeepSleepTime", "BufferedValues", "MeasureInterval",
      "SunriseSettings", "LightLow", "LightMedium", "LightHigh",
      "DisplayType", "DisplaySCK", "DisplayMOSI", "DisplayCS", "DisplayDC",
      "DisplayBacklight", "DisplayRotation", "DisplayMode", "DisplayBrightness",
      "DisplayNightBrightness", "DisplayNightFrom", "DisplayNightTo",
      "DisplaySunrise",
  };

  for (const char *field : requiredFields)
  {
    TEST_ASSERT_FALSE_MESSAGE(document[field].isNull(), field);
  }
  // Redacted output omits the secrets entirely rather than blanking them, so
  // that feeding it back cannot clear what it could not disclose.
  TEST_ASSERT_TRUE(document["WiFiPassword"].isNull());
  TEST_ASSERT_TRUE(document["HasWiFiPassword"].as<bool>());
  TEST_ASSERT_TRUE(document["ApiToken"].isNull());
  TEST_ASSERT_FALSE(document["HasApiToken"].as<bool>());
  TEST_ASSERT_TRUE(document["IngestToken"].isNull());
  TEST_ASSERT_FALSE(document["HasIngestToken"].as<bool>());
}

void test_legacy_minimal_config_fixture_remains_a_valid_document()
{
  JsonDocument document =
      parseFixture("test/host/fixtures/legacy-minimal-config.json");

  TEST_ASSERT_FALSE(document["IsConfigured"].as<bool>());
  TEST_ASSERT_TRUE(document["LightLow"].isNull());
  TEST_ASSERT_TRUE(document["SunriseSettings"].isNull());
}

void test_partial_light_fixture_preserves_the_m6_regression_case()
{
  JsonDocument document =
      parseFixture("test/host/fixtures/partial-light-config.json");

  TEST_ASSERT_EQUAL_INT(99, document["LightLow"]["Red"].as<int>());
  TEST_ASSERT_TRUE(document["LightLow"]["Green"].isNull());
  TEST_ASSERT_TRUE(document["LightMedium"].isNull());
  TEST_ASSERT_TRUE(document["LightHigh"].isNull());
}

void test_config_numbers_are_accepted_up_to_their_limits();
void test_config_numbers_outside_their_limits_are_refused_by_name();
void test_a_number_too_large_for_an_int_is_refused();
void test_light_channels_are_limited_to_a_byte();
void test_a_stored_number_out_of_range_falls_back_instead_of_boot_looping();
void test_an_absent_field_is_not_range_checked();
void test_reading_a_stored_file_returns_it_unchanged();
void test_body_cap_allows_a_full_config_and_refuses_more();
void test_a_resolved_host_is_looked_up_once();
void test_a_failed_lookup_waits_for_its_backoff();
void test_a_failed_connection_looks_the_host_up_again();
void test_another_host_is_not_held_back_by_an_earlier_failure();
void test_a_light_request_answers_the_complete_requested_state();
void test_partial_light_requests_merge_before_loop_applies_them();
void test_a_refused_light_request_changes_nothing_and_says_why();
void test_a_message_with_quotes_stays_valid_json();
void test_a_read_shows_a_waiting_request_and_not_the_old_state();
void test_brightness_rounds_so_a_requested_value_reads_back_the_same();
void test_web_task_requests_light_while_loop_applies_and_publishes();
void test_an_alarm_fires_once_in_its_minute();
void test_an_alarm_fires_again_the_next_week();
void test_an_alarm_does_not_fire_when_not_due();
void test_button_steps_up_through_the_levels();
void test_button_after_a_pause_turns_a_lit_strip_off();
void test_button_turns_on_from_off_whatever_the_pause();
void test_sht30_decodes_a_measurement();
void test_sht30_refuses_a_bad_crc();
void test_wind_peak_comes_from_the_shortest_interval();
void test_rain_is_a_growing_total_in_mm_for_home_assistant();
void test_other_metrics_stay_measurements();
void test_rain_mm_per_click_is_a_positive_factor();
void test_mhz19_warm_up_values_are_not_measurements();
void test_co2_replug_waits_for_the_sensor_to_settle();
void test_co2_restart_does_not_calibrate();
void test_co2_replug_skips_air_that_is_not_fresh();
void test_co2_replug_decides_once();
void test_co2_reference_has_limits();
void test_co2_request_needs_a_ready_sensor();
void test_a_light_command_reads_every_field();
void test_a_partial_light_command_leaves_the_rest_alone();
void test_light_command_numbers_are_clamped();
void test_a_bad_light_command_is_ignored();
void test_a_held_button_counts_once_after_it_is_stable();
void test_a_short_spike_is_not_a_press();
void test_a_pin_low_at_boot_is_not_a_press();
void test_a_button_must_be_released_before_the_next_press();
void test_a_button_without_a_pin_is_ignored();
void test_cached_values_are_copied_and_aged();
void test_web_task_reads_while_loop_replaces_config_and_readings();

void test_router_matches_mqtt_filters();
void test_router_hands_out_queued_messages_in_order_to_the_first_match();
void test_router_drops_messages_beyond_its_limits();
void test_device_block_links_the_page_and_the_mac();
void test_measurement_discovery_expires_stale_readings();
void test_health_discovery_keeps_connectivity_free_of_availability();
void test_publish_all_stops_at_the_first_failure();
void test_lamp_entities_share_one_device_and_have_unique_ids();
void test_every_lamp_topic_is_one_the_device_handles_and_go_iotedge_ignores();
void test_a_device_without_leds_announces_only_device_entities();
void test_the_light_is_announced_with_its_effects_only_with_a_topic();
void test_alarm_state_carries_every_entity_value();
void test_wake_light_state_names_the_next_switch();
void test_alarm_event_payload();
void test_alarm_switch_commands_stage_the_matching_config();
void test_alarm_time_commands_keep_the_other_days();
void test_sunrise_duration_accepts_whole_minutes_in_range();
void test_bad_commands_change_nothing();
void test_a_command_that_changes_nothing_stages_nothing();
void test_buttons_and_device_commands_map_to_actions();
void test_lamp_commands_need_leds_and_display_commands_a_display();
void test_wake_light_commands_stage_leds_and_the_schedule();
void test_schedule_line_refuses_what_the_config_refuses();
void test_schedule_line_round_trips();
void test_next_alarm_finds_the_next_active_day();
void test_iso_utc_format();
void test_light_command_reads_effects();
void test_on_keeps_a_running_effect_and_off_wins();

void test_ha_command_vectors();
void test_ha_alarm_state_vectors();
void test_ha_wakelight_state_vectors();
void test_ha_display_state_vectors();
void test_ha_discovery_vectors();

int main()
{
  UNITY_BEGIN();
  RUN_TEST(test_config_rejects_invalid_json);
  RUN_TEST(test_legacy_config_uses_documented_defaults);
  RUN_TEST(test_partial_light_config_defaults_each_omitted_channel);
  RUN_TEST(test_missing_sunrise_day_uses_alarm_weekday_default);
  RUN_TEST(test_null_secrets_are_treated_as_absent);
  RUN_TEST(test_non_string_secrets_are_treated_as_absent);
  RUN_TEST(test_absent_keys_keep_every_stored_value);
  RUN_TEST(test_arming_the_alarm_keeps_every_day_schedule);
  RUN_TEST(test_toggling_one_day_keeps_its_time_and_the_other_days);
  RUN_TEST(test_a_single_light_channel_leaves_the_others_alone);
  RUN_TEST(test_absent_secret_keeps_the_stored_value);
  RUN_TEST(test_an_explicit_empty_secret_clears_it);
  RUN_TEST(test_redacted_output_omits_secrets_so_a_round_trip_keeps_them);
  RUN_TEST(test_ingest_token_is_a_secret_like_the_api_token);
  RUN_TEST(test_ingest_token_change_needs_a_restart);
  RUN_TEST(test_no_ingest_token_sends_no_authorization);
  RUN_TEST(test_ingest_token_is_sent_as_bearer);
  RUN_TEST(test_strict_mode_refuses_a_wrong_typed_field);
  RUN_TEST(test_lenient_mode_keeps_the_stored_value_for_a_wrong_typed_field);
  RUN_TEST(test_a_body_that_is_not_an_object_is_refused);
  RUN_TEST(test_alarm_and_preset_changes_apply_live);
  RUN_TEST(test_hardware_and_network_changes_need_a_restart);
  RUN_TEST(test_an_unchanged_config_needs_no_restart);
  RUN_TEST(test_deadline_reached_before_rollover);
  RUN_TEST(test_deadline_reached_after_millis_rollover);
  RUN_TEST(test_backoff_is_ready_before_any_failure);
  RUN_TEST(test_backoff_doubles_up_to_the_cap);
  RUN_TEST(test_backoff_waits_the_delay_after_a_failure);
  RUN_TEST(test_backoff_success_starts_over);
  RUN_TEST(test_backoff_survives_millis_rollover);
  RUN_TEST(test_backoff_cap_below_the_minimum_uses_the_minimum);
  RUN_TEST(test_reset_log_numbers_boots_and_keeps_the_reason);
  RUN_TEST(test_reset_log_drops_the_oldest_when_full);
  RUN_TEST(test_reset_log_reports_oldest_unreported_first);
  RUN_TEST(test_reset_log_rejects_a_foreign_blob);
  RUN_TEST(test_reset_log_supply_problems_warn_and_crashes_are_errors);
  RUN_TEST(test_reset_log_text_says_when_it_is_reported_late);
  RUN_TEST(test_body_chunk_fitting_the_declared_length_is_kept_whole);
  RUN_TEST(test_body_split_across_chunks_is_reassembled_completely);
  RUN_TEST(test_body_longer_than_content_length_is_clamped_to_the_buffer);
  RUN_TEST(test_body_chunk_starting_past_the_declared_end_is_dropped);
  RUN_TEST(test_final_body_chunk_overshooting_is_trimmed);
  RUN_TEST(test_zero_length_body_writes_nothing);
  RUN_TEST(test_writable_chunk_never_reaches_the_terminating_byte);
  RUN_TEST(test_alarm_time_is_serialized_zero_padded);
  RUN_TEST(test_alarm_time_parser_accepts_padded_and_legacy_forms);
  RUN_TEST(test_alarm_time_parser_refuses_everything_else);
  RUN_TEST(test_strict_mode_refuses_a_config_with_an_unreadable_alarm_time);
  RUN_TEST(test_lenient_mode_keeps_the_stored_alarm_time_and_still_loads);
  RUN_TEST(test_a_valid_alarm_time_survives_a_serialize_parse_round_trip);
  RUN_TEST(test_display_settings_survive_a_serialize_parse_round_trip);
  RUN_TEST(test_a_config_without_display_keys_has_no_display);
  RUN_TEST(test_strict_mode_refuses_out_of_range_display_values);
  RUN_TEST(test_lenient_mode_keeps_the_stored_display_value_when_out_of_range);
  RUN_TEST(test_display_pins_need_a_restart_but_brightness_does_not);
  RUN_TEST(test_touch_report_decodes_pen_and_12_bit_coordinates);
  RUN_TEST(test_touch_report_with_pen_up_is_still_a_report);
  RUN_TEST(test_touch_filler_bytes_are_not_a_report);
  RUN_TEST(test_touch_maps_corners_in_portrait_and_landscape);
  RUN_TEST(test_touch_outside_the_calibrated_range_is_clamped);
  RUN_TEST(test_night_window_wraps_midnight);
  RUN_TEST(test_brightness_follows_day_and_night);
  RUN_TEST(test_brightness_without_a_clock_is_day_brightness);
  RUN_TEST(test_a_tap_wakes_a_dark_night_screen);
  RUN_TEST(test_sunrise_ramps_from_the_night_level_to_full);
  RUN_TEST(test_sunrise_colour_goes_from_black_through_orange_to_warm_white);
  RUN_TEST(test_rgb565_packs_the_channels);
  RUN_TEST(test_next_alarm_is_today_tomorrow_or_next_week);
  RUN_TEST(test_wake_light_with_no_leds_is_disabled);
  RUN_TEST(test_wake_light_without_a_clock_shows_red);
  RUN_TEST(test_wake_light_follows_the_schedule_across_midnight);
  RUN_TEST(test_wake_light_fade_ends_at_the_switch_time);
  RUN_TEST(test_wake_light_fade_is_cut_to_the_previous_switch);
  RUN_TEST(test_wake_light_with_one_entry_holds_all_day);
  RUN_TEST(test_wake_light_with_an_empty_schedule_is_dark);
  RUN_TEST(test_wake_light_settings_survive_a_serialize_parse_round_trip);
  RUN_TEST(test_wake_light_write_replaces_the_schedule_and_keeps_the_colours);
  RUN_TEST(test_strict_mode_refuses_a_bad_wake_light_schedule);
  RUN_TEST(test_lenient_mode_skips_a_bad_wake_light_entry);
  RUN_TEST(test_wake_light_changes_apply_live);
  RUN_TEST(test_wifi_quality_is_linear_between_minus_100_and_minus_50_dbm);
  RUN_TEST(test_wifi_bars_go_from_none_to_four);
  RUN_TEST(test_uptime_splits_into_days_hours_minutes_seconds);
  RUN_TEST(test_current_config_fixture_has_the_complete_public_contract);
  RUN_TEST(test_legacy_minimal_config_fixture_remains_a_valid_document);
  RUN_TEST(test_partial_light_fixture_preserves_the_m6_regression_case);
  RUN_TEST(test_init_device_body);
  RUN_TEST(test_health_body);
  RUN_TEST(test_upload_body_sends_values_as_text);
  RUN_TEST(test_log_body);
  RUN_TEST(test_small_values_keep_their_digits);
  RUN_TEST(test_server_url_adds_http_only_to_a_bare_address);
  RUN_TEST(test_protocol_init_device_vectors);
  RUN_TEST(test_protocol_health_vectors);
  RUN_TEST(test_protocol_upload_vectors);
  RUN_TEST(test_protocol_log_vectors);
  RUN_TEST(test_series_keeps_readings_in_order);
  RUN_TEST(test_backlog_iso_utc_matches_firmware_timestamps);
  RUN_TEST(test_backlog_keeps_one_reading_per_sensor_and_minute);
  RUN_TEST(test_backlog_upload_body_groups_by_tag_oldest_first);
  RUN_TEST(test_backlog_drops_the_oldest_when_full);
  RUN_TEST(test_backlog_limits_the_number_of_tags);
  RUN_TEST(test_series_skips_readings_without_a_timestamp);
  RUN_TEST(test_full_series_drops_the_oldest_reading);
  RUN_TEST(test_saving_replaces_the_stored_config_and_leaves_no_temp_file);
  RUN_TEST(test_a_write_cut_short_keeps_the_stored_config);
  RUN_TEST(test_a_failed_rename_keeps_the_stored_config);
  RUN_TEST(test_a_staged_config_that_cannot_be_saved_stays_staged_and_is_retried);
  RUN_TEST(test_a_config_that_never_saves_is_applied_until_restart_without_touching_the_file);
  RUN_TEST(test_an_unreadable_stored_config_is_kept_before_defaults_replace_it);
  RUN_TEST(test_a_new_device_is_named_with_the_generated_id);
  RUN_TEST(test_a_stored_sensor_id_wins_over_the_generated_one);
  RUN_TEST(test_without_a_generated_id_the_default_name_is_enlightened_device);
  RUN_TEST(test_config_numbers_are_accepted_up_to_their_limits);
  RUN_TEST(test_config_numbers_outside_their_limits_are_refused_by_name);
  RUN_TEST(test_a_number_too_large_for_an_int_is_refused);
  RUN_TEST(test_light_channels_are_limited_to_a_byte);
  RUN_TEST(test_a_stored_number_out_of_range_falls_back_instead_of_boot_looping);
  RUN_TEST(test_an_absent_field_is_not_range_checked);
  RUN_TEST(test_reading_a_stored_file_returns_it_unchanged);
  RUN_TEST(test_body_cap_allows_a_full_config_and_refuses_more);
  RUN_TEST(test_a_resolved_host_is_looked_up_once);
  RUN_TEST(test_a_failed_lookup_waits_for_its_backoff);
  RUN_TEST(test_a_failed_connection_looks_the_host_up_again);
  RUN_TEST(test_another_host_is_not_held_back_by_an_earlier_failure);
  RUN_TEST(test_a_light_request_answers_the_complete_requested_state);
  RUN_TEST(test_partial_light_requests_merge_before_loop_applies_them);
  RUN_TEST(test_a_refused_light_request_changes_nothing_and_says_why);
  RUN_TEST(test_a_message_with_quotes_stays_valid_json);
  RUN_TEST(test_a_read_shows_a_waiting_request_and_not_the_old_state);
  RUN_TEST(test_brightness_rounds_so_a_requested_value_reads_back_the_same);
  RUN_TEST(test_web_task_requests_light_while_loop_applies_and_publishes);
  RUN_TEST(test_an_alarm_fires_once_in_its_minute);
  RUN_TEST(test_an_alarm_fires_again_the_next_week);
  RUN_TEST(test_an_alarm_does_not_fire_when_not_due);
  RUN_TEST(test_button_steps_up_through_the_levels);
  RUN_TEST(test_button_after_a_pause_turns_a_lit_strip_off);
  RUN_TEST(test_button_turns_on_from_off_whatever_the_pause);
  RUN_TEST(test_sht30_decodes_a_measurement);
  RUN_TEST(test_sht30_refuses_a_bad_crc);
  RUN_TEST(test_wind_peak_comes_from_the_shortest_interval);
  RUN_TEST(test_rain_is_a_growing_total_in_mm_for_home_assistant);
  RUN_TEST(test_other_metrics_stay_measurements);
  RUN_TEST(test_rain_mm_per_click_is_a_positive_factor);
  RUN_TEST(test_mhz19_warm_up_values_are_not_measurements);
  RUN_TEST(test_co2_replug_waits_for_the_sensor_to_settle);
  RUN_TEST(test_co2_restart_does_not_calibrate);
  RUN_TEST(test_co2_replug_skips_air_that_is_not_fresh);
  RUN_TEST(test_co2_replug_decides_once);
  RUN_TEST(test_co2_reference_has_limits);
  RUN_TEST(test_co2_request_needs_a_ready_sensor);
  RUN_TEST(test_a_light_command_reads_every_field);
  RUN_TEST(test_a_partial_light_command_leaves_the_rest_alone);
  RUN_TEST(test_light_command_numbers_are_clamped);
  RUN_TEST(test_a_bad_light_command_is_ignored);
  RUN_TEST(test_a_held_button_counts_once_after_it_is_stable);
  RUN_TEST(test_a_short_spike_is_not_a_press);
  RUN_TEST(test_a_pin_low_at_boot_is_not_a_press);
  RUN_TEST(test_a_button_must_be_released_before_the_next_press);
  RUN_TEST(test_a_button_without_a_pin_is_ignored);
  RUN_TEST(test_cached_values_are_copied_and_aged);
  RUN_TEST(test_web_task_reads_while_loop_replaces_config_and_readings);
  RUN_TEST(test_router_matches_mqtt_filters);
  RUN_TEST(test_router_hands_out_queued_messages_in_order_to_the_first_match);
  RUN_TEST(test_router_drops_messages_beyond_its_limits);
  RUN_TEST(test_device_block_links_the_page_and_the_mac);
  RUN_TEST(test_measurement_discovery_expires_stale_readings);
  RUN_TEST(test_health_discovery_keeps_connectivity_free_of_availability);
  RUN_TEST(test_publish_all_stops_at_the_first_failure);
  RUN_TEST(test_lamp_entities_share_one_device_and_have_unique_ids);
  RUN_TEST(test_every_lamp_topic_is_one_the_device_handles_and_go_iotedge_ignores);
  RUN_TEST(test_a_device_without_leds_announces_only_device_entities);
  RUN_TEST(test_the_light_is_announced_with_its_effects_only_with_a_topic);
  RUN_TEST(test_alarm_state_carries_every_entity_value);
  RUN_TEST(test_wake_light_state_names_the_next_switch);
  RUN_TEST(test_alarm_event_payload);
  RUN_TEST(test_alarm_switch_commands_stage_the_matching_config);
  RUN_TEST(test_alarm_time_commands_keep_the_other_days);
  RUN_TEST(test_sunrise_duration_accepts_whole_minutes_in_range);
  RUN_TEST(test_bad_commands_change_nothing);
  RUN_TEST(test_a_command_that_changes_nothing_stages_nothing);
  RUN_TEST(test_buttons_and_device_commands_map_to_actions);
  RUN_TEST(test_lamp_commands_need_leds_and_display_commands_a_display);
  RUN_TEST(test_wake_light_commands_stage_leds_and_the_schedule);
  RUN_TEST(test_schedule_line_refuses_what_the_config_refuses);
  RUN_TEST(test_schedule_line_round_trips);
  RUN_TEST(test_next_alarm_finds_the_next_active_day);
  RUN_TEST(test_iso_utc_format);
  RUN_TEST(test_light_command_reads_effects);
  RUN_TEST(test_on_keeps_a_running_effect_and_off_wins);
  RUN_TEST(test_ha_command_vectors);
  RUN_TEST(test_ha_alarm_state_vectors);
  RUN_TEST(test_ha_wakelight_state_vectors);
  RUN_TEST(test_ha_display_state_vectors);
  RUN_TEST(test_ha_discovery_vectors);
  return UNITY_END();
}
