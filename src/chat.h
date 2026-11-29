#pragma once

// Chat-line role classification for the S4 UI shell. Pure, Arduino-free,
// host-testable. The transcript ring stores plain text lines; this module
// decides how each line is presented in the chat area (and later in S6 how
// STT/LLM text lines are tagged).

enum ChatRole {
  CHAT_ROLE_SYSTEM,     // status/debug line, drawn grey
  CHAT_ROLE_USER,       // the user's question (S6 STT text, tag "U: ...")
  CHAT_ROLE_ASSISTANT   // the assistant's reply (S3 "reply"/"server ..." lines)
};

// Classify a transcript line by its leading tag or content:
//   "U:" / "user:"              -> USER
//   "A:" / "assistant:"         -> ASSISTANT
//   starts with "reply"/"server"-> ASSISTANT
//   anything else (or NULL/empty) -> SYSTEM
ChatRole chatClassify(const char* line);

// Short human name for a role ("system" / "user" / "assistant").
const char* chatRoleName(ChatRole role);
