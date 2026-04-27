#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <SPI.h>
#include <Wire.h>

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

constexpr uint16_t FLASH_COLOR = 0x07E0;  // Green, RGB565
constexpr uint32_t FLASH_TIME_MS = 2000;
constexpr uint32_t VIBRATION_TIME_MS = 500;
constexpr char BLE_DEVICE_NAME[] = "LilyWatch";
constexpr char BLE_SERVICE_UUID[] = "f9c0f6d0-3fdd-4ebf-a4e6-97f2e57b2811";
constexpr char BLE_VIBE_CHAR_UUID[] = "5e98b6ae-586f-4891-b4a5-389f5b012718";

constexpr uint8_t AXP_IC_TYPE = 0x03;
constexpr uint8_t AXP_LDO_ONOFF_CTRL0 = 0x90;
constexpr uint8_t AXP_LDO_VOL1_CTRL = 0x93;  // ALDO2
constexpr uint8_t AXP_LDO_VOL2_CTRL = 0x94;  // ALDO3
constexpr uint8_t AXP_LDO_VOL5_CTRL = 0x97;  // BLDO2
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

  pmuClearIrq();
  return true;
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

void flashForTwoSeconds() {
  digitalWrite(TFT_BL, HIGH);
  tftFillScreen(FLASH_COLOR);

  if (drvReady) {
    const uint32_t vibrationMs =
        (VIBRATION_TIME_MS < FLASH_TIME_MS) ? VIBRATION_TIME_MS : FLASH_TIME_MS;
    vibratePulse(vibrationMs);
    delay(FLASH_TIME_MS - vibrationMs);
  } else {
    delay(FLASH_TIME_MS);
  }

  digitalWrite(TFT_BL, LOW);
}

void bleInit() {
  BLEDevice::init(BLE_DEVICE_NAME);
  BLEServer *server = BLEDevice::createServer();
  BLEService *service = server->createService(BLE_SERVICE_UUID);
  BLECharacteristic *characteristic = service->createCharacteristic(
      BLE_VIBE_CHAR_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  characteristic->setCallbacks(new VibeCommandCallbacks());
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
  bleInit();

  tftInit();
  tftFillScreen(FLASH_COLOR);
  digitalWrite(TFT_BL, LOW);
}

void loop() {
  if (pendingVibrationMs != 0) {
    const uint32_t ms = pendingVibrationMs;
    pendingVibrationMs = 0;
    vibratePulse(ms);
  }
  if (pmuPowerButtonEvent()) {
    flashForTwoSeconds();
  }
  delay(20);
}
