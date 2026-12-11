#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Preferences.h>
#include <math.h>

// ============================================================
// ESP32 + TSA1701 / ADAU1701
// Projeto SigmaStudio: vol_tone_aalfilters
//
// Cadeia DSP:
//   Input -> DC Block -> LOW FILTER -> Bass/Treble
//         -> HIGH FILTER -> Master Volume -> Mute -> DAC
//
// LOW FILTER:
//   High-pass de 1.a ordem, 20 Hz, 6 dB/oitava
// HIGH FILTER:
//   Low-pass de 1.a ordem, 7 kHz, 6 dB/oitava
//
// Nao existem switches no SigmaStudio. Para desligar um filtro,
// o ESP32 escreve coeficientes de passagem direta no proprio bloco.
//
// Comandos:
//   - Rodar encoder: altera o item selecionado
//   - Toque curto: Volume -> Bass Gain -> Bass Freq -> Treble Gain
//                  -> Treble Freq -> Tone Defeat -> Low -> High
//   - Pressao longa (700 ms): Mute ON/OFF
//
// Frequencias de tonalidade selecionaveis:
//   - Bass:   200 Hz / 400 Hz
//   - Treble: 2.5 kHz / 5 kHz
//
// O programa DSP deve estar gravado na EEPROM e a TSA1701 deve
// arrancar em SELFBOOT. Este sketch altera apenas parametros.
// ============================================================

// -------------------------- LCD -----------------------------
constexpr uint8_t LCD_ADDR = 0x27;
constexpr int LCD_SDA = 21;
constexpr int LCD_SCL = 22;

// ------------------------ ADAU1701 ---------------------------
// SigmaStudio: 0x68 (8-bit). Arduino Wire: 0x34 (7-bit).
constexpr uint8_t ADAU_ADDR = 0x34;
constexpr int DSP_SDA = 18;
constexpr int DSP_SCL = 19;

// ------------------------- Encoder ---------------------------
constexpr int ENC_A = 25;
constexpr int ENC_B = 32;
constexpr int ENC_SW = 33;
constexpr bool ENCODER_REVERSE = false;
constexpr unsigned long LONG_PRESS_MS = 700;
constexpr unsigned long BUTTON_DEBOUNCE_MS = 30;

// ------------ Enderecos do projeto vol_tone_aalfilters ------
// IC 2 = ADAU1701.
constexpr uint16_t LOW_LEFT_ADDR      = 2;   // 2..4
constexpr uint16_t LOW_RIGHT_ADDR     = 5;   // 5..7
constexpr uint16_t BASS_COEFF_ADDR    = 8;   // 8..12
constexpr uint16_t TREBLE_COEFF_ADDR  = 13;  // 13..17
constexpr uint16_t HIGH_LEFT_ADDR     = 18;  // 18..20
constexpr uint16_t HIGH_RIGHT_ADDR    = 21;  // 21..23
constexpr uint16_t VOLUME_LEFT_ADDR   = 24;
constexpr uint16_t VOLUME_RIGHT_ADDR  = 25;
constexpr uint16_t MUTE_ADDR          = 26;

// ---------------- Registos Safeload ADAU1701 ----------------
constexpr uint16_t SAFELOAD_DATA_0 = 0x0810;
constexpr uint16_t SAFELOAD_ADDR_0 = 0x0815;
constexpr uint16_t CORE_CONTROL = 0x081C;
constexpr uint16_t CORE_RUNNING = 0x001C;
constexpr uint16_t CORE_START_SAFELOAD = CORE_RUNNING | 0x0020;

// ------------------ Parametros de audio ----------------------
constexpr double SAMPLE_RATE_HZ = 48000.0;
constexpr double SHELF_SLOPE = 0.7;

constexpr double BASS_FREQ_OPTIONS_HZ[2] = {
  200.0,
  400.0
};

constexpr double TREBLE_FREQ_OPTIONS_HZ[2] = {
  2500.0,
  5000.0
};

constexpr int MIN_VOLUME_DB = -80;
constexpr int MAX_VOLUME_DB = 0;
constexpr int VOLUME_STEP_DB = 1;

constexpr int MIN_TONE_DB = -10;
constexpr int MAX_TONE_DB = 10;
constexpr int TONE_STEP_DB = 1;

// Coeficientes 5.23 copiados diretamente do IC_2_PARAM.h.
// Ordem do filtro de 1.a ordem: b0, b1, a0.
constexpr uint32_t FIRST_ORDER_BYPASS[3] = {
  0x00800000, // 1.0
  0x00000000, // 0.0
  0x00000000  // 0.0
};

// LOW FILTER = high-pass de 20 Hz.
constexpr uint32_t LOW_FILTER_ACTIVE[3] = {
  0x007FD573, //  0.998701525430416
  0x0F802A8D, // -0.998701525430416 (28-bit)
  0x007FAAE7  //  0.997403050860832
};

// HIGH FILTER = low-pass de 7 kHz.
constexpr uint32_t HIGH_FILTER_ACTIVE[3] = {
  0x004C7B98, // 0.597521850826877
  0x00000000, // 0.0
  0x00338467  // 0.402478149173123
};

LiquidCrystal_I2C lcd(LCD_ADDR, 24, 2);
TwoWire DSPWire(1);
Preferences preferences;

enum class AudioItem : uint8_t {
  Volume = 0,
  BassGain,
  BassFreq,
  TrebleGain,
  TrebleFreq,
  ToneDefeat,
  LowFilter,
  HighFilter
};

AudioItem selectedItem = AudioItem::Volume;
int volumeDb = -30;
int bassDb = 0;
int trebleDb = 0;
uint8_t bassFreqIndex = 0;
uint8_t trebleFreqIndex = 0;
bool toneDefeatOn = false;
bool lowFilterOn = false;
bool highFilterOn = false;
bool muted = false;
bool dspPresent = false;
bool displayDirty = true;
bool settingsDirty = false;
unsigned long lastSettingChangeMs = 0;

// Tabela de descodificacao quadratura.
const int8_t encoderTable[16] = {
   0, -1,  1,  0,
   1,  0,  0, -1,
  -1,  0,  0,  1,
   0,  1, -1,  0
};
uint8_t encoderPrevious = 0;
int8_t encoderAccumulator = 0;

struct SigmaBiquad {
  double b0;
  double b1;
  double b2;
  double a1; // sinal ja convertido para o formato SigmaDSP
  double a2;
};

bool i2cDevicePresent(TwoWire &bus, uint8_t address) {
  bus.beginTransmission(address);
  return bus.endTransmission() == 0;
}

bool adauWrite(uint16_t subAddress, const uint8_t *data, size_t length) {
  DSPWire.beginTransmission(ADAU_ADDR);
  DSPWire.write(static_cast<uint8_t>(subAddress >> 8));
  DSPWire.write(static_cast<uint8_t>(subAddress & 0xFF));

  const size_t written = DSPWire.write(data, length);
  const uint8_t error = DSPWire.endTransmission(true);
  return written == length && error == 0;
}

// Converte um numero real para o formato de parametro 5.23.
uint32_t floatToSigma523(double value) {
  constexpr double SCALE = 8388608.0; // 2^23
  int64_t raw = llround(value * SCALE);

  const int64_t minRaw = -(1LL << 27);
  const int64_t maxRaw =  (1LL << 27) - 1;
  if (raw < minRaw) raw = minRaw;
  if (raw > maxRaw) raw = maxRaw;

  return static_cast<uint32_t>(raw) & 0x0FFFFFFF;
}

uint32_t dbToLinearSigma523(int db) {
  const double gain = pow(10.0, static_cast<double>(db) / 20.0);
  return floatToSigma523(gain);
}

bool prepareSafeloadSlot(uint8_t slot,
                         uint16_t parameterAddress,
                         uint32_t sigmaValue) {
  if (slot > 4) {
    return false;
  }

  const uint16_t addressRegister = SAFELOAD_ADDR_0 + slot;
  const uint16_t dataRegister = SAFELOAD_DATA_0 + slot;

  const uint8_t addressData[2] = {
    static_cast<uint8_t>((parameterAddress >> 8) & 0x0F),
    static_cast<uint8_t>(parameterAddress & 0xFF)
  };

  // Registo Safeload com 40 bits; parametro SigmaDSP com 28 bits.
  const uint8_t valueData[5] = {
    0x00,
    static_cast<uint8_t>((sigmaValue >> 24) & 0x0F),
    static_cast<uint8_t>((sigmaValue >> 16) & 0xFF),
    static_cast<uint8_t>((sigmaValue >> 8) & 0xFF),
    static_cast<uint8_t>(sigmaValue & 0xFF)
  };

  return adauWrite(addressRegister, addressData, sizeof(addressData)) &&
         adauWrite(dataRegister, valueData, sizeof(valueData));
}

bool triggerSafeload() {
  const uint8_t startTransfer[2] = {
    static_cast<uint8_t>(CORE_START_SAFELOAD >> 8),
    static_cast<uint8_t>(CORE_START_SAFELOAD & 0xFF)
  };
  return adauWrite(CORE_CONTROL, startTransfer, sizeof(startTransfer));
}

bool safeloadOne(uint16_t parameterAddress, uint32_t value) {
  return prepareSafeloadSlot(0, parameterAddress, value) &&
         triggerSafeload();
}

bool safeloadTwo(uint16_t address0, uint32_t value0,
                 uint16_t address1, uint32_t value1) {
  return prepareSafeloadSlot(0, address0, value0) &&
         prepareSafeloadSlot(1, address1, value1) &&
         triggerSafeload();
}

bool safeloadThree(uint16_t firstAddress, const uint32_t values[3]) {
  for (uint8_t i = 0; i < 3; ++i) {
    if (!prepareSafeloadSlot(i, firstAddress + i, values[i])) {
      return false;
    }
  }
  return triggerSafeload();
}

bool safeloadFive(uint16_t firstAddress, const uint32_t values[5]) {
  for (uint8_t i = 0; i < 5; ++i) {
    if (!prepareSafeloadSlot(i, firstAddress + i, values[i])) {
      return false;
    }
  }
  return triggerSafeload();
}

SigmaBiquad calculateLowShelf(double frequencyHz,
                              double gainDb,
                              double slope) {
  const double A = pow(10.0, gainDb / 40.0);
  const double w0 = 2.0 * PI * frequencyHz / SAMPLE_RATE_HZ;
  const double cosW0 = cos(w0);
  const double sinW0 = sin(w0);
  const double alpha = (sinW0 / 2.0) *
      sqrt((A + 1.0 / A) * (1.0 / slope - 1.0) + 2.0);
  const double beta = 2.0 * sqrt(A) * alpha;

  const double b0 = A * ((A + 1.0) - (A - 1.0) * cosW0 + beta);
  const double b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cosW0);
  const double b2 = A * ((A + 1.0) - (A - 1.0) * cosW0 - beta);
  const double a0 = (A + 1.0) + (A - 1.0) * cosW0 + beta;
  const double standardA1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosW0);
  const double standardA2 = (A + 1.0) + (A - 1.0) * cosW0 - beta;

  return {
    b0 / a0,
    b1 / a0,
    b2 / a0,
    -standardA1 / a0,
    -standardA2 / a0
  };
}

SigmaBiquad calculateHighShelf(double frequencyHz,
                               double gainDb,
                               double slope) {
  const double A = pow(10.0, gainDb / 40.0);
  const double w0 = 2.0 * PI * frequencyHz / SAMPLE_RATE_HZ;
  const double cosW0 = cos(w0);
  const double sinW0 = sin(w0);
  const double alpha = (sinW0 / 2.0) *
      sqrt((A + 1.0 / A) * (1.0 / slope - 1.0) + 2.0);
  const double beta = 2.0 * sqrt(A) * alpha;

  const double b0 = A * ((A + 1.0) + (A - 1.0) * cosW0 + beta);
  const double b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW0);
  const double b2 = A * ((A + 1.0) + (A - 1.0) * cosW0 - beta);
  const double a0 = (A + 1.0) - (A - 1.0) * cosW0 + beta;
  const double standardA1 = 2.0 * ((A - 1.0) - (A + 1.0) * cosW0);
  const double standardA2 = (A + 1.0) - (A - 1.0) * cosW0 - beta;

  return {
    b0 / a0,
    b1 / a0,
    b2 / a0,
    -standardA1 / a0,
    -standardA2 / a0
  };
}

bool applyBiquad(uint16_t firstAddress, const SigmaBiquad &coeff) {
  const uint32_t values[5] = {
    floatToSigma523(coeff.b0),
    floatToSigma523(coeff.b1),
    floatToSigma523(coeff.b2),
    floatToSigma523(coeff.a1),
    floatToSigma523(coeff.a2)
  };

  const bool ok = safeloadFive(firstAddress, values);
  if (!ok) {
    dspPresent = false;
  }
  return ok;
}

bool applyStereoFirstOrder(uint16_t leftAddress,
                           uint16_t rightAddress,
                           const uint32_t coeff[3]) {
  // O Safeload tem cinco slots; cada canal usa tres parametros.
  // Atualizamos primeiro o canal esquerdo e depois o direito.
  const bool leftOk = safeloadThree(leftAddress, coeff);
  const bool rightOk = leftOk && safeloadThree(rightAddress, coeff);

  if (!rightOk) {
    dspPresent = false;
  }
  return rightOk;
}

bool applyLowFilter() {
  const uint32_t *coeff = lowFilterOn
      ? LOW_FILTER_ACTIVE
      : FIRST_ORDER_BYPASS;

  const bool ok = applyStereoFirstOrder(
      LOW_LEFT_ADDR,
      LOW_RIGHT_ADDR,
      coeff
  );

  Serial.printf("LOW FILTER: %s | escrita: %s\n",
                lowFilterOn ? "ON" : "OFF",
                ok ? "OK" : "ERRO");
  return ok;
}

bool applyHighFilter() {
  const uint32_t *coeff = highFilterOn
      ? HIGH_FILTER_ACTIVE
      : FIRST_ORDER_BYPASS;

  const bool ok = applyStereoFirstOrder(
      HIGH_LEFT_ADDR,
      HIGH_RIGHT_ADDR,
      coeff
  );

  Serial.printf("HIGH FILTER: %s | escrita: %s\n",
                highFilterOn ? "ON" : "OFF",
                ok ? "OK" : "ERRO");
  return ok;
}

double currentBassFrequencyHz() {
  return BASS_FREQ_OPTIONS_HZ[bassFreqIndex];
}

double currentTrebleFrequencyHz() {
  return TREBLE_FREQ_OPTIONS_HZ[trebleFreqIndex];
}

bool applyBass() {
  const int effectiveBassDb = toneDefeatOn ? 0 : bassDb;
  const double frequencyHz = currentBassFrequencyHz();

  const bool ok = applyBiquad(
      BASS_COEFF_ADDR,
      calculateLowShelf(
          frequencyHz,
          static_cast<double>(effectiveBassDb),
          SHELF_SLOPE
      )
  );

  Serial.printf("BASS: %.0f Hz, %+d dB%s | escrita: %s\n",
                frequencyHz,
                effectiveBassDb,
                toneDefeatOn ? " (DEFEAT)" : "",
                ok ? "OK" : "ERRO");
  return ok;
}

bool applyTreble() {
  const int effectiveTrebleDb = toneDefeatOn ? 0 : trebleDb;
  const double frequencyHz = currentTrebleFrequencyHz();

  const bool ok = applyBiquad(
      TREBLE_COEFF_ADDR,
      calculateHighShelf(
          frequencyHz,
          static_cast<double>(effectiveTrebleDb),
          SHELF_SLOPE
      )
  );

  Serial.printf("TREBLE: %.1f kHz, %+d dB%s | escrita: %s\n",
                frequencyHz / 1000.0,
                effectiveTrebleDb,
                toneDefeatOn ? " (DEFEAT)" : "",
                ok ? "OK" : "ERRO");
  return ok;
}

bool applyToneDefeat() {
  const bool bassOk = applyBass();
  const bool trebleOk = bassOk && applyTreble();

  Serial.printf("TONE DEFEAT: %s | escrita: %s\n",
                toneDefeatOn ? "ON" : "OFF",
                trebleOk ? "OK" : "ERRO");
  return trebleOk;
}

bool applyVolume() {
  const uint32_t value = dbToLinearSigma523(volumeDb);
  const bool ok = safeloadTwo(
      VOLUME_LEFT_ADDR, value,
      VOLUME_RIGHT_ADDR, value
  );

  if (!ok) {
    dspPresent = false;
  }
  return ok;
}

bool applyMute() {
  // Neste bloco: 1.0 = audio; 0.0 = mute.
  const uint32_t value = floatToSigma523(muted ? 0.0 : 1.0);
  const bool ok = safeloadOne(MUTE_ADDR, value);

  if (!ok) {
    dspPresent = false;
  }
  return ok;
}

bool applyAllSettings() {
  return applyLowFilter() &&
         applyToneDefeat() &&
         applyHighFilter() &&
         applyVolume() &&
         applyMute();
}

void printPadded(uint8_t row, const String &text) {
  lcd.setCursor(0, row);
  String line = text;
  if (line.length() > 24) {
    line.remove(24);
  }
  while (line.length() < 24) {
    line += ' ';
  }
  lcd.print(line);
}

String signedDbText(int value) {
  if (value > 0) {
    return "+" + String(value) + " dB";
  }
  return String(value) + " dB";
}

String onOffText(bool value) {
  return value ? "ON" : "OFF";
}

void updateDisplay() {
  if (!displayDirty) {
    return;
  }
  displayDirty = false;

  if (!dspPresent) {
    printPadded(0, "TSA1701 / ADAU1701");
    printPadded(1, "DSP 0x34 nao encontrado");
    return;
  }

  String itemName;
  String valueLine;

  switch (selectedItem) {
    case AudioItem::Volume:
      itemName = "VOLUME";
      valueLine = "Nivel: " + String(volumeDb) + " dB";
      break;

    case AudioItem::BassGain:
      itemName = "BASS GAIN";
      valueLine = String(static_cast<int>(currentBassFrequencyHz())) +
                  " Hz: " + signedDbText(bassDb);
      if (toneDefeatOn) valueLine += " DEF";
      break;

    case AudioItem::BassFreq:
      itemName = "BASS FREQ";
      valueLine = "Frequencia: " +
                  String(static_cast<int>(currentBassFrequencyHz())) +
                  " Hz";
      if (toneDefeatOn) valueLine += " DEF";
      break;

    case AudioItem::TrebleGain:
      itemName = "TREBLE GAIN";
      valueLine = String(currentTrebleFrequencyHz() / 1000.0, 1) +
                  " kHz: " + signedDbText(trebleDb);
      if (toneDefeatOn) valueLine += " DEF";
      break;

    case AudioItem::TrebleFreq:
      itemName = "TREBLE FREQ";
      valueLine = "Frequencia: " +
                  String(currentTrebleFrequencyHz() / 1000.0, 1) +
                  " kHz";
      if (toneDefeatOn) valueLine += " DEF";
      break;

    case AudioItem::ToneDefeat:
      itemName = "TONE DEFEAT";
      valueLine = "Tonalidade: " + onOffText(toneDefeatOn);
      break;

    case AudioItem::LowFilter:
      itemName = "LOW FILTER";
      valueLine = "HPF 20 Hz: " + onOffText(lowFilterOn);
      break;

    case AudioItem::HighFilter:
      itemName = "HIGH FILTER";
      valueLine = "LPF 7 kHz: " + onOffText(highFilterOn);
      break;
  }

  String topLine = "> " + itemName;
  if (muted) {
    while (topLine.length() < 19) {
      topLine += ' ';
    }
    topLine += "MUTE";
  }

  printPadded(0, topLine);
  printPadded(1, valueLine);
}

void markSettingChanged() {
  lastSettingChangeMs = millis();
  settingsDirty = true;
  displayDirty = true;
}

void changeSelectedValue(int direction) {
  if (ENCODER_REVERSE) {
    direction = -direction;
  }

  switch (selectedItem) {
    case AudioItem::Volume:
      volumeDb = constrain(
          volumeDb + direction * VOLUME_STEP_DB,
          MIN_VOLUME_DB,
          MAX_VOLUME_DB
      );
      if (dspPresent) {
        applyVolume();
      }
      break;

    case AudioItem::BassGain:
      bassDb = constrain(
          bassDb + direction * TONE_STEP_DB,
          MIN_TONE_DB,
          MAX_TONE_DB
      );
      if (dspPresent && !toneDefeatOn) {
        applyBass();
      }
      break;

    case AudioItem::BassFreq: {
      const uint8_t newIndex = direction > 0 ? 1 : 0;
      if (newIndex != bassFreqIndex) {
        bassFreqIndex = newIndex;
        if (dspPresent && !toneDefeatOn) {
          applyBass();
        }
      }
      break;
    }

    case AudioItem::TrebleGain:
      trebleDb = constrain(
          trebleDb + direction * TONE_STEP_DB,
          MIN_TONE_DB,
          MAX_TONE_DB
      );
      if (dspPresent && !toneDefeatOn) {
        applyTreble();
      }
      break;

    case AudioItem::TrebleFreq: {
      const uint8_t newIndex = direction > 0 ? 1 : 0;
      if (newIndex != trebleFreqIndex) {
        trebleFreqIndex = newIndex;
        if (dspPresent && !toneDefeatOn) {
          applyTreble();
        }
      }
      break;
    }

    case AudioItem::ToneDefeat: {
      const bool newState = direction > 0;
      if (newState != toneDefeatOn) {
        toneDefeatOn = newState;
        if (dspPresent) {
          applyToneDefeat();
        }
      }
      break;
    }

    case AudioItem::LowFilter: {
      const bool newState = direction > 0;
      if (newState != lowFilterOn) {
        lowFilterOn = newState;
        if (dspPresent) {
          applyLowFilter();
        }
      }
      break;
    }

    case AudioItem::HighFilter: {
      const bool newState = direction > 0;
      if (newState != highFilterOn) {
        highFilterOn = newState;
        if (dspPresent) {
          applyHighFilter();
        }
      }
      break;
    }
  }

  markSettingChanged();
}

void selectNextItem() {
  constexpr uint8_t ITEM_COUNT = 8;
  const uint8_t next =
      (static_cast<uint8_t>(selectedItem) + 1) % ITEM_COUNT;
  selectedItem = static_cast<AudioItem>(next);
  displayDirty = true;
}

void toggleMute() {
  muted = !muted;
  bool ok = false;
  if (dspPresent) {
    ok = applyMute();
  }

  Serial.printf("Mute: %s | escrita DSP: %s | parametro 26 = %s\n",
                muted ? "ON" : "OFF",
                ok ? "OK" : "ERRO",
                muted ? "0.0" : "1.0");
  displayDirty = true;
}

void serviceEncoder() {
  // Evita impulsos falsos A/B ao pressionar o eixo.
  if (digitalRead(ENC_SW) == LOW) {
    encoderAccumulator = 0;
    encoderPrevious = (digitalRead(ENC_A) << 1) | digitalRead(ENC_B);
    return;
  }

  const uint8_t current =
      (digitalRead(ENC_A) << 1) | digitalRead(ENC_B);
  if (current == encoderPrevious) {
    return;
  }

  const uint8_t index = (encoderPrevious << 2) | current;
  encoderAccumulator += encoderTable[index];
  encoderPrevious = current;

  if (encoderAccumulator >= 4) {
    encoderAccumulator = 0;
    changeSelectedValue(+1);
  } else if (encoderAccumulator <= -4) {
    encoderAccumulator = 0;
    changeSelectedValue(-1);
  }
}

void serviceButton() {
  static bool lastReading = HIGH;
  static bool stableState = HIGH;
  static unsigned long readingChangedAt = 0;
  static unsigned long pressedAt = 0;
  static bool longPressHandled = false;

  const bool reading = digitalRead(ENC_SW);

  if (reading != lastReading) {
    lastReading = reading;
    readingChangedAt = millis();
  }

  if (millis() - readingChangedAt < BUTTON_DEBOUNCE_MS) {
    return;
  }

  if (reading != stableState) {
    stableState = reading;

    if (stableState == LOW) {
      pressedAt = millis();
      longPressHandled = false;
    } else if (!longPressHandled) {
      selectNextItem();
    }
  }

  if (stableState == LOW &&
      !longPressHandled &&
      millis() - pressedAt >= LONG_PRESS_MS) {
    longPressHandled = true;
    toggleMute();
  }
}

void saveSettingsWhenIdle() {
  if (!settingsDirty || millis() - lastSettingChangeMs < 2000) {
    return;
  }

  preferences.putInt("volumeDb", volumeDb);
  preferences.putInt("bassDb", bassDb);
  preferences.putInt("trebleDb", trebleDb);
  preferences.putUChar("bassFreq", bassFreqIndex);
  preferences.putUChar("trebFreq", trebleFreqIndex);
  preferences.putBool("toneDef", toneDefeatOn);
  preferences.putBool("lowOn", lowFilterOn);
  preferences.putBool("highOn", highFilterOn);
  settingsDirty = false;
}

void setup() {
  Serial.begin(115200);

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  encoderPrevious = (digitalRead(ENC_A) << 1) | digitalRead(ENC_B);

  Wire.begin(LCD_SDA, LCD_SCL, 100000);
  lcd.init();
  lcd.backlight();
  printPadded(0, "TSA1701 a iniciar...");
  printPadded(1, "Aguardar selfboot");

  preferences.begin("tsa1701", false);
  volumeDb = constrain(
      preferences.getInt("volumeDb", -30),
      MIN_VOLUME_DB,
      MAX_VOLUME_DB
  );
  bassDb = constrain(
      preferences.getInt("bassDb", 0),
      MIN_TONE_DB,
      MAX_TONE_DB
  );
  trebleDb = constrain(
      preferences.getInt("trebleDb", 0),
      MIN_TONE_DB,
      MAX_TONE_DB
  );
  bassFreqIndex = constrain(
      static_cast<int>(preferences.getUChar("bassFreq", 0)),
      0,
      1
  );
  trebleFreqIndex = constrain(
      static_cast<int>(preferences.getUChar("trebFreq", 0)),
      0,
      1
  );
  toneDefeatOn = preferences.getBool("toneDef", false);
  lowFilterOn = preferences.getBool("lowOn", false);
  highFilterOn = preferences.getBool("highOn", false);

  // O sistema arranca sempre sem mute.
  muted = false;

  // Tempo para o ADAU1701 carregar a EEPROM por selfboot.
  delay(800);
  DSPWire.begin(DSP_SDA, DSP_SCL, 100000);

  dspPresent = i2cDevicePresent(DSPWire, ADAU_ADDR);
  Serial.printf("ADAU1701 em 0x%02X: %s\n",
                ADAU_ADDR,
                dspPresent ? "OK" : "NAO ENCONTRADO");

  if (dspPresent) {
    delay(20);
    const bool ok = applyAllSettings();
    Serial.printf("Aplicar parametros iniciais: %s\n", ok ? "OK" : "ERRO");
  }

  displayDirty = true;
  updateDisplay();
}

void loop() {
  serviceEncoder();
  serviceButton();
  saveSettingsWhenIdle();
  updateDisplay();

  // Permite ligar a TSA1701 depois do ESP32.
  static unsigned long lastRetry = 0;
  if (!dspPresent && millis() - lastRetry >= 2000) {
    lastRetry = millis();
    dspPresent = i2cDevicePresent(DSPWire, ADAU_ADDR);
    if (dspPresent) {
      applyAllSettings();
    }
    displayDirty = true;
  }

  delay(1);
}
