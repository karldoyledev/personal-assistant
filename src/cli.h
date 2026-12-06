#pragma once
// Serial-command parser (established L1-L8 pattern), pure + host-testable.
enum CliCommand {
  CMD_NONE, CMD_IDLE, CMD_LISTEN, CMD_THINK, CMD_SPEAK,
  CMD_STATE, CMD_BATT, CMD_INFO, CMD_VERSION, CMD_BUFFERS, CMD_HELP,
  CMD_RECORD, CMD_PLAY, CMD_VU, CMD_AUDIO,
  CMD_WIFI, CMD_IP, CMD_HTTP, CMD_PING, CMD_POST, CMD_NET,   // S3 network
  CMD_SM,          // S5 state-machine dump
  CMD_API, CMD_KEY, CMD_APISTT, CMD_APICHAT, CMD_APITTS,  // S6 AI config
  CMD_CHATMODEL, CMD_STTMODEL, CMD_TTSMODEL, CMD_VOICE, CMD_CHAT,  // AI models + test
  CMD_STTPROV, CMD_STTREGION,  // native STT provider switch (azure/gcp region)
  CMD_TTSHINT, CMD_VOLUME,  // (v1.14.0) TTS delivery direction + codec output gain
  CMD_MODEL, CMD_ASK,        // Phase 2 Models: registry tier select (model <name>) + one-shot ask
  CMD_FACE,           // (v1.20.0) face skin select: face <dot|retro|ring|anki|tamagotchi|bmo|aibo|eyes> (persists in NVS)
  CMD_LOG,           // dump the on-board log ring (last 48 lines, newest first)
  CMD_UNKNOWN
};
CliCommand cliParse(const char* line);
