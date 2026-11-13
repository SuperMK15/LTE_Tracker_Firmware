#include "GnssDriver.h"

#include <math.h>

#include "BoardConfig.h"

namespace {
bool isValidDate(int year, int month, int day) {
  if (month < 1 || month > 12 || day < 1) {
    return false;
  }

  const bool leapYear =
      (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
  const int daysInMonth[] = {31, leapYear ? 29 : 28, 31, 30, 31, 30,
                             31, 31, 30, 31, 30, 31};
  return day <= daysInMonth[month - 1];
}

bool isValidTime(int hour, int minute, int second) {
  return hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59 &&
         second >= 0 && second <= 60;
}

double parseCoordinate(const String& value, const String& hemisphere) {
  const double nmeaValue = value.toDouble();
  const double degrees = floor(nmeaValue / 100.0);
  double coordinate = degrees + (nmeaValue - degrees * 100.0) / 60.0;
  if (hemisphere == "S" || hemisphere == "W") {
    coordinate = -coordinate;
  }
  return coordinate;
}

bool parseNmeaTime(const String& value, int& hour, int& minute, int& second) {
  if (value.length() < 6) {
    return false;
  }
  hour = value.substring(0, 2).toInt();
  minute = value.substring(2, 4).toInt();
  second = value.substring(4, 6).toInt();
  return isValidTime(hour, minute, second);
}

bool parseNmeaDate(const String& value, int& year, int& month, int& day) {
  if (value.length() < 6) {
    return false;
  }
  day = value.substring(0, 2).toInt();
  month = value.substring(2, 4).toInt();
  year = 2000 + value.substring(4, 6).toInt();
  return isValidDate(year, month, day);
}

String makeTimestamp(int year, int month, int day, int hour, int minute,
                     int second) {
  char timestamp[21];
  snprintf(timestamp, sizeof(timestamp), "%04d-%02d-%02dT%02d:%02d:%02dZ",
           year, month, day, hour, minute, second);
  return timestamp;
}
}  // namespace

GnssDriver::GnssDriver() : serial_(0) {}

void GnssDriver::begin() {
  serial_.begin(BoardConfig::GPS_BAUD, SERIAL_8N1, BoardConfig::GPS_RX,
                BoardConfig::GPS_TX);
  receiver_.begin(serial_, 0, true);

  // The receiver may already be configured for either protocol. Mark the
  // periodic messages as automatic without changing its saved configuration.
  receiver_.assumeAutoUBX(UBX_CLASS_NAV, UBX_NAV_PVT, true, true);
  receiver_.assumeAutoNMEA("GGA", true, true);
  receiver_.assumeAutoNMEA("RMC", true, true);
  Serial.println("Holybro M10 UART GNSS started with NMEA/UBX auto-detection.");
}

void GnssDriver::update() {
  charsProcessed_ += serial_.available();
  receiver_.checkUblox();

  if (receiver_.getNAVPVT(0)) {
    updateUbxLocation();
  }
  if (receiver_.getNMEA("GGA", 0)) {
    updateNmeaGga();
  }
  if (receiver_.getNMEA("RMC", 0)) {
    updateNmeaRmc();
  }
}

bool GnssDriver::readLocation(LocationSample& sample) {
  sample.hasFix = hasFix_ && millis() - lastUpdateMs_ <= 2500;
  sample.gnssTime = gnssTime_;
  if (!sample.hasFix) {
    return true;
  }

  sample.latitude = latitude_;
  sample.longitude = longitude_;
  sample.altitudeM = altitudeM_;
  sample.speedKmh = speedKmh_;
  return true;
}

const char* GnssDriver::protocol() const { return protocol_; }

uint32_t GnssDriver::charsProcessed() const { return charsProcessed_; }

uint32_t GnssDriver::nmeaMessages() const { return nmeaMessages_; }

uint32_t GnssDriver::ubxFrames() const { return ubxFrameCount_; }

void GnssDriver::updateUbxLocation() {
  ++ubxFrameCount_;
  protocol_ = "UBX";
  hasFix_ = receiver_.getGnssFixOk() && !receiver_.getInvalidLlh();
  latitude_ = receiver_.getLatitude() / 10000000.0;
  longitude_ = receiver_.getLongitude() / 10000000.0;
  altitudeM_ = receiver_.getAltitude() / 1000.0;
  speedKmh_ = receiver_.getGroundSpeed() * 0.0036;

  if (receiver_.getDateValid() && receiver_.getTimeValid() &&
      isValidDate(receiver_.getYear(), receiver_.getMonth(),
                  receiver_.getDay()) &&
      isValidTime(receiver_.getHour(), receiver_.getMinute(),
                  receiver_.getSecond())) {
    gnssTime_ = makeTimestamp(
        receiver_.getYear(), receiver_.getMonth(), receiver_.getDay(),
        receiver_.getHour(), receiver_.getMinute(), receiver_.getSecond());
  }
  lastUpdateMs_ = millis();
}

void GnssDriver::updateNmeaGga() {
  sfe_string_t value;
  sfe_string_t latitude;
  sfe_string_t latitudeHemisphere;
  sfe_string_t longitude;
  sfe_string_t longitudeHemisphere;
  sfe_string_t quality;
  sfe_string_t altitude;
  sfe_string_t time;
  if (!receiver_.getNMEAfield("GGA", "lat", latitude) ||
      !receiver_.getNMEAfield("GGA", "NS", latitudeHemisphere) ||
      !receiver_.getNMEAfield("GGA", "lon", longitude) ||
      !receiver_.getNMEAfield("GGA", "EW", longitudeHemisphere) ||
      !receiver_.getNMEAfield("GGA", "quality", quality) ||
      !receiver_.getNMEAfield("GGA", "alt", altitude) ||
      !receiver_.getNMEAfield("GGA", "time", time)) {
    return;
  }

  ++nmeaMessages_;
  protocol_ = "NMEA";
  latitude_ = parseCoordinate(latitude, latitudeHemisphere);
  longitude_ = parseCoordinate(longitude, longitudeHemisphere);
  altitudeM_ = altitude.toDouble();
  hasFix_ = quality.toInt() > 0;

  int hour;
  int minute;
  int second;
  if (parseNmeaTime(time, hour, minute, second) && gnssTime_.length() >= 20) {
    gnssTime_ = makeTimestamp(gnssTime_.substring(0, 4).toInt(),
                              gnssTime_.substring(5, 7).toInt(),
                              gnssTime_.substring(8, 10).toInt(), hour, minute,
                              second);
  }
  lastUpdateMs_ = millis();
}

void GnssDriver::updateNmeaRmc() {
  sfe_string_t latitude;
  sfe_string_t latitudeHemisphere;
  sfe_string_t longitude;
  sfe_string_t longitudeHemisphere;
  sfe_string_t status;
  sfe_string_t speed;
  sfe_string_t time;
  sfe_string_t date;
  if (!receiver_.getNMEAfield("RMC", "lat", latitude) ||
      !receiver_.getNMEAfield("RMC", "NS", latitudeHemisphere) ||
      !receiver_.getNMEAfield("RMC", "lon", longitude) ||
      !receiver_.getNMEAfield("RMC", "EW", longitudeHemisphere) ||
      !receiver_.getNMEAfield("RMC", "status", status) ||
      !receiver_.getNMEAfield("RMC", "spd", speed) ||
      !receiver_.getNMEAfield("RMC", "time", time) ||
      !receiver_.getNMEAfield("RMC", "date", date)) {
    return;
  }

  ++nmeaMessages_;
  protocol_ = "NMEA";
  latitude_ = parseCoordinate(latitude, latitudeHemisphere);
  longitude_ = parseCoordinate(longitude, longitudeHemisphere);
  speedKmh_ = speed.toDouble() * 1.852;
  hasFix_ = status == "A";

  int hour;
  int minute;
  int second;
  int year;
  int month;
  int day;
  if (parseNmeaTime(time, hour, minute, second) &&
      parseNmeaDate(date, year, month, day)) {
    gnssTime_ = makeTimestamp(year, month, day, hour, minute, second);
  }
  lastUpdateMs_ = millis();
}
