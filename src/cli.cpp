#include "cli.h"
#include <cctype>
#include <cstring>

CliCommand cliParse(const char* line) {
  if (!line) return CMD_NONE;
  char buf[24];
  size_t i = 0;
  // Parse the first whitespace-separated token only, so argument-bearing
  // commands ("http <url>", "post <url>") still resolve to their command.
  while (line[i] && i < sizeof(buf) - 1 && line[i] != ' ' && line[i] != '\t') {
    buf[i] = (char)tolower((unsigned char)line[i]);
    i++;
  }
  buf[i] = '\0';

  if (strcmp(buf, "idle") == 0)   return CMD_IDLE;
  if (strcmp(buf, "listen") == 0) return CMD_LISTEN;
  if (strcmp(buf, "think") == 0)  return CMD_THINK;
  if (strcmp(buf, "speak") == 0)  return CMD_SPEAK;
  if (strcmp(buf, "state") == 0)  return CMD_STATE;
  if (strcmp(buf, "batt") == 0)   return CMD_BATT;
  if (strcmp(buf, "info") == 0)   return CMD_INFO;
  if (strcmp(buf, "version") == 0) return CMD_VERSION;
  if (strcmp(buf, "buffers") == 0) return CMD_BUFFERS;
  if (strcmp(buf, "help") == 0)   return CMD_HELP;
  if (strcmp(buf, "record") == 0) return CMD_RECORD;
  if (strcmp(buf, "play") == 0)   return CMD_PLAY;
  if (strcmp(buf, "vu") == 0)     return CMD_VU;
  if (strcmp(buf, "audio") == 0)  return CMD_AUDIO;
  if (strcmp(buf, "wifi") == 0)   return CMD_WIFI;
  if (strcmp(buf, "ip") == 0)     return CMD_IP;
  if (strcmp(buf, "http") == 0)   return CMD_HTTP;
  if (strcmp(buf, "ping") == 0)   return CMD_PING;
  if (strcmp(buf, "post") == 0)   return CMD_POST;
  if (strcmp(buf, "net") == 0)    return CMD_NET;
  if (strcmp(buf, "sm") == 0)     return CMD_SM;
  if (strcmp(buf, "api") == 0)    return CMD_API;
  if (strcmp(buf, "key") == 0)    return CMD_KEY;
  if (strcmp(buf, "apistt") == 0)  return CMD_APISTT;
  if (strcmp(buf, "apichat") == 0) return CMD_APICHAT;
  if (strcmp(buf, "apitts") == 0)  return CMD_APITTS;
  if (strcmp(buf, "chatmodel") == 0) return CMD_CHATMODEL;
  if (strcmp(buf, "sttmodel") == 0) return CMD_STTMODEL;
  if (strcmp(buf, "ttsmodel") == 0) return CMD_TTSMODEL;
  if (strcmp(buf, "voice") == 0)    return CMD_VOICE;
  if (strcmp(buf, "chat") == 0)     return CMD_CHAT;
  if (strcmp(buf, "model") == 0)    return CMD_MODEL;
  if (strcmp(buf, "ask") == 0)      return CMD_ASK;
  if (strcmp(buf, "face") == 0)     return CMD_FACE;   // (v1.16.0) skin select
  if (strcmp(buf, "sttprov") == 0)  return CMD_STTPROV;
  if (strcmp(buf, "sttregion") == 0) return CMD_STTREGION;
  if (strcmp(buf, "ttshint") == 0)  return CMD_TTSHINT;
  if (strcmp(buf, "volume") == 0)   return CMD_VOLUME;
  if (strcmp(buf, "log") == 0)      return CMD_LOG;
  return CMD_UNKNOWN;
}
