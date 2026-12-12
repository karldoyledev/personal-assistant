#include <unity.h>
#include <string>
#include <new>
#include <vector>
#include "../canary.h"
#include <cstring>
#include "../src/face_preset.cpp"
using namespace FacePreset;

// =====================================================================
// test_face_preset — Unity host suite for the pure face preset module.
// JSON (de)serialisation is fully host-testable: defaults, round-trip,
// malformed input, missing-field fallbacks.
// =====================================================================

static FacePreset::Settings g;

static void resetSettings(void) {
  g = FacePreset::kDefaultSettings;
}

// --- defaults ---

void test_defaults_kawaii(void) {
  TEST_ASSERT_EQUAL_STRING("kawaii", FacePreset::kDefaultSettings.name);
  // (v1.38.0) kawaii redesign after docs/face_and_mouth.png
  TEST_ASSERT_EQUAL(166, FacePreset::kDefaultSettings.eyeR);   // mint
  TEST_ASSERT_EQUAL(221, FacePreset::kDefaultSettings.eyeG);
  TEST_ASSERT_EQUAL(211, FacePreset::kDefaultSettings.eyeB);
  TEST_ASSERT_EQUAL_FLOAT(0.10f, FacePreset::kDefaultSettings.softRim);
  TEST_ASSERT_EQUAL(0,   FacePreset::kDefaultSettings.eyeStyle);
  TEST_ASSERT_EQUAL_FLOAT(0.70f, FacePreset::kDefaultSettings.archPeak);
  TEST_ASSERT_EQUAL_FLOAT(0.42f, FacePreset::kDefaultSettings.archThick);
  TEST_ASSERT_EQUAL(24,  FacePreset::kDefaultSettings.irisR);
  TEST_ASSERT_EQUAL(27,  FacePreset::kDefaultSettings.bgR);    // navy
  TEST_ASSERT_EQUAL(37,  FacePreset::kDefaultSettings.bgG);
  TEST_ASSERT_EQUAL(89,  FacePreset::kDefaultSettings.bgB);
  TEST_ASSERT_EQUAL(116, FacePreset::kDefaultSettings.eyeSep);
  TEST_ASSERT_EQUAL(100, FacePreset::kDefaultSettings.eyeCy);
  TEST_ASSERT_EQUAL(8,   FacePreset::kDefaultSettings.mouthThick);

  TEST_ASSERT_EQUAL(166, FacePreset::kDefaultSettings.mouthR);
  TEST_ASSERT_EQUAL(221, FacePreset::kDefaultSettings.mouthG);
  TEST_ASSERT_EQUAL(211, FacePreset::kDefaultSettings.mouthB);
  TEST_ASSERT_EQUAL(255, FacePreset::kDefaultSettings.blushR);
  TEST_ASSERT_EQUAL(138, FacePreset::kDefaultSettings.blushG);
  TEST_ASSERT_EQUAL(160, FacePreset::kDefaultSettings.blushB);
  TEST_ASSERT_EQUAL(0,   FacePreset::kDefaultSettings.blushOpa);   // v1.29.0: no blush by default
  TEST_ASSERT_EQUAL(20,  FacePreset::kDefaultSettings.blushSize);
  TEST_ASSERT_EQUAL(-10, FacePreset::kDefaultSettings.blushDx);
  TEST_ASSERT_EQUAL(42,  FacePreset::kDefaultSettings.blushDy);

  TEST_ASSERT_EQUAL(3500u, FacePreset::kDefaultSettings.happyHoldMs);
  TEST_ASSERT_EQUAL(600u,  FacePreset::kDefaultSettings.surpriseMs);
  TEST_ASSERT_EQUAL(20000u, FacePreset::kDefaultSettings.sleepyIdleMs);
  TEST_ASSERT_EQUAL(2800u, FacePreset::kDefaultSettings.blinkPeriodMs);
  TEST_ASSERT_EQUAL(180u,  FacePreset::kDefaultSettings.blinkClosedMs);

  TEST_ASSERT_EQUAL(60,  FacePreset::kDefaultSettings.calmW);  // v1.39.0 small "U" stroke
  TEST_ASSERT_EQUAL(14,  FacePreset::kDefaultSettings.calmH);  // depth
  TEST_ASSERT_EQUAL(32,  FacePreset::kDefaultSettings.calmY);  // tips at y=152, just under the eyes
  TEST_ASSERT_EQUAL(66,  FacePreset::kDefaultSettings.happyW);
  TEST_ASSERT_EQUAL(22,  FacePreset::kDefaultSettings.happyH);
  TEST_ASSERT_EQUAL(30,  FacePreset::kDefaultSettings.happyY);
  TEST_ASSERT_EQUAL(20,  FacePreset::kDefaultSettings.surpW);
  TEST_ASSERT_EQUAL(99,  FacePreset::kDefaultSettings.surpR);  // full circle
  TEST_ASSERT_EQUAL(12,  FacePreset::kDefaultSettings.breathSmileScale);
  TEST_ASSERT_EQUAL(36,  FacePreset::kDefaultSettings.talkAmpScale);
}

// --- round-trip: defaults ---

void test_roundTrip_defaults(void) {
  resetSettings();
  TEST_ASSERT_TRUE(FacePreset::facePresetRoundTripOk(g));
}

// --- round-trip: custom values ---

void test_roundTrip_custom(void) {
  resetSettings();
  strncpy(g.name, "robot-minimal", sizeof(g.name) - 1);
  g.name[sizeof(g.name) - 1] = '\0';
  g.eyeR = 0;   g.eyeG = 0;   g.eyeB = 0;
  g.softRim = 0.10f;
  g.eyeStyle = 1;
  g.archPeak = 0.5f;
  g.archThick = 0.3f;
  g.irisR = 20;
  g.mouthR = 10; g.mouthG = 20; g.mouthB = 30;
  g.blushR = 5; g.blushG = 5; g.blushB = 5;
  g.blushOpa = 50;
  g.blushSize = 10;
  g.blushDx = -5;
  g.blushDy = 30;
  g.happyHoldMs = 1000u;
  g.surpriseMs = 200u;
  g.sleepyIdleMs = 30000u;
  g.blinkPeriodMs = 2000u;
  g.blinkClosedMs = 100u;
  g.calmW = 10; g.calmH = 5; g.calmY = 3;
  g.happyW = 20; g.happyH = 10; g.happyY = 4;
  g.surpW = 5; g.surpH = 5; g.surpY = 5; g.surpR = 2;
  g.alertW = 6; g.alertH = 6; g.alertY = 6; g.alertR = 3;
  g.thinkW = 7; g.thinkH = 7; g.thinkY = 7; g.thinkR = 3;
  g.talkW = 8; g.talkHBase = 8; g.talkY = 8; g.talkR = 4; g.talkHAmp = 10;
  g.sleepyW = 9; g.sleepyH = 9; g.sleepyY = 9; g.sleepyR = 4;
  g.sadW = 11; g.sadH = 11; g.sadY = 11;
  g.breathSmileScale = 5;
  g.talkAmpScale = 15;
  TEST_ASSERT_TRUE(FacePreset::facePresetRoundTripOk(g));
}
// --- toJson produces valid, complete JSON ---

void test_toJson_shape(void) {
  resetSettings();
  char buf[1024];
  int n = FacePreset::facePresetToJson(g, buf, sizeof(buf));
  TEST_ASSERT(n > 0);
  TEST_ASSERT(buf[0] == '{');
  TEST_ASSERT(buf[n - 2] == '}');
  TEST_ASSERT(buf[n - 1] == '\0');
  TEST_ASSERT(strstr(buf, "\"name\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"eye\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"softRim\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"mouth\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"blush\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"timing\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"mouths\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"calm\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"happy\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"surprised\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"alert\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"think\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"talk\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"sleepy\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"sad\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"breathSmileScale\"") != nullptr);
  TEST_ASSERT(strstr(buf, "\"talkAmpScale\"") != nullptr);
}

// --- fromJson: happy path ---

void test_fromJson_valid(void) {
  resetSettings();
  const char* json =
    "{\"name\":\"soft-glow\",\"eye\":[10,20,30],\"softRim\":0.5,"
    "\"eyeStyle\":1,\"archPeak\":0.9,\"archThick\":0.4,\"irisR\":28,"
    "\"mouth\":[5,6,7],\"blush\":[100,100,100,90,15,-5,35],"
    "\"timing\":{\"happyHoldMs\":2000,\"surpriseMs\":300,"
    "\"sleepyIdleMs\":45000,\"blinkPeriodMs\":2500,\"blinkClosedMs\":150},"
    "\"mouths\":{\"calm\":[1,2,3],\"happy\":[4,5,6],"
    "\"surprised\":[7,8,9,10],\"alert\":[11,12,13,14],"
    "\"think\":[15,16,17,18],\"talk\":[19,20,21,22,23],"
    "\"sleepy\":[24,25,26,27],\"sad\":[28,29,30]},"
    "\"breathSmileScale\":7,\"talkAmpScale\":8}";
  char name[32] = "";
  int rc = FacePreset::facePresetFromJson(json, g, name, sizeof(name));
  TEST_ASSERT_EQUAL(0, rc);
  TEST_ASSERT_EQUAL_STRING("soft-glow", name);
  TEST_ASSERT_EQUAL_STRING("soft-glow", g.name);
  TEST_ASSERT_EQUAL(10, g.eyeR);
  TEST_ASSERT_EQUAL(20, g.eyeG);
  TEST_ASSERT_EQUAL(30, g.eyeB);
  TEST_ASSERT_EQUAL_FLOAT(0.5f, g.softRim);
  TEST_ASSERT_EQUAL(1, g.eyeStyle);
  TEST_ASSERT_EQUAL_FLOAT(0.9f, g.archPeak);
  TEST_ASSERT_EQUAL_FLOAT(0.4f, g.archThick);
  TEST_ASSERT_EQUAL(28, g.irisR);
  TEST_ASSERT_EQUAL(5, g.mouthR);
  TEST_ASSERT_EQUAL(6, g.mouthG);
  TEST_ASSERT_EQUAL(7, g.mouthB);
  TEST_ASSERT_EQUAL(100, g.blushR);
  TEST_ASSERT_EQUAL(90, g.blushOpa);
  TEST_ASSERT_EQUAL(15, g.blushSize);
  TEST_ASSERT_EQUAL(-5, g.blushDx);
  TEST_ASSERT_EQUAL(35, g.blushDy);
  TEST_ASSERT_EQUAL(2000u, g.happyHoldMs);
  TEST_ASSERT_EQUAL(300u, g.surpriseMs);
  TEST_ASSERT_EQUAL(45000u, g.sleepyIdleMs);
  TEST_ASSERT_EQUAL(2500u, g.blinkPeriodMs);
  TEST_ASSERT_EQUAL(150u, g.blinkClosedMs);
  TEST_ASSERT_EQUAL(1, g.calmW);
  TEST_ASSERT_EQUAL(2, g.calmH);
  TEST_ASSERT_EQUAL(3, g.calmY);
  TEST_ASSERT_EQUAL(4, g.happyW);
  TEST_ASSERT_EQUAL(10, g.surpR);
  TEST_ASSERT_EQUAL(14, g.alertR);
  TEST_ASSERT_EQUAL(18, g.thinkR);
  TEST_ASSERT_EQUAL(23, g.talkHAmp);
  TEST_ASSERT_EQUAL(27, g.sleepyR);
  TEST_ASSERT_EQUAL(7, g.breathSmileScale);
  TEST_ASSERT_EQUAL(8, g.talkAmpScale);
}

// --- fromJson: missing fields fall back to defaults ---

void test_fromJson_missingFieldsUseDefaults(void) {
  resetSettings();
  const char* json = "{\"name\":\"partial\"}";
  char name[32] = "";
  int rc = FacePreset::facePresetFromJson(json, g, name, sizeof(name));
  TEST_ASSERT_EQUAL(0, rc);
  TEST_ASSERT_EQUAL_STRING("partial", g.name);
  TEST_ASSERT_EQUAL(kDefaultSettings.eyeR, g.eyeR);
  TEST_ASSERT_EQUAL(kDefaultSettings.softRim, g.softRim);
  TEST_ASSERT_EQUAL(3500u, g.happyHoldMs);
  TEST_ASSERT_EQUAL(kDefaultSettings.calmW, g.calmW);
  TEST_ASSERT_EQUAL(kDefaultSettings.breathSmileScale, g.breathSmileScale);
  TEST_ASSERT_EQUAL(kDefaultSettings.eyeSep, g.eyeSep);   // (v1.38.0) layout too
}

// --- fromJson: empty object -> all defaults ---

void test_fromJson_emptyObject(void) {
  resetSettings();
  const char* json = "{}";
  char name[32] = "";
  int rc = FacePreset::facePresetFromJson(json, g, name, sizeof(name));
  TEST_ASSERT_EQUAL(0, rc);
  TEST_ASSERT_EQUAL_STRING("kawaii", name);
  TEST_ASSERT_EQUAL(kDefaultSettings.eyeR, g.eyeR);
  TEST_ASSERT_EQUAL(kDefaultSettings.softRim, g.softRim);
  TEST_ASSERT_EQUAL(3500u, g.happyHoldMs);
}

// --- fromJson: malformed input rejected ---

void test_fromJson_malformed(void) {
  resetSettings();
  FacePreset::Settings before = g;
  const char* bad[] = {
    nullptr,
    "",
    "not json",
    "{",
    "{\"name\":",
    "{\"eye\":[1,2]",
    "{\"timing\":{",
    "{\"eye\":\"not-array\"},",
    "{\"name\":123}",
  };
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
    g = before;
    char name[32] = "x";
    int rc = FacePreset::facePresetFromJson(bad[i], g, name, sizeof(name));
    TEST_ASSERT_MESSAGE(rc != 0, "malformed JSON should be rejected");
    TEST_ASSERT_EQUAL_MEMORY(&before, &g, sizeof(Settings));
  }
}

// --- fromJson: unknown keys are skipped, not fatal ---

void test_fromJson_unknownKeysIgnored(void) {
  resetSettings();
  const char* json =
    "{\"name\":\"x\",\"unknownKey\":42,\"extra\":{\"a\":1},"
    "\"eye\":[1,2,3]}";
  char name[32] = "";
  int rc = FacePreset::facePresetFromJson(json, g, name, sizeof(name));
  TEST_ASSERT_EQUAL(0, rc);
  TEST_ASSERT_EQUAL_STRING("x", g.name);
  TEST_ASSERT_EQUAL(1, g.eyeR);
  TEST_ASSERT_EQUAL(2, g.eyeG);
  TEST_ASSERT_EQUAL(3, g.eyeB);
}

// --- buffer overflow safety ---

void test_toJson_noOverflow(void) {
  resetSettings();
  char tiny[4];
  int rc = FacePreset::facePresetToJson(g, tiny, sizeof(tiny));
  TEST_ASSERT(rc < 0 || rc <= (int)sizeof(tiny));
  if (rc > 0) TEST_ASSERT(tiny[rc - 1] == '\0');
}

// --- main ---

void setUp(void)  { resetSettings(); }
void tearDown(void) {}

// (v1.37.0) live tuning: partial JSON merges onto the CURRENT settings
void test_mergeJson_keepsBaseForMissing(void) {
  Settings base = kDefaultSettings;
  base.calmW = 77; base.blinkPeriodMs = 1234; base.irisR = 30;
  strcpy(base.name, "mine");
  Settings out = kDefaultSettings;
  TEST_ASSERT_EQUAL(0, facePresetMergeJson("{\"irisR\":44,\"eye\":[1,2,3]}", base, out));
  TEST_ASSERT_EQUAL(44, out.irisR);
  TEST_ASSERT_EQUAL(1, out.eyeR); TEST_ASSERT_EQUAL(3, out.eyeB);
  TEST_ASSERT_EQUAL(77, out.calmW);              // kept from base, not the default
  TEST_ASSERT_EQUAL(1234u, out.blinkPeriodMs);
  TEST_ASSERT_EQUAL_STRING("mine", out.name);
}

void test_mergeJson_aliasAndMalformed(void) {
  Settings s = kDefaultSettings;
  s.calmW = 50;
  TEST_ASSERT_EQUAL(0, facePresetMergeJson("{\"softRim\":0.5}", s, s));   // s aliases base
  TEST_ASSERT_EQUAL_FLOAT(0.5f, s.softRim);
  TEST_ASSERT_EQUAL(50, s.calmW);
  const Settings before = s;
  TEST_ASSERT_EQUAL(-1, facePresetMergeJson("{\"irisR\":", s, s));      // truncated line
  TEST_ASSERT_EQUAL(before.irisR, s.irisR);       // untouched on failure
  TEST_ASSERT_EQUAL(-1, facePresetMergeJson(nullptr, s, s));
}

// (v1.38.0) the new bg + layout keys round-trip and parse
void test_bg_layout_json(void) {
  Settings s = kDefaultSettings;
  s.bgR = 1; s.bgG = 2; s.bgB = 3; s.eyeSep = 180; s.eyeCy = 70; s.mouthThick = 8;
  TEST_ASSERT_TRUE(facePresetRoundTripOk(s));
  char buf[1024];
  TEST_ASSERT(facePresetToJson(kDefaultSettings, buf, sizeof(buf)) > 0);
  TEST_ASSERT(strstr(buf, "\"bg\":[27,37,89]") != nullptr);
  TEST_ASSERT(strstr(buf, "\"layout\":[116,100,8]") != nullptr);
  Settings out = kDefaultSettings;
  TEST_ASSERT_EQUAL(0, facePresetMergeJson("{\"layout\":[150]}", kDefaultSettings, out));
  TEST_ASSERT_EQUAL(150, out.eyeSep);
  TEST_ASSERT_EQUAL(100, out.eyeCy);                // partial layout keeps the rest
  TEST_ASSERT_EQUAL(-1, facePresetMergeJson("{\"bg\":[1,2]}", kDefaultSettings, out));
}

// Canary (ROADMAP-hardening B3): every cap, with a name that needs all escapes.
void test_canary_toJson_all_caps(void) {
  Settings s = kDefaultSettings;
  strcpy(s.name, "q\"b\\n\nt\tc\x01\x1f");
  char big[2048];
  const int need = facePresetToJson(s, big, sizeof(big));    // counts the NUL
  TEST_ASSERT_TRUE(need > 0);
  TEST_ASSERT_EQUAL_INT(-1, canarySweep((size_t)need, [&](char* out, size_t cap) {
    return facePresetToJson(s, out, cap) > 0;
  }));
}

void test_canary_fromJson_name_and_arrays(void) {
  const std::string name(63, 'n');                           // longest the parser takes
  const std::string json = "{\"name\":\"" + name + "\",\"eye\":[1,2,3,4,5,6,7,8,9]}";
  for (size_t cap = 0; cap <= 40; cap++) {
    CanaryBuf nm(cap), st(sizeof(Settings));
    Settings* s = new (st.bytes()) Settings(kDefaultSettings);
    TEST_ASSERT_EQUAL(0, facePresetFromJson(json.c_str(), *s, nm.chars(), cap));
    TEST_ASSERT_TRUE(nm.intact());
    TEST_ASSERT_TRUE(st.intact());
    TEST_ASSERT_TRUE(cap == 0 || nm.terminated());
    TEST_ASSERT_EQUAL(sizeof(s->name) - 1, strlen(s->name));
  }
  Settings s = kDefaultSettings;                             // one char more: refused
  const std::string tooLong = "{\"name\":\"" + name + "n\"}";
  TEST_ASSERT_EQUAL(-1, facePresetFromJson(tooLong.c_str(), s, nullptr, 0));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_defaults_kawaii);
  RUN_TEST(test_roundTrip_defaults);
  RUN_TEST(test_roundTrip_custom);
  RUN_TEST(test_toJson_shape);
  RUN_TEST(test_fromJson_valid);
  RUN_TEST(test_fromJson_missingFieldsUseDefaults);
  RUN_TEST(test_fromJson_emptyObject);
  RUN_TEST(test_fromJson_malformed);
  RUN_TEST(test_fromJson_unknownKeysIgnored);
  RUN_TEST(test_toJson_noOverflow);
  RUN_TEST(test_mergeJson_keepsBaseForMissing);
  RUN_TEST(test_mergeJson_aliasAndMalformed);
  RUN_TEST(test_bg_layout_json);
  RUN_TEST(test_canary_toJson_all_caps);
  RUN_TEST(test_canary_fromJson_name_and_arrays);
  return UNITY_END();
}

