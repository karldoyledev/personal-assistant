#pragma once
// Pure battery-gauge mapping (Ch.5): volts -> linear charge percent.
// 3.0 V = 0 %, 4.2 V = 100 %, clamped. No Arduino dependencies so this
// module is host-testable.
int batteryPercent(float volt);
