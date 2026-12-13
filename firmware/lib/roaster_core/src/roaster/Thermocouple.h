// K-type thermocouple math (NIST ITS-90 polynomials) for ADCs that read the raw voltage (the LITE board's ADS1118).
#pragma once

namespace roaster::ktype {

// Thermocouple voltage (mV) of a K-type junction at tempC (0..1372 C) referenced to 0 C.
double millivolts(double tempC);
// Temperature (C, 0..500) for a voltage (mV) referenced to 0 C.
double celsius(double mv);
// Hot junction temperature from the measured voltage (mV) and the cold-junction temperature (C).
inline double hotJunction(double measuredMv, double coldC) { return celsius(measuredMv + millivolts(coldC)); }

}  // namespace roaster::ktype
