#pragma once

#include <Arduino.h>
#include <SparkFun_u-blox_GNSS_v4.h>

#include "Telemetry.h"

class GnssDriver {
 public:
  GnssDriver();

  void begin();
  void update();
  bool readLocation(LocationSample& sample);
  const char* protocol() const;
  uint32_t charsProcessed() const;
  uint32_t nmeaMessages() const;
  uint32_t ubxFrames() const;

 private:
  void updateUbxLocation();
  void updateNmeaGga();
  void updateNmeaRmc();

  HardwareSerial serial_;
  SFE_UBLOX_GNSS_SERIAL receiver_;
  const char* protocol_ = "Detecting";
  uint32_t charsProcessed_ = 0;
  uint32_t nmeaMessages_ = 0;
  uint32_t ubxFrameCount_ = 0;
  uint32_t lastUpdateMs_ = 0;
  bool hasFix_ = false;
  String gnssTime_;
  double latitude_ = 0;
  double longitude_ = 0;
  double altitudeM_ = 0;
  double speedKmh_ = 0;
};
