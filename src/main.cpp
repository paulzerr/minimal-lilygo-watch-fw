#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <Preferences.h>
#include <SPI.h>
#include <Wire.h>
#include <cstdio>
#include <cstring>

#include "user_config.h"

namespace {

constexpr uint8_t PMU_ADDR = 0x34;

constexpr int PMU_SDA = 10;
constexpr int PMU_SCL = 11;
constexpr int PMU_INT = 21;

constexpr int TFT_MOSI = 13;
constexpr int TFT_SCLK = 18;
constexpr int TFT_CS = 12;
constexpr int TFT_DC = 38;
constexpr int TFT_BL = 45;

constexpr uint16_t TFT_WIDTH = 240;
constexpr uint16_t TFT_HEIGHT = 240;

constexpr char BLE_DEVICE_NAME[] = "LilyWatch";
constexpr char BLE_SERVICE_UUID[] = "f9c0f6d0-3fdd-4ebf-a4e6-97f2e57b2811";
constexpr char BLE_VIBE_CHAR_UUID[] = "5e98b6ae-586f-4891-b4a5-389f5b012718";
constexpr char BLE_LOG_CTRL_CHAR_UUID[] = "b3a72113-c485-4dd1-9ae9-a43f6d6f0c69";
constexpr char BLE_LOG_DATA_CHAR_UUID[] = "67303a8d-e976-42ab-8bd5-61a4171c6a5d";

constexpr uint8_t AXP_STATUS1 = 0x00;
constexpr uint8_t AXP_IC_TYPE = 0x03;
constexpr uint8_t AXP_ADC_CHANNEL_CTRL = 0x30;
constexpr uint8_t AXP_ADC_RESULT0 = 0x34;
constexpr uint8_t AXP_ADC_RESULT1 = 0x35;
constexpr uint8_t AXP_LDO_ONOFF_CTRL0 = 0x90;
constexpr uint8_t AXP_LDO_VOL1_CTRL = 0x93;  // ALDO2
constexpr uint8_t AXP_LDO_VOL2_CTRL = 0x94;  // ALDO3
constexpr uint8_t AXP_LDO_VOL5_CTRL = 0x97;  // BLDO2
constexpr uint8_t AXP_BAT_DET_CTRL = 0x68;
constexpr uint8_t AXP_INTEN2 = 0x41;
constexpr uint8_t AXP_INTSTS1 = 0x48;
constexpr uint8_t AXP_INTSTS2 = 0x49;
constexpr uint8_t AXP_INTSTS3 = 0x4A;

constexpr uint8_t AXP_CHIP_ID_2101 = 0x4A;
constexpr uint8_t AXP_ALDO2_EN_BIT = (1u << 1);
constexpr uint8_t AXP_ALDO3_EN_BIT = (1u << 2);
constexpr uint8_t AXP_BLDO2_EN_BIT = (1u << 5);
constexpr uint8_t AXP_PKEY_LONG_BIT = (1u << 2);
constexpr uint8_t AXP_PKEY_SHORT_BIT = (1u << 3);

constexpr uint8_t DRV2605_ADDR = 0x5A;
constexpr uint8_t DRV2605_REG_STATUS = 0x00;
constexpr uint8_t DRV2605_REG_MODE = 0x01;
constexpr uint8_t DRV2605_REG_RTPIN = 0x02;
constexpr uint8_t DRV2605_REG_LIBRARY = 0x03;
constexpr uint8_t DRV2605_REG_WAVESEQ1 = 0x04;
constexpr uint8_t DRV2605_REG_WAVESEQ2 = 0x05;
constexpr uint8_t DRV2605_REG_GO = 0x0C;
constexpr uint8_t DRV2605_REG_OVERDRIVE = 0x0D;
constexpr uint8_t DRV2605_REG_SUSTAINPOS = 0x0E;
constexpr uint8_t DRV2605_REG_SUSTAINNEG = 0x0F;
constexpr uint8_t DRV2605_REG_BREAK = 0x10;
constexpr uint8_t DRV2605_REG_AUDIOMAX = 0x13;
constexpr uint8_t DRV2605_REG_FEEDBACK = 0x1A;
constexpr uint8_t DRV2605_REG_CONTROL3 = 0x1D;
constexpr uint8_t DRV2605_MODE_INTTRIG = 0x00;
constexpr uint8_t DRV2605_MODE_REALTIME = 0x05;
constexpr uint8_t DRV2605_CHIP_ID_2604 = 0x03;
constexpr uint8_t DRV2605_CHIP_ID_2605 = 0x04;
constexpr uint8_t DRV2605_CHIP_ID_2604L = 0x06;
constexpr uint8_t DRV2605_CHIP_ID_2605L = 0x07;
constexpr uint8_t DRV2605_RTP_STRENGTH = 0x7F;

constexpr uint8_t ST7789_SWRESET = 0x01;
constexpr uint8_t ST7789_SLPOUT = 0x11;
constexpr uint8_t ST7789_COLMOD = 0x3A;
constexpr uint8_t ST7789_MADCTL = 0x36;
constexpr uint8_t ST7789_INVON = 0x21;
constexpr uint8_t ST7789_NORON = 0x13;
constexpr uint8_t ST7789_DISPON = 0x29;
constexpr uint8_t ST7789_CASET = 0x2A;
constexpr uint8_t ST7789_RASET = 0x2B;
constexpr uint8_t ST7789_RAMWR = 0x2C;

SPISettings tftSpiSettings(40000000, MSBFIRST, SPI_MODE0);
bool drvReady = false;
volatile uint32_t pendingVibrationMs = 0;

constexpr uint16_t BATTERY_LOG_CAPACITY = 2048;
constexpr uint8_t BATTERY_LOG_CTRL_BEGIN_EXPORT = 0x01;
constexpr uint8_t BATTERY_LOG_CTRL_CLEAR = 0x02;
constexpr uint8_t BATTERY_LOG_PACKET_DATA = 0x00;
constexpr uint8_t BATTERY_LOG_PACKET_END = 0x01;
constexpr size_t BATTERY_LOG_RECORD_BYTES = 6;
constexpr char BATTERY_LOG_PREF_NAMESPACE[] = "batterylog";
constexpr char BATTERY_LOG_PREF_KEY[] = "state";
constexpr uint32_t BATTERY_LOG_STATE_MAGIC = 0x424C4F47;
constexpr uint16_t BATTERY_LOG_STATE_VERSION = 1;

struct BatteryLogEntry {
  uint32_t uptimeSeconds;
  uint16_t batteryMillivolts;
};

struct __attribute__((packed)) PersistedBatteryLogEntry {
  uint32_t uptimeSeconds;
  uint16_t batteryMillivolts;
};

struct PersistedBatteryLogState {
  uint32_t magic;
  uint16_t version;
  uint16_t head;
  uint16_t count;
  uint16_t reserved;
  PersistedBatteryLogEntry entries[BATTERY_LOG_CAPACITY];
};

static_assert(sizeof(PersistedBatteryLogEntry) == BATTERY_LOG_RECORD_BYTES,
              "Persisted battery log entry must remain 6 bytes.");

BatteryLogEntry batteryLog[BATTERY_LOG_CAPACITY];
PersistedBatteryLogState persistedBatteryLogState = {};
uint16_t batteryLogHead = 0;
uint16_t batteryLogCount = 0;
uint16_t batteryLogExportCursor = 0;
uint16_t batteryLogExportSnapshotCount = 0;
uint32_t nextBatteryLogDueMs = 0;
uint32_t nextBatteryPersistDueMs = 0;
bool batteryLogDirty = false;
Preferences batteryLogPrefs;
bool batteryLogStorageReady = false;

uint16_t batteryLogStartIndex() {
  return static_cast<uint16_t>(
      (batteryLogHead + BATTERY_LOG_CAPACITY - batteryLogCount) % BATTERY_LOG_CAPACITY);
}

BatteryLogEntry batteryLogEntryAt(uint16_t orderedIndex) {
  const uint16_t idx = static_cast<uint16_t>(
      (batteryLogStartIndex() + orderedIndex) % BATTERY_LOG_CAPACITY);
  return batteryLog[idx];
}

void batteryLogAppend(uint32_t uptimeSeconds, uint16_t batteryMillivolts) {
  batteryLog[batteryLogHead] = {uptimeSeconds, batteryMillivolts};
  batteryLogHead = static_cast<uint16_t>((batteryLogHead + 1) % BATTERY_LOG_CAPACITY);
  if (batteryLogCount < BATTERY_LOG_CAPACITY) {
    batteryLogCount++;
  }
  batteryLogDirty = true;
}

void batteryLogPrepareExport() {
  batteryLogExportCursor = 0;
  batteryLogExportSnapshotCount = batteryLogCount;
}

void batteryLogClear() {
  batteryLogHead = 0;
  batteryLogCount = 0;
  batteryLogExportCursor = 0;
  batteryLogExportSnapshotCount = 0;
  batteryLogDirty = true;
}

bool batteryLogRestoreFromStorage() {
  if (!batteryLogStorageReady) {
    return false;
  }

  const size_t expectedBytes = sizeof(persistedBatteryLogState);
  if (batteryLogPrefs.getBytesLength(BATTERY_LOG_PREF_KEY) != expectedBytes) {
    return false;
  }

  const size_t readBytes = batteryLogPrefs.getBytes(BATTERY_LOG_PREF_KEY, &persistedBatteryLogState,
                                                    expectedBytes);
  if (readBytes != expectedBytes) {
    return false;
  }

  if (persistedBatteryLogState.magic != BATTERY_LOG_STATE_MAGIC ||
      persistedBatteryLogState.version != BATTERY_LOG_STATE_VERSION ||
      persistedBatteryLogState.head >= BATTERY_LOG_CAPACITY ||
      persistedBatteryLogState.count > BATTERY_LOG_CAPACITY) {
    return false;
  }

  for (uint16_t i = 0; i < BATTERY_LOG_CAPACITY; ++i) {
    batteryLog[i].uptimeSeconds = persistedBatteryLogState.entries[i].uptimeSeconds;
    batteryLog[i].batteryMillivolts = persistedBatteryLogState.entries[i].batteryMillivolts;
  }
  batteryLogHead = persistedBatteryLogState.head;
  batteryLogCount = persistedBatteryLogState.count;
  batteryLogExportCursor = 0;
  batteryLogExportSnapshotCount = batteryLogCount;
  batteryLogDirty = false;
  return true;
}

bool batteryLogPersistIfDirty() {
  if (!batteryLogDirty || !batteryLogStorageReady) {
    return false;
  }

  persistedBatteryLogState.magic = BATTERY_LOG_STATE_MAGIC;
  persistedBatteryLogState.version = BATTERY_LOG_STATE_VERSION;
  persistedBatteryLogState.head = batteryLogHead;
  persistedBatteryLogState.count = batteryLogCount;
  persistedBatteryLogState.reserved = 0;
  for (uint16_t i = 0; i < BATTERY_LOG_CAPACITY; ++i) {
    persistedBatteryLogState.entries[i].uptimeSeconds = batteryLog[i].uptimeSeconds;
    persistedBatteryLogState.entries[i].batteryMillivolts = batteryLog[i].batteryMillivolts;
  }

  const size_t expectedBytes = sizeof(persistedBatteryLogState);
  const size_t writtenBytes =
      batteryLogPrefs.putBytes(BATTERY_LOG_PREF_KEY, &persistedBatteryLogState, expectedBytes);
  if (writtenBytes != expectedBytes) {
    return false;
  }

  batteryLogDirty = false;
  return true;
}

size_t buildBatteryLogPacket(uint8_t *out, size_t outCapacity) {
  if (outCapacity < 2) {
    return 0;
  }

  const uint16_t remaining = (batteryLogExportSnapshotCount > batteryLogExportCursor)
                                 ? static_cast<uint16_t>(batteryLogExportSnapshotCount -
                                                         batteryLogExportCursor)
                                 : 0;
  if (remaining == 0) {
    out[0] = BATTERY_LOG_PACKET_END;
    out[1] = 0;
    return 2;
  }

  const size_t maxRecords = (outCapacity - 2) / BATTERY_LOG_RECORD_BYTES;
  if (maxRecords == 0) {
    out[0] = BATTERY_LOG_PACKET_END;
    out[1] = 0;
    return 2;
  }

  const size_t recordsToSend = (remaining < maxRecords) ? remaining : maxRecords;
  out[0] = BATTERY_LOG_PACKET_DATA;
  out[1] = static_cast<uint8_t>(recordsToSend);

  size_t writeOffset = 2;
  for (size_t i = 0; i < recordsToSend; ++i) {
    const BatteryLogEntry entry = batteryLogEntryAt(
        static_cast<uint16_t>(batteryLogExportCursor + i));
    out[writeOffset + 0] = static_cast<uint8_t>(entry.uptimeSeconds & 0xFF);
    out[writeOffset + 1] = static_cast<uint8_t>((entry.uptimeSeconds >> 8) & 0xFF);
    out[writeOffset + 2] = static_cast<uint8_t>((entry.uptimeSeconds >> 16) & 0xFF);
    out[writeOffset + 3] = static_cast<uint8_t>((entry.uptimeSeconds >> 24) & 0xFF);
    out[writeOffset + 4] = static_cast<uint8_t>(entry.batteryMillivolts & 0xFF);
    out[writeOffset + 5] = static_cast<uint8_t>((entry.batteryMillivolts >> 8) & 0xFF);
    writeOffset += BATTERY_LOG_RECORD_BYTES;
  }

  batteryLogExportCursor = static_cast<uint16_t>(batteryLogExportCursor + recordsToSend);
  return writeOffset;
}

class VibeCommandCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *characteristic) override {
    std::string value = characteristic->getValue();
    if (value.empty()) {
      return;
    }
    uint32_t ms = 0;
    const size_t len = (value.size() < 4) ? value.size() : 4;
    for (size_t i = 0; i < len; ++i) {
      ms |= static_cast<uint32_t>(static_cast<uint8_t>(value[i])) << (8 * i);
    }
    pendingVibrationMs = ms;
  }
};

class BatteryLogControlCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *characteristic) override {
    const std::string value = characteristic->getValue();
    if (value.empty()) {
      return;
    }
    const uint8_t command = static_cast<uint8_t>(value[0]);
    if (command == BATTERY_LOG_CTRL_BEGIN_EXPORT) {
      batteryLogPrepareExport();
    } else if (command == BATTERY_LOG_CTRL_CLEAR) {
      batteryLogClear();
      batteryLogPersistIfDirty();
    }
  }
};

class BatteryLogDataCallbacks : public BLECharacteristicCallbacks {
  void onRead(BLECharacteristic *characteristic) override {
    uint8_t packet[20];
    const size_t len = buildBatteryLogPacket(packet, sizeof(packet));
    characteristic->setValue(packet, len);
  }
};

class ServerCallbacks : public BLEServerCallbacks {
  void onDisconnect(BLEServer *server) override {
    (void)server;
    BLEDevice::startAdvertising();
  }
};

bool i2cWriteReg(uint8_t addr, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

int i2cReadReg(uint8_t addr, uint8_t reg) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return -1;
  }
  if (Wire.requestFrom(addr, static_cast<uint8_t>(1)) != 1) {
    return -1;
  }
  return Wire.read();
}

bool pmuWriteReg(uint8_t reg, uint8_t value) {
  return i2cWriteReg(PMU_ADDR, reg, value);
}

int pmuReadReg(uint8_t reg) {
  return i2cReadReg(PMU_ADDR, reg);
}

bool pmuUpdateBits(uint8_t reg, uint8_t mask, uint8_t value) {
  int current = pmuReadReg(reg);
  if (current < 0) {
    return false;
  }
  uint8_t next = (static_cast<uint8_t>(current) & ~mask) | (value & mask);
  return pmuWriteReg(reg, next);
}

void pmuClearIrq() {
  pmuWriteReg(AXP_INTSTS1, 0xFF);
  pmuWriteReg(AXP_INTSTS2, 0xFF);
  pmuWriteReg(AXP_INTSTS3, 0xFF);
}

bool pmuInit() {
  Wire.begin(PMU_SDA, PMU_SCL, 400000);

  int chipId = pmuReadReg(AXP_IC_TYPE);
  if (chipId != AXP_CHIP_ID_2101) {
    return false;
  }

  // 3300mV for ALDO2/ALDO3/BLDO2: (3300 - 500) / 100 = 28 (0x1C).
  if (!pmuUpdateBits(AXP_LDO_VOL1_CTRL, 0x1F, 0x1C)) {
    return false;
  }
  if (!pmuUpdateBits(AXP_LDO_VOL2_CTRL, 0x1F, 0x1C)) {
    return false;
  }
  if (!pmuUpdateBits(AXP_LDO_VOL5_CTRL, 0x1F, 0x1C)) {
    return false;
  }

  if (!pmuUpdateBits(AXP_LDO_ONOFF_CTRL0,
                     AXP_ALDO2_EN_BIT | AXP_ALDO3_EN_BIT | AXP_BLDO2_EN_BIT,
                     AXP_ALDO2_EN_BIT | AXP_ALDO3_EN_BIT | AXP_BLDO2_EN_BIT)) {
    return false;
  }

  if (!pmuUpdateBits(AXP_INTEN2, AXP_PKEY_LONG_BIT | AXP_PKEY_SHORT_BIT,
                     AXP_PKEY_LONG_BIT | AXP_PKEY_SHORT_BIT)) {
    return false;
  }
  if (!pmuUpdateBits(AXP_BAT_DET_CTRL, 0x01, 0x01)) {
    return false;
  }
  if (!pmuUpdateBits(AXP_ADC_CHANNEL_CTRL, 0x01, 0x01)) {
    return false;
  }

  pmuClearIrq();
  return true;
}

uint16_t pmuReadBatteryMillivolts() {
  const int status1 = pmuReadReg(AXP_STATUS1);
  if (status1 < 0 || (status1 & (1u << 3)) == 0) {
    return 0;
  }
  const int high = pmuReadReg(AXP_ADC_RESULT0);
  const int low = pmuReadReg(AXP_ADC_RESULT1);
  if (high < 0 || low < 0) {
    return 0;
  }
  return static_cast<uint16_t>(((static_cast<uint16_t>(high) & 0x1F) << 8) |
                               static_cast<uint16_t>(low));
}

bool pmuPowerButtonEvent() {
  if (digitalRead(PMU_INT) != LOW) {
    return false;
  }

  int irq2 = pmuReadReg(AXP_INTSTS2);
  pmuClearIrq();

  if (irq2 < 0) {
    return false;
  }

  return (irq2 & (AXP_PKEY_LONG_BIT | AXP_PKEY_SHORT_BIT)) != 0;
}

bool drvWriteReg(uint8_t reg, uint8_t value) {
  return i2cWriteReg(DRV2605_ADDR, reg, value);
}

int drvReadReg(uint8_t reg) {
  return i2cReadReg(DRV2605_ADDR, reg);
}

bool drvInit() {
  int status = drvReadReg(DRV2605_REG_STATUS);
  if (status < 0) {
    return false;
  }

  uint8_t chipId = static_cast<uint8_t>(status) >> 5;
  if (chipId != DRV2605_CHIP_ID_2604 && chipId != DRV2605_CHIP_ID_2605 &&
      chipId != DRV2605_CHIP_ID_2604L && chipId != DRV2605_CHIP_ID_2605L) {
    return false;
  }

  if (!drvWriteReg(DRV2605_REG_MODE, DRV2605_MODE_INTTRIG) ||
      !drvWriteReg(DRV2605_REG_RTPIN, 0x00) ||
      !drvWriteReg(DRV2605_REG_LIBRARY, 1) ||
      !drvWriteReg(DRV2605_REG_WAVESEQ1, 1) ||
      !drvWriteReg(DRV2605_REG_WAVESEQ2, 0) ||
      !drvWriteReg(DRV2605_REG_OVERDRIVE, 0) ||
      !drvWriteReg(DRV2605_REG_SUSTAINPOS, 0) ||
      !drvWriteReg(DRV2605_REG_SUSTAINNEG, 0) ||
      !drvWriteReg(DRV2605_REG_BREAK, 0) ||
      !drvWriteReg(DRV2605_REG_AUDIOMAX, 0x64) ||
      !drvWriteReg(DRV2605_REG_GO, 0x00)) {
    return false;
  }

  int feedback = drvReadReg(DRV2605_REG_FEEDBACK);
  if (feedback < 0) {
    return false;
  }
  if (!drvWriteReg(DRV2605_REG_FEEDBACK, static_cast<uint8_t>(feedback) & 0x7F)) {
    return false;
  }

  int control3 = drvReadReg(DRV2605_REG_CONTROL3);
  if (control3 < 0) {
    return false;
  }
  return drvWriteReg(DRV2605_REG_CONTROL3,
                     static_cast<uint8_t>(control3) | 0x20);
}

void vibratePulse(uint32_t durationMs) {
  if (!drvReady) {
    return;
  }

  drvWriteReg(DRV2605_REG_MODE, DRV2605_MODE_REALTIME);
  drvWriteReg(DRV2605_REG_RTPIN, DRV2605_RTP_STRENGTH);
  delay(durationMs);
  drvWriteReg(DRV2605_REG_RTPIN, 0x00);
  drvWriteReg(DRV2605_REG_MODE, DRV2605_MODE_INTTRIG);
}

void tftWriteCommand(uint8_t cmd) {
  SPI.beginTransaction(tftSpiSettings);
  digitalWrite(TFT_CS, LOW);
  digitalWrite(TFT_DC, LOW);
  SPI.transfer(cmd);
  digitalWrite(TFT_CS, HIGH);
  SPI.endTransaction();
}

void tftWriteData(const uint8_t *data, size_t len) {
  SPI.beginTransaction(tftSpiSettings);
  digitalWrite(TFT_CS, LOW);
  digitalWrite(TFT_DC, HIGH);
  for (size_t i = 0; i < len; ++i) {
    SPI.transfer(data[i]);
  }
  digitalWrite(TFT_CS, HIGH);
  SPI.endTransaction();
}

void tftSetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  uint8_t data[4];

  tftWriteCommand(ST7789_CASET);
  data[0] = x0 >> 8;
  data[1] = x0 & 0xFF;
  data[2] = x1 >> 8;
  data[3] = x1 & 0xFF;
  tftWriteData(data, sizeof(data));

  tftWriteCommand(ST7789_RASET);
  data[0] = y0 >> 8;
  data[1] = y0 & 0xFF;
  data[2] = y1 >> 8;
  data[3] = y1 & 0xFF;
  tftWriteData(data, sizeof(data));

  tftWriteCommand(ST7789_RAMWR);
}

void tftFillScreen(uint16_t color) {
  tftSetWindow(0, 0, TFT_WIDTH - 1, TFT_HEIGHT - 1);

  const uint8_t hi = color >> 8;
  const uint8_t lo = color & 0xFF;
  const uint32_t pixels = static_cast<uint32_t>(TFT_WIDTH) * TFT_HEIGHT;

  SPI.beginTransaction(tftSpiSettings);
  digitalWrite(TFT_CS, LOW);
  digitalWrite(TFT_DC, HIGH);
  for (uint32_t i = 0; i < pixels; ++i) {
    SPI.transfer(hi);
    SPI.transfer(lo);
  }
  digitalWrite(TFT_CS, HIGH);
  SPI.endTransaction();
}

void tftFillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
  if (w == 0 || h == 0 || x >= TFT_WIDTH || y >= TFT_HEIGHT) {
    return;
  }
  if (x + w > TFT_WIDTH) {
    w = static_cast<uint16_t>(TFT_WIDTH - x);
  }
  if (y + h > TFT_HEIGHT) {
    h = static_cast<uint16_t>(TFT_HEIGHT - y);
  }

  tftSetWindow(x, y, static_cast<uint16_t>(x + w - 1), static_cast<uint16_t>(y + h - 1));

  const uint8_t hi = color >> 8;
  const uint8_t lo = color & 0xFF;
  const uint32_t pixels = static_cast<uint32_t>(w) * h;

  SPI.beginTransaction(tftSpiSettings);
  digitalWrite(TFT_CS, LOW);
  digitalWrite(TFT_DC, HIGH);
  for (uint32_t i = 0; i < pixels; ++i) {
    SPI.transfer(hi);
    SPI.transfer(lo);
  }
  digitalWrite(TFT_CS, HIGH);
  SPI.endTransaction();
}

void batteryStatusGlyphRows(char c, uint8_t (&rows)[7]) {
  switch (c) {
    case '0': {
      const uint8_t g[7] = {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case '1': {
      const uint8_t g[7] = {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case '2': {
      const uint8_t g[7] = {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case '3': {
      const uint8_t g[7] = {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case '4': {
      const uint8_t g[7] = {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case '5': {
      const uint8_t g[7] = {0x1F, 0x10, 0x10, 0x1E, 0x01, 0x01, 0x1E};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case '6': {
      const uint8_t g[7] = {0x0E, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x0E};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case '7': {
      const uint8_t g[7] = {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case '8': {
      const uint8_t g[7] = {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case '9': {
      const uint8_t g[7] = {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case '.': {
      const uint8_t g[7] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case 'V': {
      const uint8_t g[7] = {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04};
      memcpy(rows, g, sizeof(g));
      return;
    }
    case '%': {
      const uint8_t g[7] = {0x19, 0x1A, 0x04, 0x08, 0x16, 0x06, 0x13};
      memcpy(rows, g, sizeof(g));
      return;
    }
    default: {
      const uint8_t g[7] = {0, 0, 0, 0, 0, 0, 0};
      memcpy(rows, g, sizeof(g));
      return;
    }
  }
}

void drawBatteryStatusGlyph(char c, uint16_t x, uint16_t y, uint16_t color, uint8_t scale) {
  uint8_t rows[7];
  batteryStatusGlyphRows(c, rows);

  for (uint8_t row = 0; row < 7; ++row) {
    for (uint8_t col = 0; col < 5; ++col) {
      if ((rows[row] & (1u << (4 - col))) == 0) {
        continue;
      }
      tftFillRect(static_cast<uint16_t>(x + col * scale),
                  static_cast<uint16_t>(y + row * scale), scale, scale, color);
    }
  }
}

uint16_t batteryStatusTextPixelWidth(const char *text, uint8_t scale) {
  const size_t len = strlen(text);
  if (len == 0) {
    return 0;
  }
  const uint8_t spacing = static_cast<uint8_t>((scale > 1) ? (scale / 2) : 1);
  return static_cast<uint16_t>(len * 5 * scale + (len - 1) * spacing);
}

void drawBatteryStatusTextCentered(const char *text, uint16_t y, uint16_t color,
                                   uint8_t scale) {
  const uint16_t textWidth = batteryStatusTextPixelWidth(text, scale);
  uint16_t x = 0;
  if (textWidth < TFT_WIDTH) {
    x = static_cast<uint16_t>((TFT_WIDTH - textWidth) / 2);
  }
  const uint8_t spacing = static_cast<uint8_t>((scale > 1) ? (scale / 2) : 1);
  for (size_t i = 0; text[i] != '\0'; ++i) {
    drawBatteryStatusGlyph(text[i], x, y, color, scale);
    x = static_cast<uint16_t>(x + (5 * scale) + spacing);
  }
}

uint8_t batteryPercentFromMillivolts(uint16_t batteryMv) {
  constexpr uint16_t kEmptyMv = 3300;
  constexpr uint16_t kFullMv = 4200;
  if (batteryMv <= kEmptyMv) {
    return 0;
  }
  if (batteryMv >= kFullMv) {
    return 100;
  }
  const uint32_t numerator =
      static_cast<uint32_t>(batteryMv - kEmptyMv) * 100u + ((kFullMv - kEmptyMv) / 2u);
  return static_cast<uint8_t>(numerator / static_cast<uint32_t>(kFullMv - kEmptyMv));
}

void tftInit() {
  pinMode(TFT_CS, OUTPUT);
  pinMode(TFT_DC, OUTPUT);
  pinMode(TFT_BL, OUTPUT);

  digitalWrite(TFT_CS, HIGH);
  digitalWrite(TFT_DC, HIGH);
  digitalWrite(TFT_BL, LOW);

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);

  tftWriteCommand(ST7789_SWRESET);
  delay(150);

  tftWriteCommand(ST7789_SLPOUT);
  delay(120);

  const uint8_t colorMode = 0x55;  // RGB565
  tftWriteCommand(ST7789_COLMOD);
  tftWriteData(&colorMode, 1);

  const uint8_t madctl = 0x00;
  tftWriteCommand(ST7789_MADCTL);
  tftWriteData(&madctl, 1);

  tftWriteCommand(ST7789_INVON);
  tftWriteCommand(ST7789_NORON);
  delay(10);
  tftWriteCommand(ST7789_DISPON);
  delay(20);
}

void showBatteryStatusForTwoSeconds() {
  const uint16_t batteryMv = pmuReadBatteryMillivolts();
  const uint8_t batteryPct = batteryPercentFromMillivolts(batteryMv);
  const uint16_t batteryCv = static_cast<uint16_t>((batteryMv + 5u) / 10u);
  char voltageText[8];
  char percentText[6];
  snprintf(voltageText, sizeof(voltageText), "%u.%02uV", batteryCv / 100u,
           batteryCv % 100u);
  snprintf(percentText, sizeof(percentText), "%u%%", batteryPct);

  constexpr uint8_t kScale = 8;
  constexpr uint16_t kTextLineHeight = 7 * kScale;
  constexpr uint16_t kTextGap = 14;
  const uint16_t totalHeight = static_cast<uint16_t>((2 * kTextLineHeight) + kTextGap);
  uint16_t top = 0;
  if (totalHeight < TFT_HEIGHT) {
    top = static_cast<uint16_t>((TFT_HEIGHT - totalHeight) / 2);
  }

  digitalWrite(TFT_BL, HIGH);
  tftFillScreen(user_config::button_press_screen_background_rgb565);
  drawBatteryStatusTextCentered(voltageText, top, user_config::button_press_screen_text_rgb565,
                                kScale);
  drawBatteryStatusTextCentered(
      percentText, static_cast<uint16_t>(top + kTextLineHeight + kTextGap),
      user_config::button_press_screen_text_rgb565, kScale);

  if (drvReady && user_config::button_press_vibrate) {
    const uint32_t displayMs = user_config::button_press_screen_duration_ms;
    const uint32_t vibrationMs =
        (user_config::button_press_vibration_duration_ms < displayMs)
            ? user_config::button_press_vibration_duration_ms
            : displayMs;
    vibratePulse(vibrationMs);
    delay(displayMs - vibrationMs);
  } else {
    delay(user_config::button_press_screen_duration_ms);
  }

  digitalWrite(TFT_BL, LOW);
}

void handlePowerButtonPress() {
  if (user_config::button_press_show_battery_screen) {
    showBatteryStatusForTwoSeconds();
    return;
  }
  if (user_config::button_press_vibrate && drvReady) {
    vibratePulse(user_config::button_press_vibration_duration_ms);
  }
}

void appendCurrentBatteryLogSample(uint32_t nowMs) {
  const uint16_t batteryMv = pmuReadBatteryMillivolts();
  batteryLogAppend(nowMs / 1000UL, batteryMv);
}

void serviceBatteryLogging() {
  const uint32_t now = millis();
  while (static_cast<int32_t>(now - nextBatteryLogDueMs) >= 0) {
    appendCurrentBatteryLogSample(nextBatteryLogDueMs);
    nextBatteryLogDueMs += (user_config::battery_log_interval_seconds * 1000UL);
  }
}

void serviceBatteryLogPersistence() {
  const uint32_t now = millis();
  while (static_cast<int32_t>(now - nextBatteryPersistDueMs) >= 0) {
    batteryLogPersistIfDirty();
    nextBatteryPersistDueMs +=
        (user_config::battery_log_persist_interval_seconds * 1000UL);
  }
}

void bleInit() {
  BLEDevice::init(BLE_DEVICE_NAME);
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());
  BLEService *service = server->createService(BLE_SERVICE_UUID);
  BLECharacteristic *characteristic = service->createCharacteristic(
      BLE_VIBE_CHAR_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  characteristic->setCallbacks(new VibeCommandCallbacks());
  BLECharacteristic *logCtrl = service->createCharacteristic(
      BLE_LOG_CTRL_CHAR_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  logCtrl->setCallbacks(new BatteryLogControlCallbacks());
  BLECharacteristic *logData = service->createCharacteristic(
      BLE_LOG_DATA_CHAR_UUID,
      BLECharacteristic::PROPERTY_READ);
  logData->setCallbacks(new BatteryLogDataCallbacks());
  uint8_t initialLogPacket[2] = {BATTERY_LOG_PACKET_END, 0};
  logData->setValue(initialLogPacket, sizeof(initialLogPacket));
  service->start();
  BLEAdvertising *advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(BLE_SERVICE_UUID);
  advertising->start();
}

}  // namespace

void setup() {
  pinMode(PMU_INT, INPUT_PULLUP);

  if (!pmuInit()) {
    while (true) {
      delay(1000);
    }
  }
  drvReady = drvInit();
  batteryLogStorageReady = batteryLogPrefs.begin(BATTERY_LOG_PREF_NAMESPACE, false);
  if (!batteryLogRestoreFromStorage()) {
    batteryLogClear();
  }
  const uint32_t now = millis();
  appendCurrentBatteryLogSample(now);
  nextBatteryLogDueMs = now + (user_config::battery_log_interval_seconds * 1000UL);
  nextBatteryPersistDueMs =
      now + (user_config::battery_log_persist_interval_seconds * 1000UL);
  batteryLogPrepareExport();
  bleInit();

  tftInit();
  tftFillScreen(user_config::button_press_screen_background_rgb565);
  digitalWrite(TFT_BL, LOW);
}

void loop() {
  if (pendingVibrationMs != 0) {
    const uint32_t ms = pendingVibrationMs;
    pendingVibrationMs = 0;
    vibratePulse(ms);
  }
  if (pmuPowerButtonEvent()) {
    handlePowerButtonPress();
  }
  serviceBatteryLogging();
  serviceBatteryLogPersistence();
  delay(20);
}
