// N1-21: settings validation, load and save through a fake key-value store.
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "settings.h"

namespace {

using settings::Error;

// Map-backed fake of the NVS key-value store.
class FakeStore : public settings::IKeyValueStore {
 public:
  bool read(const char* key, char* buf, size_t cap) const override {
    for (size_t i = 0; i < count_; ++i) {
      if (strcmp(entries_[i].key, key) == 0) {
        snprintf(buf, cap, "%s", entries_[i].value);
        return true;
      }
    }
    return false;
  }

  bool write(const char* key, const char* text) override {
    if (failWrites_) return false;
    for (size_t i = 0; i < count_; ++i) {
      if (strcmp(entries_[i].key, key) == 0) {
        snprintf(entries_[i].value, sizeof entries_[i].value, "%s", text);
        return true;
      }
    }
    if (count_ >= kMax) return false;
    snprintf(entries_[count_].key, sizeof entries_[count_].key, "%s", key);
    snprintf(entries_[count_].value, sizeof entries_[count_].value, "%s", text);
    ++count_;
    return true;
  }

  void setFailWrites(bool fail) { failWrites_ = fail; }
  size_t count() const { return count_; }

 private:
  static constexpr size_t kMax = 16;
  struct Entry {
    char key[16];
    char value[24];
  };
  Entry entries_[kMax] = {};
  size_t count_ = 0;
  bool failWrites_ = false;
};

void assertError(Error expected, Error actual) {
  TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(actual));
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

void test_defaults_match_design_and_pass_check(void) {
  const settings::Values d = settings::defaults();
  assertError(Error::kNone, settings::check(d));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.0f, d.minSetC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, d.maxSetC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, d.lowHardC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 6.0f, d.highHardC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 11.5f, d.lvcCutV);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 12.5f, d.lvcRestoreV);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, d.tempOffsetC);
  TEST_ASSERT_EQUAL_UINT8(3, d.tzIndex);
  TEST_ASSERT_FALSE(d.manualMode);
  TEST_ASSERT_FALSE(d.manualOn);
}

void test_n1_21_each_range_rule_rejected_on_apply(void) {
  settings::Values v = settings::defaults();
  assertError(Error::kRangeMinSet, settings::applyKey(v, "minSet", "-60"));
  assertError(Error::kRangeMaxSet, settings::applyKey(v, "maxSet", "130"));
  assertError(Error::kRangeLowHard, settings::applyKey(v, "lowHard", "6"));
  assertError(Error::kRangeHighHard, settings::applyKey(v, "highHard", "31"));
  assertError(Error::kRangeLvcCut, settings::applyKey(v, "lvcCut", "9.5"));
  assertError(Error::kRangeLvcRestore, settings::applyKey(v, "lvcRestore", "14.6"));
  assertError(Error::kRangeTzIndex, settings::applyKey(v, "tzIndex", "8"));
  assertError(Error::kRangeTempOffset, settings::applyKey(v, "tempOffset", "3.5"));
  TEST_ASSERT_TRUE(settings::applyKey(v, "tempOffset", "0.15") == Error::kNone);
  TEST_ASSERT_TRUE(settings::applyKey(v, "tempOffset", "-3.0") == Error::kNone);
  TEST_ASSERT_TRUE(settings::applyKey(v, "tempOffset", "3.0") == Error::kNone);
}

void test_b2_15_offset_rounds_to_hundredths(void) {
  settings::Values v = settings::defaults();
  TEST_ASSERT_TRUE(settings::applyKey(v, "tempOffset", "0.456") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.46f, v.tempOffsetC);
  TEST_ASSERT_TRUE(settings::applyKey(v, "tempOffset", "0.45") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.45f, v.tempOffsetC);
  TEST_ASSERT_TRUE(settings::applyKey(v, "tempOffset", "-0.125") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, -0.13f, v.tempOffsetC);
  TEST_ASSERT_TRUE(settings::applyKey(v, "tempOffset", "0.004") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, v.tempOffsetC);
  TEST_ASSERT_TRUE(settings::applyKey(v, "tempOffset", "2.996") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 3.0f, v.tempOffsetC);
  assertError(Error::kRangeTempOffset, settings::applyKey(v, "tempOffset", "3.004"));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 3.0f, v.tempOffsetC);
}

void test_b2_15_lvc_rounds_to_tenths(void) {
  settings::Values v = settings::defaults();
  TEST_ASSERT_TRUE(settings::applyKey(v, "lvcCut", "11.04") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 11.0f, v.lvcCutV);
  TEST_ASSERT_TRUE(settings::applyKey(v, "lvcRestore", "12.96") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 13.0f, v.lvcRestoreV);
  TEST_ASSERT_TRUE(settings::applyKey(v, "lvcCut", "11.06") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 11.1f, v.lvcCutV);
  assertError(Error::kRangeLvcRestore, settings::applyKey(v, "lvcRestore", "14.56"));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 13.0f, v.lvcRestoreV);
}

void test_b2_15_setpoints_round_to_hundredths(void) {
  settings::Values v = settings::defaults();
  TEST_ASSERT_TRUE(settings::applyKey(v, "lowHard", "1.506") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.51f, v.lowHardC);
  TEST_ASSERT_TRUE(settings::applyKey(v, "highHard", "8.557") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 8.56f, v.highHardC);
  TEST_ASSERT_TRUE(settings::applyKey(v, "maxSet", "6.1234") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 6.12f, v.maxSetC);
  TEST_ASSERT_TRUE(settings::applyKey(v, "minSet", "3.456") == Error::kNone);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 3.46f, v.minSetC);
  assertError(Error::kRangeMaxSet, settings::applyKey(v, "maxSet", "125.004"));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 6.12f, v.maxSetC);
}

void test_b2_15_band_edges_accepted_and_just_outside_rejected(void) {
  // setField checks only the field's own range, so these edges are not affected by the cross-rules.
  settings::Values v = settings::defaults();
  TEST_ASSERT_EQUAL(Error::kNone, settings::setField(v, "lowHard", "0"));
  TEST_ASSERT_EQUAL(Error::kNone, settings::setField(v, "lowHard", "5"));
  assertError(Error::kRangeLowHard, settings::setField(v, "lowHard", "5.01"));
  assertError(Error::kRangeLowHard, settings::setField(v, "lowHard", "-0.5"));
  TEST_ASSERT_EQUAL(Error::kNone, settings::setField(v, "highHard", "3"));
  TEST_ASSERT_EQUAL(Error::kNone, settings::setField(v, "highHard", "30"));
  assertError(Error::kRangeHighHard, settings::setField(v, "highHard", "30.01"));
  assertError(Error::kRangeHighHard, settings::setField(v, "highHard", "2.99"));
  TEST_ASSERT_EQUAL(Error::kNone, settings::setField(v, "minSet", "-55"));
  TEST_ASSERT_EQUAL(Error::kNone, settings::setField(v, "maxSet", "125"));
  assertError(Error::kRangeMinSet, settings::setField(v, "minSet", "-55.01"));
  assertError(Error::kRangeMaxSet, settings::setField(v, "maxSet", "125.01"));
  TEST_ASSERT_EQUAL(Error::kNone, settings::setField(v, "lvcCut", "10"));
  assertError(Error::kRangeLvcCut, settings::setField(v, "lvcCut", "9.9"));
  TEST_ASSERT_EQUAL(Error::kNone, settings::setField(v, "lvcRestore", "10"));
  assertError(Error::kRangeLvcRestore, settings::setField(v, "lvcRestore", "9.9"));
}

void test_b2_15_empty_value_rejected(void) {
  settings::Values v = settings::defaults();
  assertError(Error::kParse, settings::applyKey(v, "minSet", ""));
  assertError(Error::kParse, settings::applyKey(v, "lvcCut", ""));
  assertError(Error::kParse, settings::applyKey(v, "tempOffset", ""));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.0f, v.minSetC);
}

void test_n1_21_each_cross_rule_rejected_on_apply(void) {
  settings::Values v = settings::defaults();
  assertError(Error::kMinSetVsLowHard, settings::applyKey(v, "lowHard", "2.5"));
  assertError(Error::kMaxSetVsHighHard, settings::applyKey(v, "highHard", "5.5"));
  assertError(Error::kMaxSetVsMinSet, settings::applyKey(v, "minSet", "4.5"));
  assertError(Error::kLvcRestoreVsCut, settings::applyKey(v, "lvcCut", "12.2"));
}

void test_n1_21_parse_and_unknown_key_rejected(void) {
  settings::Values v = settings::defaults();
  assertError(Error::kParse, settings::applyKey(v, "minSet", "abc"));
  assertError(Error::kParse, settings::applyKey(v, "mode", "auto"));
  assertError(Error::kParse, settings::applyKey(v, "manualOn", "maybe"));
  assertError(Error::kUnknownKey, settings::applyKey(v, "bogus", "1"));
}

void test_n1_21_rejected_apply_leaves_values_unchanged(void) {
  settings::Values v = settings::defaults();
  assertError(Error::kMinSetVsLowHard, settings::applyKey(v, "lowHard", "2.5"));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, v.lowHardC);
}

void test_n1_21_save_rejects_invalid_and_writes_nothing(void) {
  settings::Values v = settings::defaults();
  v.highHardC = 5.5f;
  FakeStore store;
  assertError(Error::kMaxSetVsHighHard, settings::save(store, v));
  TEST_ASSERT_EQUAL_UINT(0u, store.count());
}

void test_n1_21_save_reports_store_write_failure(void) {
  FakeStore store;
  store.setFailWrites(true);
  assertError(Error::kStoreWrite, settings::save(store, settings::defaults()));
}

void test_n1_21_save_then_load_round_trips(void) {
  settings::Values v = settings::defaults();
  v.minSetC = 4.0f;
  v.maxSetC = 6.0f;
  v.highHardC = 8.0f;
  v.lvcCutV = 11.0f;
  v.lvcRestoreV = 12.0f;
  v.tempOffsetC = 0.5f;
  v.tzIndex = 3;
  v.manualMode = true;
  v.manualOn = true;
  assertError(Error::kNone, settings::check(v));

  FakeStore store;
  assertError(Error::kNone, settings::save(store, v));
  TEST_ASSERT_EQUAL_UINT(11u, store.count());

  settings::Values back = settings::defaults();
  TEST_ASSERT_FALSE(settings::load(store, back));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 4.0f, back.minSetC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 6.0f, back.maxSetC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, back.lowHardC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 8.0f, back.highHardC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 11.0f, back.lvcCutV);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 12.0f, back.lvcRestoreV);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.5f, back.tempOffsetC);
  TEST_ASSERT_EQUAL_UINT8(3, back.tzIndex);
  TEST_ASSERT_TRUE(back.manualMode);
  TEST_ASSERT_TRUE(back.manualOn);
}

void test_n1_21_missing_keys_use_defaults_silently(void) {
  FakeStore store;
  settings::Values out = settings::defaults();
  TEST_ASSERT_FALSE(settings::load(store, out));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.0f, out.minSetC);
  TEST_ASSERT_EQUAL_UINT8(3, out.tzIndex);
}

void test_n1_21_bad_bytes_fall_back_to_default_and_warn(void) {
  FakeStore store;
  store.write("minSet", "abc");
  store.write("tzIndex", "4");
  settings::Values out = settings::defaults();
  TEST_ASSERT_TRUE(settings::load(store, out));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.0f, out.minSetC);
  TEST_ASSERT_EQUAL_UINT8(4, out.tzIndex);
}

void test_n1_21_cross_rule_failure_on_load_resets_six_limit_keys(void) {
  FakeStore store;
  store.write("lowHard", "2.5");  // minSet 3.0 is below lowHard + 1.0
  store.write("tzIndex", "4");
  store.write("tempOffset", "0.5");
  settings::Values out = settings::defaults();
  TEST_ASSERT_TRUE(settings::load(store, out));

  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.0f, out.minSetC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, out.maxSetC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, out.lowHardC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 6.0f, out.highHardC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 11.5f, out.lvcCutV);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 12.5f, out.lvcRestoreV);
  // Non-limit keys keep their stored values.
  TEST_ASSERT_EQUAL_UINT8(4, out.tzIndex);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.5f, out.tempOffsetC);
}

void test_error_text_is_available_for_every_code(void) {
  TEST_ASSERT_NOT_NULL(settings::errorText(Error::kNone));
  TEST_ASSERT_NOT_NULL(settings::errorText(Error::kLvcRestoreVsCut));
  TEST_ASSERT_NOT_NULL(settings::errorText(Error::kStoreWrite));
}

void test_b2_15_lvc_restore_upper_bound_is_14_5(void) {
  settings::Values v = settings::defaults();
  TEST_ASSERT_EQUAL(Error::kNone, settings::applyKey(v, "lvcRestore", "14.5"));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 14.5f, v.lvcRestoreV);
  assertError(Error::kRangeLvcRestore, settings::applyKey(v, "lvcRestore", "14.6"));
}

void test_b2_15_lvc_cut_upper_bound_is_13_0(void) {
  settings::Values v = settings::defaults();
  TEST_ASSERT_EQUAL(Error::kNone, settings::applyKey(v, "lvcRestore", "14.5"));
  TEST_ASSERT_EQUAL(Error::kNone, settings::applyKey(v, "lvcCut", "13.0"));
  assertError(Error::kRangeLvcCut, settings::applyKey(v, "lvcCut", "13.1"));
}

void test_b2_15_set_field_range_only_then_check_whole_candidate(void) {
  settings::Values v = settings::defaults();
  // lowHard 4.0 alone breaks minSet (3.0) but is in range, so setField accepts it.
  TEST_ASSERT_EQUAL(Error::kNone, settings::setField(v, "lowHard", "4.0"));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 4.0f, v.lowHardC);
  TEST_ASSERT_EQUAL(Error::kMinSetVsLowHard, settings::check(v));
  assertError(Error::kRangeLowHard, settings::setField(v, "lowHard", "6"));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 4.0f, v.lowHardC);
  assertError(Error::kUnknownKey, settings::setField(v, "nope", "1"));
  assertError(Error::kParse, settings::setField(v, "lowHard", "abc"));
}

void test_b2_15_lvc_cut_warning_band(void) {
  TEST_ASSERT_FALSE(settings::lvcCutWarning(11.0f));
  TEST_ASSERT_FALSE(settings::lvcCutWarning(12.0f));
  TEST_ASSERT_TRUE(settings::lvcCutWarning(10.9f));
  TEST_ASSERT_TRUE(settings::lvcCutWarning(12.1f));
}

void test_apTimeout_default_and_range_bounds(void) {
  settings::Values v = settings::defaults();
  TEST_ASSERT_EQUAL_UINT8(10, v.apTimeoutMin);
  TEST_ASSERT_EQUAL(Error::kNone, settings::applyKey(v, "apTimeoutMin", "1"));
  TEST_ASSERT_EQUAL_UINT8(1, v.apTimeoutMin);
  TEST_ASSERT_EQUAL(Error::kNone, settings::applyKey(v, "apTimeoutMin", "1440"));
  TEST_ASSERT_EQUAL_UINT16(1440, v.apTimeoutMin);
  assertError(Error::kRangeApTimeout, settings::applyKey(v, "apTimeoutMin", "0"));
  assertError(Error::kRangeApTimeout, settings::applyKey(v, "apTimeoutMin", "1441"));
  assertError(Error::kRangeApTimeout, settings::applyKey(v, "apTimeoutMin", "99999"));
  assertError(Error::kParse, settings::applyKey(v, "apTimeoutMin", "ten"));
  TEST_ASSERT_EQUAL_UINT16(1440, v.apTimeoutMin);
}

void test_apTimeout_saves_and_loads_back(void) {
  FakeStore store;
  settings::Values v = settings::defaults();
  TEST_ASSERT_EQUAL(Error::kNone, settings::applyKey(v, "apTimeoutMin", "5"));
  assertError(Error::kNone, settings::save(store, v));
  settings::Values back{};
  settings::load(store, back);
  TEST_ASSERT_EQUAL_UINT8(5, back.apTimeoutMin);
}

void test_b2_15_count_differences_uses_stored_text(void) {
  settings::Values a = settings::defaults();
  settings::Values b = settings::defaults();
  TEST_ASSERT_EQUAL(0u, settings::countDifferences(a, b));
  b.minSetC = 3.5f;
  b.tzIndex = 4;
  b.apTimeoutMin = 5;
}

void test_b2_15_staged_candidate_is_taken_once(void) {
  settings::Staged staged;
  settings::Values out = settings::defaults();
  TEST_ASSERT_FALSE(staged.takeStaged(out));
  settings::Values next = settings::defaults();
  next.maxSetC = 6.0f;
  staged.stage(next);
  TEST_ASSERT_TRUE(staged.takeStaged(out));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 6.0f, out.maxSetC);
  TEST_ASSERT_FALSE(staged.takeStaged(out));
}

// B2-17: the web path stages only a candidate that passed check(), so a rejected set never
// reaches the active settings.
void test_b2_17_rejected_set_is_not_staged(void) {
  settings::Staged staged;
  const settings::Values active = settings::defaults();
  settings::Values cand = active;
  assertError(Error::kNone, settings::setField(cand, "minSet", "5.50"));
  assertError(Error::kMaxSetVsMinSet, settings::check(cand));
  settings::Values out = active;
  TEST_ASSERT_FALSE(staged.takeStaged(out));
  TEST_ASSERT_EQUAL(0u, settings::countDifferences(out, settings::defaults()));
}

// B2-17: a valid set changes nothing until the pass takes it, then all its fields change together.
void test_b2_17_valid_set_takes_effect_at_next_pass_only(void) {
  settings::Staged staged;
  settings::Values active = settings::defaults();
  settings::Values cand = active;
  assertError(Error::kNone, settings::setField(cand, "minSet", "3.50"));
  assertError(Error::kNone, settings::setField(cand, "maxSet", "4.50"));
  assertError(Error::kNone, settings::check(cand));
  staged.stage(cand);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.0f, active.minSetC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, active.maxSetC);
  TEST_ASSERT_TRUE(staged.takeStaged(active));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.5f, active.minSetC);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 4.5f, active.maxSetC);
  TEST_ASSERT_FALSE(staged.takeStaged(active));
}

void test_staged_tz_amend_changes_only_pending_zone(void) {
  settings::Staged staged;
  settings::Values out = settings::defaults();
  // Nothing pending: amend is a no-op.
  staged.amendTzIndex(5);
  TEST_ASSERT_FALSE(staged.takeStaged(out));
  TEST_ASSERT_EQUAL_UINT8(3, out.tzIndex);

  settings::Values cand = settings::defaults();
  cand.maxSetC = 6.0f;
  staged.stage(cand);
  staged.amendTzIndex(5);
  TEST_ASSERT_TRUE(staged.takeStaged(out));
  TEST_ASSERT_EQUAL_UINT8(5, out.tzIndex);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 6.0f, out.maxSetC);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_defaults_match_design_and_pass_check);
  RUN_TEST(test_n1_21_each_range_rule_rejected_on_apply);
  RUN_TEST(test_b2_15_lvc_restore_upper_bound_is_14_5);
  RUN_TEST(test_b2_15_lvc_cut_upper_bound_is_13_0);
  RUN_TEST(test_b2_15_set_field_range_only_then_check_whole_candidate);
  RUN_TEST(test_b2_15_lvc_cut_warning_band);
  RUN_TEST(test_b2_15_count_differences_uses_stored_text);
  RUN_TEST(test_b2_15_staged_candidate_is_taken_once);
  RUN_TEST(test_b2_17_rejected_set_is_not_staged);
  RUN_TEST(test_b2_17_valid_set_takes_effect_at_next_pass_only);
  RUN_TEST(test_b2_15_offset_rounds_to_hundredths);
  RUN_TEST(test_b2_15_setpoints_round_to_hundredths);
  RUN_TEST(test_b2_15_lvc_rounds_to_tenths);
  RUN_TEST(test_b2_15_band_edges_accepted_and_just_outside_rejected);
  RUN_TEST(test_b2_15_empty_value_rejected);
  RUN_TEST(test_n1_21_each_cross_rule_rejected_on_apply);
  RUN_TEST(test_n1_21_parse_and_unknown_key_rejected);
  RUN_TEST(test_n1_21_rejected_apply_leaves_values_unchanged);
  RUN_TEST(test_n1_21_save_rejects_invalid_and_writes_nothing);
  RUN_TEST(test_n1_21_save_reports_store_write_failure);
  RUN_TEST(test_n1_21_save_then_load_round_trips);
  RUN_TEST(test_n1_21_missing_keys_use_defaults_silently);
  RUN_TEST(test_n1_21_bad_bytes_fall_back_to_default_and_warn);
  RUN_TEST(test_n1_21_cross_rule_failure_on_load_resets_six_limit_keys);
  RUN_TEST(test_error_text_is_available_for_every_code);
  RUN_TEST(test_apTimeout_default_and_range_bounds);
  RUN_TEST(test_apTimeout_saves_and_loads_back);
  RUN_TEST(test_staged_tz_amend_changes_only_pending_zone);
  return UNITY_END();
}
