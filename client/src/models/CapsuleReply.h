#pragma once

#include <QString>

struct CapsuleReply {
  QString body;
  QString moodEmoji;
  QString createdAt;
  int revision = 0;
};
