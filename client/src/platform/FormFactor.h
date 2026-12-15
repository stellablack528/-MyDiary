#pragma once

#include <QCoreApplication>

namespace FormFactor {
inline bool compact() {
#ifdef Q_OS_ANDROID
  return true;
#else
  return qEnvironmentVariableIntValue("SOUL_HARBOR_MOBILE_PREVIEW") == 1;
#endif
}
}
