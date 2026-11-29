// Host unit tests for src/state_machine.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include "../../src/state_machine.cpp"

void setUp(void) {}
void tearDown(void) {}

// --- config: same numbers as src/main.cpp (S4 PTT / S2 stub / S3 timeout) ---
static const SmConfig kCfg = { 600, 1500, 10000 };

// ---------------------------------------------------------------------------
// Legacy L4 API (kept)
// ---------------------------------------------------------------------------

void test_state_names(void) {
  TEST_ASSERT_EQUAL_STRING("IDLE", stateName(ST_IDLE));
  TEST_ASSERT_EQUAL_STRING("LISTEN", stateName(ST_LISTEN));
  TEST_ASSERT_EQUAL_STRING("THINK", stateName(ST_THINK));
  TEST_ASSERT_EQUAL_STRING("SPEAK", stateName(ST_SPEAK));
  TEST_ASSERT_EQUAL_STRING("?", stateName((AssistantState)99));
}

void test_colours(void) {
  uint8_t r, g, b;
  stateRgb(ST_IDLE, r, g, b);
  TEST_ASSERT_EQUAL_UINT8(0, r); TEST_ASSERT_EQUAL_UINT8(255, g); TEST_ASSERT_EQUAL_UINT8(0, b);
  stateRgb(ST_LISTEN, r, g, b);
  TEST_ASSERT_EQUAL_UINT8(0, r); TEST_ASSERT_EQUAL_UINT8(0, g); TEST_ASSERT_EQUAL_UINT8(255, b);
  stateRgb(ST_THINK, r, g, b);
  TEST_ASSERT_EQUAL_UINT8(255, r); TEST_ASSERT_EQUAL_UINT8(180, g); TEST_ASSERT_EQUAL_UINT8(0, b);
  stateRgb(ST_SPEAK, r, g, b);
  TEST_ASSERT_EQUAL_UINT8(255, r); TEST_ASSERT_EQUAL_UINT8(0, g); TEST_ASSERT_EQUAL_UINT8(0, b);
  stateRgb((AssistantState)99, r, g, b);
  TEST_ASSERT_EQUAL_UINT8(0, r); TEST_ASSERT_EQUAL_UINT8(0, g); TEST_ASSERT_EQUAL_UINT8(0, b);
}

void test_sm_next_table(void) {
  TEST_ASSERT_EQUAL(ST_LISTEN, smNext(ST_IDLE, EV_BTN_PRESS));
  TEST_ASSERT_EQUAL(ST_THINK, smNext(ST_LISTEN, EV_BTN_RELEASE));
  TEST_ASSERT_EQUAL(ST_SPEAK, smNext(ST_THINK, EV_THINK_DONE));
  TEST_ASSERT_EQUAL(ST_IDLE, smNext(ST_SPEAK, EV_SPEAK_DONE));
  TEST_ASSERT_EQUAL(ST_IDLE, smNext(ST_IDLE, EV_BTN_RELEASE));
  TEST_ASSERT_EQUAL(ST_LISTEN, smNext(ST_LISTEN, EV_BTN_PRESS));
  TEST_ASSERT_EQUAL(ST_THINK, smNext(ST_THINK, EV_BTN_RELEASE));
  TEST_ASSERT_EQUAL(ST_SPEAK, smNext(ST_SPEAK, EV_THINK_DONE));
  TEST_ASSERT_EQUAL(ST_IDLE, smNext(ST_THINK, EV_BTN_PRESS));
  TEST_ASSERT_EQUAL(ST_IDLE, smNext(ST_SPEAK, EV_BTN_PRESS));
}

void test_phase_names(void) {
  TEST_ASSERT_EQUAL_STRING("none", smPhaseName(PH_NONE));
  TEST_ASSERT_EQUAL_STRING("listen:autostop", smPhaseName(PH_LISTEN_AUTOSTOP));
  TEST_ASSERT_EQUAL_STRING("think:net", smPhaseName(PH_THINK_NET));
  TEST_ASSERT_EQUAL_STRING("think:stub", smPhaseName(PH_THINK_STUB));
  TEST_ASSERT_EQUAL_STRING("speak:playing", smPhaseName(PH_SPEAK_PLAYING));
  TEST_ASSERT_EQUAL_STRING("?", smPhaseName((SmPhase)99));
}

// ---------------------------------------------------------------------------
// S5 automaton
// ---------------------------------------------------------------------------

void test_init_idle_no_side_effects(void) {
  SmMachine m;
  smInit(m, kCfg, 1000);
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
  TEST_ASSERT_EQUAL(PH_NONE, m.phase);
  TEST_ASSERT_EQUAL(EF_NONE, smTick(m, 2000));   // nothing armed, stays IDLE
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
}

void test_tap_in_idle_scrolls_chat(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  TEST_ASSERT_EQUAL(EF_NONE, smPress(m, 0));        // arm the tap
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
  TEST_ASSERT(m.pttArmed);
  TEST_ASSERT_EQUAL(EF_CHAT_SCROLL_UP, smRelease(m, 100, 100));
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
  TEST_ASSERT(!m.pttArmed);                          // one-shot
  TEST_ASSERT_EQUAL(EF_NONE, smRelease(m, 50, 150)); // second release does nothing
}

void test_tap_before_threshold_still_tap(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  smPress(m, 0);
  TEST_ASSERT_EQUAL(EF_NONE, smTick(m, 590));        // under the 600 ms hold
  TEST_ASSERT_EQUAL(EF_CHAT_SCROLL_UP, smRelease(m, 590, 590));
}

void test_hold_crosses_threshold_starts_ptt(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  smPress(m, 0);
  TEST_ASSERT_EQUAL(EF_NONE, smTick(m, 599));
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
  TEST_ASSERT_EQUAL(EF_START_LISTEN, smTick(m, 600));   // crossed 600 ms
  TEST_ASSERT_EQUAL(ST_LISTEN, m.state);
  TEST_ASSERT_EQUAL(PH_NONE, m.phase);                  // free-form hold recording
  TEST_ASSERT(!m.pttArmed);
}

void test_release_in_listen_ends_recording(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  smPress(m, 0);
  smTick(m, 600);                                       // -> LISTEN
  TEST_ASSERT_EQUAL(EF_RECORD_DONE, smRelease(m, 700, 700));
  TEST_ASSERT_EQUAL(ST_LISTEN, m.state);                // still LISTEN; glue finalizes
}

void test_full_cycle_offline_stub(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  m.netReady = false;
  smPress(m, 0);
  smTick(m, 600);                                       // LISTEN
  TEST_ASSERT_EQUAL(ST_LISTEN, m.state);
  smRelease(m, 700, 700);                               // EF_RECORD_DONE
  // Glue finalizes the WAV (wavOk = true) and reports it back:
  TEST_ASSERT_EQUAL(EF_THINK_STUB, smRecordDone(m, 700, true));
  TEST_ASSERT_EQUAL(ST_THINK, m.state);
  TEST_ASSERT_EQUAL(PH_THINK_STUB, m.phase);
  TEST_ASSERT_EQUAL(700 + 1500, m.deadline);
  TEST_ASSERT_EQUAL(EF_NONE, smTick(m, 700 + 1499));
  TEST_ASSERT_EQUAL(EF_PLAYBACK_START, smTick(m, 700 + 1500));  // stub done -> SPEAK
  TEST_ASSERT_EQUAL(ST_SPEAK, m.state);
  smPlaybackStarted(m, 1000, 2200);
  TEST_ASSERT_EQUAL(PH_SPEAK_PLAYING, m.phase);
  TEST_ASSERT_EQUAL(3200, m.deadline);
  TEST_ASSERT_EQUAL(EF_NONE, smTick(m, 3000));
  TEST_ASSERT_EQUAL(EF_PLAYBACK_DONE, smPlaybackFinished(m, 3000));
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
}

void test_full_cycle_network_ok(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  m.netReady = true;
  smPress(m, 0);
  smTick(m, 600);                                       // LISTEN
  smRelease(m, 700, 700);
  TEST_ASSERT_EQUAL(EF_THINK_NET, smRecordDone(m, 700, true));
  TEST_ASSERT_EQUAL(PH_THINK_NET, m.phase);
  TEST_ASSERT_EQUAL(700 + 10000, m.deadline);
  // Job finishes in time with a parseable WAV:
  TEST_ASSERT_EQUAL(EF_PLAYBACK_START, smNetResult(m, true, 1200));
  TEST_ASSERT_EQUAL(ST_SPEAK, m.state);
  TEST_ASSERT(m.netOk);                                 // glue plays the server WAV
  TEST_ASSERT_EQUAL(PH_NONE, m.phase);                  // deadline armed by smPlaybackStarted
}

void test_network_failure_falls_back_to_echo(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  m.netReady = true;
  smPress(m, 0);
  smTick(m, 600);
  smRelease(m, 700, 700);
  smRecordDone(m, 700, true);                           // EF_THINK_NET
  TEST_ASSERT_EQUAL(PH_THINK_NET, m.phase);
  // HTTP job finished with an error:
  TEST_ASSERT_EQUAL(EF_PLAYBACK_START, smNetResult(m, false, 1500));
  TEST_ASSERT_EQUAL(ST_SPEAK, m.state);
  TEST_ASSERT(!m.netOk);                                // glue plays the local echo
}

void test_net_start_failure_downgrades_to_stub(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  m.netReady = true;
  smPress(m, 0);
  smTick(m, 600);
  smRelease(m, 700, 700);
  TEST_ASSERT_EQUAL(EF_THINK_NET, smRecordDone(m, 700, true));
  // Glue tried to start the job but it failed (busy/alloc): downgrade to stub.
  TEST_ASSERT_EQUAL(EF_THINK_STUB, smNetStartFailed(m, 750));
  TEST_ASSERT_EQUAL(PH_THINK_STUB, m.phase);
  TEST_ASSERT_EQUAL(750 + 1500, m.deadline);
  TEST_ASSERT_EQUAL(EF_PLAYBACK_START, smTick(m, 750 + 1500));
  TEST_ASSERT(!m.netOk);
}

void test_net_timeout_after_deadline_echo(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  m.netReady = true;
  smPress(m, 0);
  smTick(m, 600);
  smRelease(m, 700, 700);
  smRecordDone(m, 700, true);                           // PH_THINK_NET, deadline 10700
  TEST_ASSERT_EQUAL(EF_NONE, smTick(m, 10700 - 1));
  TEST_ASSERT_EQUAL(EF_PLAYBACK_START, smTick(m, 10700));
  TEST_ASSERT_EQUAL(ST_SPEAK, m.state);
  TEST_ASSERT(!m.netOk);                                // timeout -> echo fallback
  // A late-arriving job result is now STRANDED and must be ignored:
  TEST_ASSERT_EQUAL(EF_NONE, smNetResult(m, true, 11000));
  TEST_ASSERT_EQUAL(ST_SPEAK, m.state);
}

void test_stranded_net_result_ignored_in_idle(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  TEST_ASSERT_EQUAL(EF_NONE, smNetResult(m, true, 10));
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
}

void test_record_command_autostop(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  TEST_ASSERT_EQUAL(EF_START_LISTEN, smStartRecordCmd(m, 0, 3000));
  TEST_ASSERT_EQUAL(ST_LISTEN, m.state);
  TEST_ASSERT_EQUAL(PH_LISTEN_AUTOSTOP, m.phase);
  TEST_ASSERT_EQUAL(3000, m.deadline);
  TEST_ASSERT_EQUAL(EF_NONE, smTick(m, 2999));
  TEST_ASSERT_EQUAL(EF_RECORD_DONE, smTick(m, 3000));   // auto-stop
  TEST_ASSERT_EQUAL(ST_LISTEN, m.state);                // glue finalizes next
}

void test_record_too_short_returns_to_idle(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  smStartRecordCmd(m, 0, 3000);
  smTick(m, 3000);                                      // EF_RECORD_DONE
  TEST_ASSERT_EQUAL(EF_NONE, smRecordDone(m, 3000, false));  // wavOk = false
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
  TEST_ASSERT_EQUAL(PH_NONE, m.phase);
}

void test_cancel_during_think(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  m.netReady = false;
  smPress(m, 0);
  smTick(m, 600);
  smRelease(m, 700, 700);
  smRecordDone(m, 700, true);                           // THINK stub
  TEST_ASSERT_EQUAL(ST_THINK, m.state);
  TEST_ASSERT_EQUAL(EF_CANCEL, smPress(m, 800));
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
  TEST_ASSERT_EQUAL(PH_NONE, m.phase);
}

void test_cancel_during_speak(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  m.netReady = false;
  smPress(m, 0);
  smTick(m, 600);
  smRelease(m, 700, 700);
  smRecordDone(m, 700, true);
  smTick(m, 700 + 1500);                                // EF_PLAYBACK_START
  smPlaybackStarted(m, 2000, 2200);                     // SPEAK armed until 4200
  TEST_ASSERT_EQUAL(EF_CANCEL, smPress(m, 3000));       // cancel mid-playback
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
  TEST_ASSERT_EQUAL(PH_NONE, m.phase);
  TEST_ASSERT(!m.pttArmed);
}

void test_playback_deadline_safety_net(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  m.netReady = false;
  smPress(m, 0);
  smTick(m, 600);
  smRelease(m, 700, 700);
  smRecordDone(m, 700, true);
  smTick(m, 2200);                                      // -> SPEAK
  smPlaybackStarted(m, 1000, 2200);                     // deadline 3200
  // Pump never finished the bytes; the deadline force-completes playback:
  TEST_ASSERT_EQUAL(EF_NONE, smTick(m, 3199));
  TEST_ASSERT_EQUAL(EF_PLAYBACK_DONE, smTick(m, 3200));
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
}

void test_playback_finished_by_pump(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  m.netReady = false;
  smPress(m, 0);
  smTick(m, 600);
  smRelease(m, 700, 700);
  smRecordDone(m, 700, true);
  smTick(m, 2200);
  smPlaybackStarted(m, 10000, 2200);                    // deadline far away
  TEST_ASSERT_EQUAL(EF_PLAYBACK_DONE, smPlaybackFinished(m, 2500));
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
}

void test_manual_play_command(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  TEST_ASSERT_EQUAL(EF_THINK_STUB, smManualPlay(m, 500));
  TEST_ASSERT_EQUAL(ST_THINK, m.state);
  TEST_ASSERT_EQUAL(PH_THINK_STUB, m.phase);
  TEST_ASSERT_EQUAL(500, m.deadline);                   // immediate
  TEST_ASSERT_EQUAL(EF_PLAYBACK_START, smTick(m, 500));
  TEST_ASSERT_EQUAL(ST_SPEAK, m.state);
}

void test_force_state_overrides_and_resets_phase(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  smPress(m, 0);                                        // IDLE armed
  TEST_ASSERT_EQUAL(EF_NONE, smForceState(m, ST_LISTEN, 100));
  TEST_ASSERT_EQUAL(ST_LISTEN, m.state);
  TEST_ASSERT(!m.pttArmed);
  TEST_ASSERT_EQUAL(PH_NONE, m.phase);
  // Cancel still possible from a forced THINK:
  smForceState(m, ST_THINK, 200);
  TEST_ASSERT_EQUAL(EF_CANCEL, smPress(m, 300));
  // Forced SPEAK without audio drops back to IDLE on the next tick:
  smForceState(m, ST_SPEAK, 400);
  TEST_ASSERT_EQUAL(EF_NONE, smTick(m, 450));
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
  // Invalid forced state clamps to IDLE:
  TEST_ASSERT_EQUAL(EF_NONE, smForceState(m, (AssistantState)99, 500));
  TEST_ASSERT_EQUAL(ST_IDLE, m.state);
}

void test_press_in_listen_is_ignored(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  smPress(m, 0);
  smTick(m, 600);                                       // LISTEN (PTT recording)
  TEST_ASSERT_EQUAL(EF_NONE, smPress(m, 800));          // don't cancel under PTT
  TEST_ASSERT_EQUAL(ST_LISTEN, m.state);
}

void test_listen_autostop_then_wav_good_enters_think(void) {
  SmMachine m;
  smInit(m, kCfg, 0);
  m.netReady = true;
  smStartRecordCmd(m, 0, 3000);
  smTick(m, 3000);                                      // EF_RECORD_DONE
  TEST_ASSERT_EQUAL(EF_THINK_NET, smRecordDone(m, 3000, true));
  TEST_ASSERT_EQUAL(ST_THINK, m.state);
  TEST_ASSERT_EQUAL(PH_THINK_NET, m.phase);
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_state_names);
  RUN_TEST(test_colours);
  RUN_TEST(test_sm_next_table);
  RUN_TEST(test_phase_names);
  RUN_TEST(test_init_idle_no_side_effects);
  RUN_TEST(test_tap_in_idle_scrolls_chat);
  RUN_TEST(test_tap_before_threshold_still_tap);
  RUN_TEST(test_hold_crosses_threshold_starts_ptt);
  RUN_TEST(test_release_in_listen_ends_recording);
  RUN_TEST(test_full_cycle_offline_stub);
  RUN_TEST(test_full_cycle_network_ok);
  RUN_TEST(test_network_failure_falls_back_to_echo);
  RUN_TEST(test_net_start_failure_downgrades_to_stub);
  RUN_TEST(test_net_timeout_after_deadline_echo);
  RUN_TEST(test_stranded_net_result_ignored_in_idle);
  RUN_TEST(test_record_command_autostop);
  RUN_TEST(test_record_too_short_returns_to_idle);
  RUN_TEST(test_cancel_during_think);
  RUN_TEST(test_cancel_during_speak);
  RUN_TEST(test_playback_deadline_safety_net);
  RUN_TEST(test_playback_finished_by_pump);
  RUN_TEST(test_manual_play_command);
  RUN_TEST(test_force_state_overrides_and_resets_phase);
  RUN_TEST(test_press_in_listen_is_ignored);
  RUN_TEST(test_listen_autostop_then_wav_good_enters_think);
  return UNITY_END();
}
