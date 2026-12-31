// The ONE definition of everything that crosses the network. Change it here, bump
// BRIGNET_VERSION, and rebuild every device.
#pragma once
#include <stdint.h>

#define BRIGNET_VERSION    2
#define BRIGNET_PORT       3333
#define NET_STATION_COUNT  9
#define NET_IO_COUNT       4
#define ACTIVITY_TEXT_LEN  120

typedef uint32_t uniqueId_t;
typedef uint16_t fireTimer_t;

typedef enum {
  MSG_TYPE_FIRE_STATION_STATUS,
  MSG_TYPE_FIRE_COMMAND_ACK,
  MSG_TYPE_FIRE_STATUS_REQUEST,
  MSG_TYPE_FIRE_STATUS_ACK,
  MSG_TYPE_FIRE_COMMAND_STATION,
  MSG_TYPE_DTTM,
  MSG_TYPE_POWER,
  MSG_TYPE_HOSTINFO,
  MSG_TYPE_ACTIVITY,
  MSG_TYPE_BUZZER,
  MSG_TYPE_RESET,
  MSG_TYPE_ENGINE,
  MSG_TYPE_ENGINE_UPDATE,
  MSG_TYPE_FIRE_DISPLAY_STATUS,    // controller -> displays
  MSG_TYPE_FIRE_DISPLAY_COMMAND,   // display -> controller
  MSG_TYPE_ACK
} msgType_t;

typedef enum { DTTM_SOURCE_CLOCK_MASTER, DTTM_SOURCE_NTP, DTTM_SOURCE_GPS, DTTM_SOURCE_NMEA } dttmSource_t;
typedef enum { TZ_GMT, TZ_EST, TZ_AST, TZ_NST, TZ_NONE } tzIdx_t;
typedef enum { BUZZER_ON, BUZZER_OFF } buzzerState_t;
typedef enum { UPDATE_HOUR_METER_ENGINE, UPDATE_HOUR_METER_GENERATOR } configEngineDataAction_t;

typedef struct __attribute__((packed)) {
  bool         dttmValid;
  int64_t      dttmGmt;
  tzIdx_t      tzIdx;
  bool         dst;
  dttmSource_t dttmSource;
} msgDttm_t;

typedef struct __attribute__((packed)) {
  bool     systemCcgxRelay;
  bool     systemCcgxRelayValid;
  float    systemBatteryVoltage;
  bool     systemBatteryVoltageValid;
  float    systemBatteryCurrent;
  bool     systemBatteryCurrentValid;
  float    systemBatterySoC;
  bool     systemBatterySoCValid;
  uint32_t systemBatteryTimeToGo;
  bool     systemBatteryTimeToGoValid;
  uint16_t systemChargerPower;
  bool     systemChargerPowerValid;
  int16_t  systemDcSystemPower;
  bool     systemDcSystemPowerValid;
  float    batteryBatteryTemperature;
  bool     batteryBatteryTemperatureValid;
  bool     batteryLowVoltageAlarm;
  bool     batteryLowVoltageAlarmValid;
  bool     batteryHighVoltageAlarm;
  bool     batteryHighVoltageAlarmValid;
  bool     batteryLowSoCAlarm;
  bool     batteryLowSoCAlarmValid;
  bool     batteryLowTemperatureAlarm;
  bool     batteryLowTemperatureAlarmValid;
  bool     batteryHighTemperatureAlarm;
  bool     batteryHighTemperatureAlarmValid;
  uint32_t batteryTimeToGo;
  bool     batteryTimeToGoValid;
  float    chargerOutput1Current;
  bool     chargerOutput1CurrentValid;
  float    chargerOutput1Temperature;
  bool     chargerOutput1TemperatureValid;
  float    chargerAcCurrent;
  bool     chargerAcCurrentValid;
  float    chargerAcCurrentLimit;
  bool     chargerAcCurrentLimitValid;
  uint8_t  chargerMode;
  bool     chargerModeValid;
  uint8_t  chargerState;
  bool     chargerStateValid;
  uint8_t  chargerErrorCode;
  bool     chargerErrorCodeValid;
  bool     chargerRelayOnCharger;
  bool     chargerRelayOnChargerValid;
  bool     chargerLowVoltageAlarm;
  bool     chargerLowVoltageAlarmValid;
  bool     chargerHighVoltageAlarm;
  bool     chargerHighVoltageAlarmValid;
  bool     active;
  bool     activeBattery;
  bool     activeCharger;
} msgPower_t;

typedef char activityText_t[ACTIVITY_TEXT_LEN];

typedef struct __attribute__((packed)) {
  int64_t        activityTimeGmt;
  activityText_t activityText;
} msgActivity_t;

typedef struct __attribute__((packed)) { buzzerState_t buzzerState; } msgBuzzer_t;
typedef struct __attribute__((packed)) { bool resetController; } msgReset_t;

typedef struct __attribute__((packed)) {
  char    ipStr[16];
  int32_t rssi;
  char    macStr[18];
  char    hostName[32];
} msgHostInfo_t;

typedef struct __attribute__((packed)) {
  bool     enginePower;
  bool     engineOn;
  bool     engineChargeWarning;
  float    engineOilPressure;
  float    engineWaterTemperature;
  bool     engineOilPressureLow;
  bool     engineWaterTemperatureHigh;
  uint16_t engineTachometer;
  float    engineHourMeter;
  bool     generatorPower;
  bool     generatorOn;
  bool     generatorWarning;
  float    generatorOilPressure;
  float    generatorWaterTemperature;
  float    generatorHourMeter;
} msgEngine_t;

typedef struct __attribute__((packed)) {
  configEngineDataAction_t action;
  float                    engineHourMeter;
  float                    generatorHourMeter;
} msgEngineUpd_t;

typedef struct __attribute__((packed)) {
  bool        stationInstalled[NET_STATION_COUNT];
  int32_t     stationType[NET_STATION_COUNT];        // stationType_t
  bool        stationSynced[NET_STATION_COUNT];
  bool        stationSmokeInstalled[NET_STATION_COUNT];
  bool        stationCoInstalled[NET_STATION_COUNT];
  bool        stationHeatInstalled[NET_STATION_COUNT];
  bool        stationSmokeAlarm[NET_STATION_COUNT];
  bool        stationSmokeFault[NET_STATION_COUNT];
  bool        stationCoAlarm[NET_STATION_COUNT];
  bool        stationCoFault[NET_STATION_COUNT];
  bool        stationHeatAlarm[NET_STATION_COUNT];
  bool        stationSilenced[NET_STATION_COUNT];
  bool        stationVerify[NET_STATION_COUNT];
  bool        silenceTimerActive;
  fireTimer_t silenceTimer;
  bool        autoVerifyTimerActive;
  fireTimer_t autoVerifyTimer;
  bool        alarmTimerActive;
  fireTimer_t alarmTimer;
  float       current3v;
  float       current5v;
  float       current12v;
  bool        powerPrimary;
  bool        powerAlternate;
  bool        stationEnvSensorInstalled[NET_STATION_COUNT];
  bool        stationEnvReadingValid[NET_STATION_COUNT];
  float       stationEnvTemperature[NET_STATION_COUNT];
  float       stationEnvHumidity[NET_STATION_COUNT];
  uniqueId_t  newFault;
  uniqueId_t  newAlarm;
  uniqueId_t  newSilence;
  uniqueId_t  newVerify;
  bool        noFault;
  bool        noAlarm;
  uint16_t    ioMode[NET_IO_COUNT];
  bool        autoVerifySmokeEnabled;
  bool        stationInitiatedSilence;
  bool        alarmAllFire;
  bool        alarmAllCo;
  uint16_t    alarmTimeout;
  uint16_t    silenceDuration;
  uint16_t    autoVerifySilenceDuration;
  uint16_t    autoVerifyDuration;
} msgCtrlToDisp_t;

typedef struct __attribute__((packed)) {
  bool     alarmTestPressed;
  bool     silencePressed;
  bool     resetSmokePressed;
  bool     resetCoPressed;
  bool     configChanged;
  uint16_t ioMode[NET_IO_COUNT];
  bool     autoVerifySmokeEnabled;
  bool     stationInitiatedSilence;
  bool     alarmAllFire;
  bool     alarmAllCo;
} msgDispToCtrl_t;

typedef struct __attribute__((packed)) { uint32_t seq; } msgAck_t;

// In memory form. Only msgType's own member goes on the wire, so adding or resizing
// one message cannot change the length of any other.
typedef struct __attribute__((packed)) {
  msgType_t msgType;
  union {
    msgDttm_t       msgDttm;
    msgPower_t      msgPower;
    msgHostInfo_t   msgHostInfo;
    msgActivity_t   msgActivity;
    msgBuzzer_t     msgBuzzer;
    msgReset_t      msgReset;
    msgEngine_t     msgEngine;
    msgEngineUpd_t  msgEngineUpd;
    msgCtrlToDisp_t msgCtrlToDisp;
    msgDispToCtrl_t msgDispToCtrl;
    msgAck_t        msgAck;
  };
} msgData_t;

static_assert(sizeof(msgType_t)       == 4, "enum size");
static_assert(sizeof(msgPower_t)      == 83, "msgPower_t layout changed: bump BRIGNET_VERSION");
static_assert(sizeof(msgActivity_t)   == 128, "msgActivity_t layout changed: bump BRIGNET_VERSION");
static_assert(sizeof(msgCtrlToDisp_t) == 295, "msgCtrlToDisp_t layout changed: bump BRIGNET_VERSION");
static_assert(sizeof(msgDispToCtrl_t) == 17, "msgDispToCtrl_t layout changed: bump BRIGNET_VERSION");
