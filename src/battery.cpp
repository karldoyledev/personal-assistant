#include "battery.h"

int batteryPercent(float volt) {
  if (volt <= 3.0f) return 0;
  if (volt >= 4.2f) return 100;
  return (int)((volt - 3.0f) / (4.2f - 3.0f) * 100.0f + 0.5f);
}
