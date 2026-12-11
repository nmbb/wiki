/*
  VIEWE UEDX80480043E-WB-B + ADAU1701 / TSA1701
  Menu de audio 800x480 com LVGL 8.4

  Base obrigatoria:
    File > Examples > ESP32_Display_Panel
         > Arduino > gui > lvgl_v8 > simple_port

  Faz "Guardar como..." e substitui APENAS o conteudo de simple_port.ino
  por este ficheiro. Mantem na pasta os ficheiros lvgl_v8_port.* e os
  restantes ficheiros do exemplo.

  Hardware:
    Encoder A / CLK  -> GPIO10
    Encoder B / DT   -> GPIO11
    Encoder SW       -> GPIO12
    ADAU1701 SDA     -> GPIO17
    ADAU1701 SCL     -> GPIO18
    GND ESP32        -> GND ADAU1701

  Logica do encoder:
    Rodar             -> altera o item selecionado
    Pressao curta     -> seleciona o item seguinte
    Pressao longa     -> MUTE ON/OFF

  Touch:
    Tocar num cartao  -> seleciona o item
    Botoes - e +      -> alteram o item selecionado
    Botao MUTE        -> MUTE ON/OFF

  IMPORTANTE:
    - Este codigo usa exatamente os enderecos de parametros do projeto
      SigmaStudio "vol_tone_aalfilters" do sketch original.
    - O programa DSP tem de estar gravado na EEPROM da TSA1701 e arrancar
      em SELFBOOT.
    - SigmaStudio mostra o ADAU1701 como 0x68 (8 bits); Wire usa 0x34.
*/

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <math.h>
#include <driver/gpio.h>

#include <esp_display_panel.hpp>
#include <lvgl.h>
#include "lvgl_v8_port.h"

using namespace esp_panel::drivers;
using namespace esp_panel::board;

// ============================================================
// PINOS
// ============================================================

constexpr int ENC_A  = 10;
constexpr int ENC_B  = 11;
constexpr int ENC_SW = 12;

constexpr int DSP_SDA = 17;
constexpr int DSP_SCL = 18;

constexpr bool ENCODER_REVERSE = false;
constexpr int ENCODER_COUNTS_PER_STEP = 4;

constexpr unsigned long LONG_PRESS_MS = 700;
constexpr unsigned long BUTTON_DEBOUNCE_MS = 30;

// ============================================================
// ADAU1701
// ============================================================

// SigmaStudio: 0x68 (8-bit). Arduino Wire: 0x34 (7-bit).
constexpr uint8_t ADAU_ADDR = 0x34;

// Enderecos do projeto SigmaStudio vol_tone_aalfilters.
constexpr uint16_t LOW_LEFT_ADDR      = 2;
constexpr uint16_t LOW_RIGHT_ADDR     = 5;
constexpr uint16_t BASS_COEFF_ADDR    = 8;
constexpr uint16_t TREBLE_COEFF_ADDR  = 13;
constexpr uint16_t HIGH_LEFT_ADDR     = 18;
constexpr uint16_t HIGH_RIGHT_ADDR    = 21;
constexpr uint16_t VOLUME_LEFT_ADDR   = 24;
constexpr uint16_t VOLUME_RIGHT_ADDR  = 25;
constexpr uint16_t MUTE_ADDR          = 26;

// Registos Safeload ADAU1701.
constexpr uint16_t SAFELOAD_DATA_0 = 0x0810;
constexpr uint16_t SAFELOAD_ADDR_0 = 0x0815;
constexpr uint16_t CORE_CONTROL = 0x081C;
constexpr uint16_t CORE_RUNNING = 0x001C;
constexpr uint16_t CORE_START_SAFELOAD = CORE_RUNNING | 0x0020;

// Parametros de audio.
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

// Coeficientes 5.23 copiados do projeto original.
constexpr uint32_t FIRST_ORDER_BYPASS[3] = {
  0x00800000,
  0x00000000,
  0x00000000
};

// LOW FILTER = high-pass de 20 Hz.
constexpr uint32_t LOW_FILTER_ACTIVE[3] = {
  0x007FD573,
  0x0F802A8D,
  0x007FAAE7
};

// HIGH FILTER = low-pass de 7 kHz.
constexpr uint32_t HIGH_FILTER_ACTIVE[3] = {
  0x004C7B98,
  0x00000000,
  0x00338467
};

TwoWire DSPWire(1);
Preferences preferences;

// ============================================================
// ESTADO DE AUDIO
// ============================================================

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

constexpr uint8_t AUDIO_ITEM_COUNT = 8;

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

bool settingsDirty = false;
unsigned long lastSettingChangeMs = 0;

volatile bool uiDirty = true;

// ============================================================
// TIPO DOS COEFICIENTES DO DSP
// Tem de aparecer antes da primeira função do ficheiro .ino.
// ============================================================

struct SigmaBiquad {
  double b0;
  double b1;
  double b2;
  double a1;
  double a2;
};

// ============================================================
// ENCODER POR INTERRUPCOES
// ============================================================

volatile uint8_t isrPreviousAB = 0;
volatile int32_t isrTransitionDelta = 0;
volatile uint32_t isrEdgesA = 0;
volatile uint32_t isrEdgesB = 0;

portMUX_TYPE encoderMux = portMUX_INITIALIZER_UNLOCKED;

int32_t residualTransitions = 0;
int pendingEncoderSteps = 0;

void IRAM_ATTR encoderISR() {
  const uint8_t a =
      gpio_get_level(static_cast<gpio_num_t>(ENC_A));
  const uint8_t b =
      gpio_get_level(static_cast<gpio_num_t>(ENC_B));

  const uint8_t currentAB =
      static_cast<uint8_t>((a << 1) | b);

  portENTER_CRITICAL_ISR(&encoderMux);

  if (((isrPreviousAB >> 1) & 0x01) != a) {
    isrEdgesA++;
  }

  if ((isrPreviousAB & 0x01) != b) {
    isrEdgesB++;
  }

  const uint8_t transition =
      static_cast<uint8_t>((isrPreviousAB << 2) | currentAB);

  int8_t movement = 0;

  // Sequencias validas de quadratura.
  switch (transition) {
    case 0x01:
    case 0x07:
    case 0x0E:
    case 0x08:
      movement = -1;
      break;

    case 0x02:
    case 0x0B:
    case 0x0D:
    case 0x04:
      movement = +1;
      break;

    default:
      movement = 0;
      break;
  }

  if (ENCODER_REVERSE) {
    movement = -movement;
  }

  isrTransitionDelta += movement;
  isrPreviousAB = currentAB;

  portEXIT_CRITICAL_ISR(&encoderMux);
}

void consumeEncoderTransitions() {
  int32_t delta = 0;

  portENTER_CRITICAL(&encoderMux);
  delta = isrTransitionDelta;
  isrTransitionDelta = 0;
  portEXIT_CRITICAL(&encoderMux);

  // Evita impulsos falsos enquanto se pressiona o eixo.
  if (digitalRead(ENC_SW) == LOW) {
    residualTransitions = 0;
    return;
  }

  residualTransitions += delta;

  while (residualTransitions >= ENCODER_COUNTS_PER_STEP) {
    residualTransitions -= ENCODER_COUNTS_PER_STEP;
    pendingEncoderSteps++;
  }

  while (residualTransitions <= -ENCODER_COUNTS_PER_STEP) {
    residualTransitions += ENCODER_COUNTS_PER_STEP;
    pendingEncoderSteps--;
  }
}

// ============================================================
// DSP: FUNCOES DE ESCRITA
// ============================================================

bool i2cDevicePresent(TwoWire &bus, uint8_t address) {
  bus.beginTransmission(address);
  return bus.endTransmission() == 0;
}

bool adauWrite(
    uint16_t subAddress,
    const uint8_t *data,
    size_t length
) {
  DSPWire.beginTransmission(ADAU_ADDR);
  DSPWire.write(static_cast<uint8_t>(subAddress >> 8));
  DSPWire.write(static_cast<uint8_t>(subAddress & 0xFF));

  const size_t written = DSPWire.write(data, length);
  const uint8_t error = DSPWire.endTransmission(true);

  return written == length && error == 0;
}

uint32_t floatToSigma523(double value) {
  constexpr double SCALE = 8388608.0;

  int64_t raw = llround(value * SCALE);

  const int64_t minRaw = -(1LL << 27);
  const int64_t maxRaw =  (1LL << 27) - 1;

  if (raw < minRaw) raw = minRaw;
  if (raw > maxRaw) raw = maxRaw;

  return static_cast<uint32_t>(raw) & 0x0FFFFFFF;
}

uint32_t dbToLinearSigma523(int db) {
  const double gain =
      pow(10.0, static_cast<double>(db) / 20.0);

  return floatToSigma523(gain);
}

bool prepareSafeloadSlot(
    uint8_t slot,
    uint16_t parameterAddress,
    uint32_t sigmaValue
) {
  if (slot > 4) {
    return false;
  }

  const uint16_t addressRegister =
      SAFELOAD_ADDR_0 + slot;

  const uint16_t dataRegister =
      SAFELOAD_DATA_0 + slot;

  const uint8_t addressData[2] = {
    static_cast<uint8_t>((parameterAddress >> 8) & 0x0F),
    static_cast<uint8_t>(parameterAddress & 0xFF)
  };

  const uint8_t valueData[5] = {
    0x00,
    static_cast<uint8_t>((sigmaValue >> 24) & 0x0F),
    static_cast<uint8_t>((sigmaValue >> 16) & 0xFF),
    static_cast<uint8_t>((sigmaValue >> 8) & 0xFF),
    static_cast<uint8_t>(sigmaValue & 0xFF)
  };

  return
      adauWrite(
          addressRegister,
          addressData,
          sizeof(addressData)
      ) &&
      adauWrite(
          dataRegister,
          valueData,
          sizeof(valueData)
      );
}

bool triggerSafeload() {
  const uint8_t startTransfer[2] = {
    static_cast<uint8_t>(CORE_START_SAFELOAD >> 8),
    static_cast<uint8_t>(CORE_START_SAFELOAD & 0xFF)
  };

  return adauWrite(
      CORE_CONTROL,
      startTransfer,
      sizeof(startTransfer)
  );
}

bool safeloadOne(
    uint16_t parameterAddress,
    uint32_t value
) {
  return
      prepareSafeloadSlot(0, parameterAddress, value) &&
      triggerSafeload();
}

bool safeloadTwo(
    uint16_t address0,
    uint32_t value0,
    uint16_t address1,
    uint32_t value1
) {
  return
      prepareSafeloadSlot(0, address0, value0) &&
      prepareSafeloadSlot(1, address1, value1) &&
      triggerSafeload();
}

bool safeloadThree(
    uint16_t firstAddress,
    const uint32_t values[3]
) {
  for (uint8_t i = 0; i < 3; ++i) {
    if (!prepareSafeloadSlot(
            i,
            firstAddress + i,
            values[i]
        )) {
      return false;
    }
  }

  return triggerSafeload();
}

bool safeloadFive(
    uint16_t firstAddress,
    const uint32_t values[5]
) {
  for (uint8_t i = 0; i < 5; ++i) {
    if (!prepareSafeloadSlot(
            i,
            firstAddress + i,
            values[i]
        )) {
      return false;
    }
  }

  return triggerSafeload();
}

SigmaBiquad calculateLowShelf(
    double frequencyHz,
    double gainDb,
    double slope
) {
  const double A = pow(10.0, gainDb / 40.0);
  const double w0 =
      2.0 * PI * frequencyHz / SAMPLE_RATE_HZ;

  const double cosW0 = cos(w0);
  const double sinW0 = sin(w0);

  const double alpha =
      (sinW0 / 2.0) *
      sqrt(
          (A + 1.0 / A) *
          (1.0 / slope - 1.0) +
          2.0
      );

  const double beta = 2.0 * sqrt(A) * alpha;

  const double b0 =
      A *
      ((A + 1.0) -
       (A - 1.0) * cosW0 +
       beta);

  const double b1 =
      2.0 *
      A *
      ((A - 1.0) -
       (A + 1.0) * cosW0);

  const double b2 =
      A *
      ((A + 1.0) -
       (A - 1.0) * cosW0 -
       beta);

  const double a0 =
      (A + 1.0) +
      (A - 1.0) * cosW0 +
      beta;

  const double standardA1 =
      -2.0 *
      ((A - 1.0) +
       (A + 1.0) * cosW0);

  const double standardA2 =
      (A + 1.0) +
      (A - 1.0) * cosW0 -
      beta;

  return {
    b0 / a0,
    b1 / a0,
    b2 / a0,
    -standardA1 / a0,
    -standardA2 / a0
  };
}

SigmaBiquad calculateHighShelf(
    double frequencyHz,
    double gainDb,
    double slope
) {
  const double A = pow(10.0, gainDb / 40.0);
  const double w0 =
      2.0 * PI * frequencyHz / SAMPLE_RATE_HZ;

  const double cosW0 = cos(w0);
  const double sinW0 = sin(w0);

  const double alpha =
      (sinW0 / 2.0) *
      sqrt(
          (A + 1.0 / A) *
          (1.0 / slope - 1.0) +
          2.0
      );

  const double beta = 2.0 * sqrt(A) * alpha;

  const double b0 =
      A *
      ((A + 1.0) +
       (A - 1.0) * cosW0 +
       beta);

  const double b1 =
      -2.0 *
      A *
      ((A - 1.0) +
       (A + 1.0) * cosW0);

  const double b2 =
      A *
      ((A + 1.0) +
       (A - 1.0) * cosW0 -
       beta);

  const double a0 =
      (A + 1.0) -
      (A - 1.0) * cosW0 +
      beta;

  const double standardA1 =
      2.0 *
      ((A - 1.0) -
       (A + 1.0) * cosW0);

  const double standardA2 =
      (A + 1.0) -
      (A - 1.0) * cosW0 -
      beta;

  return {
    b0 / a0,
    b1 / a0,
    b2 / a0,
    -standardA1 / a0,
    -standardA2 / a0
  };
}

bool applyBiquad(
    uint16_t firstAddress,
    const SigmaBiquad &coeff
) {
  const uint32_t values[5] = {
    floatToSigma523(coeff.b0),
    floatToSigma523(coeff.b1),
    floatToSigma523(coeff.b2),
    floatToSigma523(coeff.a1),
    floatToSigma523(coeff.a2)
  };

  const bool ok =
      safeloadFive(firstAddress, values);

  if (!ok) {
    dspPresent = false;
  }

  return ok;
}

bool applyStereoFirstOrder(
    uint16_t leftAddress,
    uint16_t rightAddress,
    const uint32_t coeff[3]
) {
  const bool leftOk =
      safeloadThree(leftAddress, coeff);

  const bool rightOk =
      leftOk &&
      safeloadThree(rightAddress, coeff);

  if (!rightOk) {
    dspPresent = false;
  }

  return rightOk;
}

double currentBassFrequencyHz() {
  return BASS_FREQ_OPTIONS_HZ[bassFreqIndex];
}

double currentTrebleFrequencyHz() {
  return TREBLE_FREQ_OPTIONS_HZ[trebleFreqIndex];
}

bool applyLowFilter() {
  const uint32_t *coeff =
      lowFilterOn
      ? LOW_FILTER_ACTIVE
      : FIRST_ORDER_BYPASS;

  const bool ok =
      applyStereoFirstOrder(
          LOW_LEFT_ADDR,
          LOW_RIGHT_ADDR,
          coeff
      );

  Serial.printf(
      "LOW FILTER: %s | %s\n",
      lowFilterOn ? "ON" : "OFF",
      ok ? "OK" : "ERRO"
  );

  return ok;
}

bool applyHighFilter() {
  const uint32_t *coeff =
      highFilterOn
      ? HIGH_FILTER_ACTIVE
      : FIRST_ORDER_BYPASS;

  const bool ok =
      applyStereoFirstOrder(
          HIGH_LEFT_ADDR,
          HIGH_RIGHT_ADDR,
          coeff
      );

  Serial.printf(
      "HIGH FILTER: %s | %s\n",
      highFilterOn ? "ON" : "OFF",
      ok ? "OK" : "ERRO"
  );

  return ok;
}

bool applyBass() {
  const int effectiveBassDb =
      toneDefeatOn ? 0 : bassDb;

  const double frequencyHz =
      currentBassFrequencyHz();

  const bool ok =
      applyBiquad(
          BASS_COEFF_ADDR,
          calculateLowShelf(
              frequencyHz,
              static_cast<double>(effectiveBassDb),
              SHELF_SLOPE
          )
      );

  Serial.printf(
      "BASS: %.0f Hz, %+d dB%s | %s\n",
      frequencyHz,
      effectiveBassDb,
      toneDefeatOn ? " DEFEAT" : "",
      ok ? "OK" : "ERRO"
  );

  return ok;
}

bool applyTreble() {
  const int effectiveTrebleDb =
      toneDefeatOn ? 0 : trebleDb;

  const double frequencyHz =
      currentTrebleFrequencyHz();

  const bool ok =
      applyBiquad(
          TREBLE_COEFF_ADDR,
          calculateHighShelf(
              frequencyHz,
              static_cast<double>(effectiveTrebleDb),
              SHELF_SLOPE
          )
      );

  Serial.printf(
      "TREBLE: %.1f kHz, %+d dB%s | %s\n",
      frequencyHz / 1000.0,
      effectiveTrebleDb,
      toneDefeatOn ? " DEFEAT" : "",
      ok ? "OK" : "ERRO"
  );

  return ok;
}

bool applyToneDefeat() {
  const bool bassOk = applyBass();
  const bool trebleOk =
      bassOk && applyTreble();

  Serial.printf(
      "TONE DEFEAT: %s | %s\n",
      toneDefeatOn ? "ON" : "OFF",
      trebleOk ? "OK" : "ERRO"
  );

  return trebleOk;
}

bool applyVolume() {
  const uint32_t value =
      dbToLinearSigma523(volumeDb);

  const bool ok =
      safeloadTwo(
          VOLUME_LEFT_ADDR,
          value,
          VOLUME_RIGHT_ADDR,
          value
      );

  if (!ok) {
    dspPresent = false;
  }

  Serial.printf(
      "VOLUME: %d dB | %s\n",
      volumeDb,
      ok ? "OK" : "ERRO"
  );

  return ok;
}

bool applyMute() {
  // Neste bloco: 1.0 = audio; 0.0 = mute.
  const uint32_t value =
      floatToSigma523(muted ? 0.0 : 1.0);

  const bool ok =
      safeloadOne(MUTE_ADDR, value);

  if (!ok) {
    dspPresent = false;
  }

  Serial.printf(
      "MUTE: %s | %s\n",
      muted ? "ON" : "OFF",
      ok ? "OK" : "ERRO"
  );

  return ok;
}

bool applyAllSettings() {
  return
      applyLowFilter() &&
      applyToneDefeat() &&
      applyHighFilter() &&
      applyVolume() &&
      applyMute();
}

// ============================================================
// ALTERACAO DOS PARAMETROS
// ============================================================

void markSettingChanged() {
  lastSettingChangeMs = millis();
  settingsDirty = true;
  uiDirty = true;
}

bool changeSelectedValueBy(int steps) {
  if (steps == 0) {
    return false;
  }

  const int direction =
      steps > 0 ? +1 : -1;

  bool changed = false;

  switch (selectedItem) {
    case AudioItem::Volume: {
      const int newValue =
          constrain(
              volumeDb +
              steps * VOLUME_STEP_DB,
              MIN_VOLUME_DB,
              MAX_VOLUME_DB
          );

      if (newValue != volumeDb) {
        volumeDb = newValue;
        changed = true;

        if (dspPresent) {
          applyVolume();
        }
      }
      break;
    }

    case AudioItem::BassGain: {
      const int newValue =
          constrain(
              bassDb +
              steps * TONE_STEP_DB,
              MIN_TONE_DB,
              MAX_TONE_DB
          );

      if (newValue != bassDb) {
        bassDb = newValue;
        changed = true;

        if (dspPresent && !toneDefeatOn) {
          applyBass();
        }
      }
      break;
    }

    case AudioItem::BassFreq: {
      const uint8_t newIndex =
          direction > 0 ? 1 : 0;

      if (newIndex != bassFreqIndex) {
        bassFreqIndex = newIndex;
        changed = true;

        if (dspPresent && !toneDefeatOn) {
          applyBass();
        }
      }
      break;
    }

    case AudioItem::TrebleGain: {
      const int newValue =
          constrain(
              trebleDb +
              steps * TONE_STEP_DB,
              MIN_TONE_DB,
              MAX_TONE_DB
          );

      if (newValue != trebleDb) {
        trebleDb = newValue;
        changed = true;

        if (dspPresent && !toneDefeatOn) {
          applyTreble();
        }
      }
      break;
    }

    case AudioItem::TrebleFreq: {
      const uint8_t newIndex =
          direction > 0 ? 1 : 0;

      if (newIndex != trebleFreqIndex) {
        trebleFreqIndex = newIndex;
        changed = true;

        if (dspPresent && !toneDefeatOn) {
          applyTreble();
        }
      }
      break;
    }

    case AudioItem::ToneDefeat: {
      const bool newState =
          direction > 0;

      if (newState != toneDefeatOn) {
        toneDefeatOn = newState;
        changed = true;

        if (dspPresent) {
          applyToneDefeat();
        }
      }
      break;
    }

    case AudioItem::LowFilter: {
      const bool newState =
          direction > 0;

      if (newState != lowFilterOn) {
        lowFilterOn = newState;
        changed = true;

        if (dspPresent) {
          applyLowFilter();
        }
      }
      break;
    }

    case AudioItem::HighFilter: {
      const bool newState =
          direction > 0;

      if (newState != highFilterOn) {
        highFilterOn = newState;
        changed = true;

        if (dspPresent) {
          applyHighFilter();
        }
      }
      break;
    }
  }

  if (changed) {
    markSettingChanged();
  }

  return changed;
}

void selectNextItem() {
  const uint8_t next =
      (static_cast<uint8_t>(selectedItem) + 1) %
      AUDIO_ITEM_COUNT;

  selectedItem =
      static_cast<AudioItem>(next);

  uiDirty = true;
}

void toggleMute() {
  muted = !muted;

  if (dspPresent) {
    applyMute();
  }

  settingsDirty = true;
  lastSettingChangeMs = millis();
  uiDirty = true;
}

// ============================================================
// BOTAO DO ENCODER
// ============================================================

void serviceEncoderButton() {
  static bool lastReading = HIGH;
  static bool stableState = HIGH;
  static unsigned long readingChangedAt = 0;
  static unsigned long pressedAt = 0;
  static bool longPressHandled = false;

  const bool reading =
      digitalRead(ENC_SW);

  if (reading != lastReading) {
    lastReading = reading;
    readingChangedAt = millis();
  }

  if (
      millis() - readingChangedAt <
      BUTTON_DEBOUNCE_MS
  ) {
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

  if (
      stableState == LOW &&
      !longPressHandled &&
      millis() - pressedAt >= LONG_PRESS_MS
  ) {
    longPressHandled = true;
    toggleMute();
  }
}

// ============================================================
// PREFERENCES
// ============================================================

void loadSettings() {
  preferences.begin("tsa1701", false);

  volumeDb =
      constrain(
          preferences.getInt(
              "volumeDb",
              -30
          ),
          MIN_VOLUME_DB,
          MAX_VOLUME_DB
      );

  bassDb =
      constrain(
          preferences.getInt(
              "bassDb",
              0
          ),
          MIN_TONE_DB,
          MAX_TONE_DB
      );

  trebleDb =
      constrain(
          preferences.getInt(
              "trebleDb",
              0
          ),
          MIN_TONE_DB,
          MAX_TONE_DB
      );

  bassFreqIndex =
      constrain(
          static_cast<int>(
              preferences.getUChar(
                  "bassFreq",
                  0
              )
          ),
          0,
          1
      );

  trebleFreqIndex =
      constrain(
          static_cast<int>(
              preferences.getUChar(
                  "trebFreq",
                  0
              )
          ),
          0,
          1
      );

  toneDefeatOn =
      preferences.getBool(
          "toneDef",
          false
      );

  lowFilterOn =
      preferences.getBool(
          "lowOn",
          false
      );

  highFilterOn =
      preferences.getBool(
          "highOn",
          false
      );

  // O sistema arranca sempre sem mute.
  muted = false;
}

void saveSettingsWhenIdle() {
  if (
      !settingsDirty ||
      millis() - lastSettingChangeMs < 2000
  ) {
    return;
  }

  preferences.putInt(
      "volumeDb",
      volumeDb
  );

  preferences.putInt(
      "bassDb",
      bassDb
  );

  preferences.putInt(
      "trebleDb",
      trebleDb
  );

  preferences.putUChar(
      "bassFreq",
      bassFreqIndex
  );

  preferences.putUChar(
      "trebFreq",
      trebleFreqIndex
  );

  preferences.putBool(
      "toneDef",
      toneDefeatOn
  );

  preferences.putBool(
      "lowOn",
      lowFilterOn
  );

  preferences.putBool(
      "highOn",
      highFilterOn
  );

  settingsDirty = false;
}

// ============================================================
// INTERFACE LVGL
// ============================================================

Board *board = nullptr;

lv_obj_t *titleLabel = nullptr;
lv_obj_t *dspStatusLabel = nullptr;
lv_obj_t *muteButton = nullptr;
lv_obj_t *muteButtonLabel = nullptr;

lv_obj_t *selectedTitleLabel = nullptr;
lv_obj_t *selectedValueLabel = nullptr;
lv_obj_t *selectedSubtitleLabel = nullptr;
lv_obj_t *valueBar = nullptr;

lv_obj_t *minusButton = nullptr;
lv_obj_t *plusButton = nullptr;

lv_obj_t *cards[AUDIO_ITEM_COUNT] = {};
lv_obj_t *cardTitleLabels[AUDIO_ITEM_COUNT] = {};
lv_obj_t *cardValueLabels[AUDIO_ITEM_COUNT] = {};

volatile int touchRequestedItem = -1;
volatile int touchDelta = 0;
volatile bool touchMuteRequested = false;

const char *itemName(AudioItem item) {
  switch (item) {
    case AudioItem::Volume:
      return "VOLUME";

    case AudioItem::BassGain:
      return "BASS";

    case AudioItem::BassFreq:
      return "BASS FREQ";

    case AudioItem::TrebleGain:
      return "TREBLE";

    case AudioItem::TrebleFreq:
      return "TREBLE FREQ";

    case AudioItem::ToneDefeat:
      return "TONE DEFEAT";

    case AudioItem::LowFilter:
      return "LOW FILTER";

    case AudioItem::HighFilter:
      return "HIGH FILTER";
  }

  return "";
}

void formatSignedDb(
    char *buffer,
    size_t size,
    int value
) {
  if (value > 0) {
    snprintf(
        buffer,
        size,
        "+%d dB",
        value
    );
  } else {
    snprintf(
        buffer,
        size,
        "%d dB",
        value
    );
  }
}

void formatItemValue(
    AudioItem item,
    char *valueBuffer,
    size_t valueSize,
    char *subtitleBuffer,
    size_t subtitleSize
) {
  valueBuffer[0] = '\0';
  subtitleBuffer[0] = '\0';

  switch (item) {
    case AudioItem::Volume:
      snprintf(
          valueBuffer,
          valueSize,
          "%d dB",
          volumeDb
      );

      snprintf(
          subtitleBuffer,
          subtitleSize,
          "MASTER VOLUME"
      );
      break;

    case AudioItem::BassGain:
      formatSignedDb(
          valueBuffer,
          valueSize,
          bassDb
      );

      snprintf(
          subtitleBuffer,
          subtitleSize,
          "%.0f Hz%s",
          currentBassFrequencyHz(),
          toneDefeatOn ? "  DEFEAT" : ""
      );
      break;

    case AudioItem::BassFreq:
      snprintf(
          valueBuffer,
          valueSize,
          "%.0f Hz",
          currentBassFrequencyHz()
      );

      snprintf(
          subtitleBuffer,
          subtitleSize,
          "LOW SHELF%s",
          toneDefeatOn ? "  DEFEAT" : ""
      );
      break;

    case AudioItem::TrebleGain:
      formatSignedDb(
          valueBuffer,
          valueSize,
          trebleDb
      );

      snprintf(
          subtitleBuffer,
          subtitleSize,
          "%.1f kHz%s",
          currentTrebleFrequencyHz() / 1000.0,
          toneDefeatOn ? "  DEFEAT" : ""
      );
      break;

    case AudioItem::TrebleFreq:
      snprintf(
          valueBuffer,
          valueSize,
          "%.1f kHz",
          currentTrebleFrequencyHz() / 1000.0
      );

      snprintf(
          subtitleBuffer,
          subtitleSize,
          "HIGH SHELF%s",
          toneDefeatOn ? "  DEFEAT" : ""
      );
      break;

    case AudioItem::ToneDefeat:
      snprintf(
          valueBuffer,
          valueSize,
          "%s",
          toneDefeatOn ? "ON" : "OFF"
      );

      snprintf(
          subtitleBuffer,
          subtitleSize,
          "BASS E TREBLE A 0 dB"
      );
      break;

    case AudioItem::LowFilter:
      snprintf(
          valueBuffer,
          valueSize,
          "%s",
          lowFilterOn ? "ON" : "OFF"
      );

      snprintf(
          subtitleBuffer,
          subtitleSize,
          "HPF 20 Hz / 6 dB OIT"
      );
      break;

    case AudioItem::HighFilter:
      snprintf(
          valueBuffer,
          valueSize,
          "%s",
          highFilterOn ? "ON" : "OFF"
      );

      snprintf(
          subtitleBuffer,
          subtitleSize,
          "LPF 7 kHz / 6 dB OIT"
      );
      break;
  }
}

int itemBarValue(AudioItem item) {
  switch (item) {
    case AudioItem::Volume:
      return
          map(
              volumeDb,
              MIN_VOLUME_DB,
              MAX_VOLUME_DB,
              0,
              100
          );

    case AudioItem::BassGain:
      return
          map(
              bassDb,
              MIN_TONE_DB,
              MAX_TONE_DB,
              0,
              100
          );

    case AudioItem::BassFreq:
      return bassFreqIndex ? 100 : 0;

    case AudioItem::TrebleGain:
      return
          map(
              trebleDb,
              MIN_TONE_DB,
              MAX_TONE_DB,
              0,
              100
          );

    case AudioItem::TrebleFreq:
      return trebleFreqIndex ? 100 : 0;

    case AudioItem::ToneDefeat:
      return toneDefeatOn ? 100 : 0;

    case AudioItem::LowFilter:
      return lowFilterOn ? 100 : 0;

    case AudioItem::HighFilter:
      return highFilterOn ? 100 : 0;
  }

  return 0;
}

void cardEventCallback(lv_event_t *event) {
  if (
      lv_event_get_code(event) !=
      LV_EVENT_CLICKED
  ) {
    return;
  }

  const intptr_t index =
      reinterpret_cast<intptr_t>(
          lv_event_get_user_data(event)
      );

  touchRequestedItem =
      static_cast<int>(index);
}

void minusEventCallback(lv_event_t *event) {
  if (
      lv_event_get_code(event) ==
      LV_EVENT_CLICKED
  ) {
    touchDelta--;
  }
}

void plusEventCallback(lv_event_t *event) {
  if (
      lv_event_get_code(event) ==
      LV_EVENT_CLICKED
  ) {
    touchDelta++;
  }
}

void muteEventCallback(lv_event_t *event) {
  if (
      lv_event_get_code(event) ==
      LV_EVENT_CLICKED
  ) {
    touchMuteRequested = true;
  }
}

void styleButton(
    lv_obj_t *button,
    uint32_t background,
    uint32_t border
) {
  lv_obj_set_style_bg_color(
      button,
      lv_color_hex(background),
      LV_PART_MAIN
  );

  lv_obj_set_style_bg_opa(
      button,
      LV_OPA_COVER,
      LV_PART_MAIN
  );

  lv_obj_set_style_border_color(
      button,
      lv_color_hex(border),
      LV_PART_MAIN
  );

  lv_obj_set_style_border_width(
      button,
      2,
      LV_PART_MAIN
  );

  lv_obj_set_style_radius(
      button,
      12,
      LV_PART_MAIN
  );

  lv_obj_set_style_shadow_width(
      button,
      0,
      LV_PART_MAIN
  );
}

void createAudioUI() {
  lv_obj_t *screen = lv_scr_act();

  lv_obj_clear_flag(
      screen,
      LV_OBJ_FLAG_SCROLLABLE
  );

  lv_obj_set_style_bg_color(
      screen,
      lv_color_hex(0x071117),
      LV_PART_MAIN
  );

  lv_obj_set_style_bg_opa(
      screen,
      LV_OPA_COVER,
      LV_PART_MAIN
  );

  // Cabecalho.
  titleLabel =
      lv_label_create(screen);

  lv_label_set_text(
      titleLabel,
      "AUDIO CONTROL"
  );

  lv_obj_set_style_text_font(
      titleLabel,
      &lv_font_montserrat_30,
      LV_PART_MAIN
  );

  lv_obj_set_style_text_color(
      titleLabel,
      lv_color_hex(0xF2F7F9),
      LV_PART_MAIN
  );

  lv_obj_align(
      titleLabel,
      LV_ALIGN_TOP_LEFT,
      20,
      14
  );

  dspStatusLabel =
      lv_label_create(screen);

  lv_obj_set_style_text_font(
      dspStatusLabel,
      &lv_font_montserrat_16,
      LV_PART_MAIN
  );

  lv_obj_align(
      dspStatusLabel,
      LV_ALIGN_TOP_MID,
      80,
      23
  );

  muteButton =
      lv_btn_create(screen);

  lv_obj_set_size(
      muteButton,
      110,
      42
  );

  lv_obj_align(
      muteButton,
      LV_ALIGN_TOP_RIGHT,
      -18,
      10
  );

  styleButton(
      muteButton,
      0x26343C,
      0x536773
  );

  lv_obj_add_event_cb(
      muteButton,
      muteEventCallback,
      LV_EVENT_CLICKED,
      nullptr
  );

  muteButtonLabel =
      lv_label_create(muteButton);

  lv_obj_set_style_text_font(
      muteButtonLabel,
      &lv_font_montserrat_16,
      LV_PART_MAIN
  );

  lv_obj_center(muteButtonLabel);

  // Area principal.
  selectedTitleLabel =
      lv_label_create(screen);

  lv_obj_set_style_text_font(
      selectedTitleLabel,
      &lv_font_montserrat_16,
      LV_PART_MAIN
  );

  lv_obj_set_style_text_color(
      selectedTitleLabel,
      lv_color_hex(0x7FD7E5),
      LV_PART_MAIN
  );

  lv_obj_align(
      selectedTitleLabel,
      LV_ALIGN_TOP_MID,
      0,
      72
  );

  selectedValueLabel =
      lv_label_create(screen);

  lv_obj_set_style_text_font(
      selectedValueLabel,
      &lv_font_montserrat_30,
      LV_PART_MAIN
  );

  lv_obj_set_style_text_color(
      selectedValueLabel,
      lv_color_hex(0xFFFFFF),
      LV_PART_MAIN
  );

  lv_obj_align(
      selectedValueLabel,
      LV_ALIGN_TOP_MID,
      0,
      105
  );

  selectedSubtitleLabel =
      lv_label_create(screen);

  lv_obj_set_style_text_font(
      selectedSubtitleLabel,
      &lv_font_montserrat_16,
      LV_PART_MAIN
  );

  lv_obj_set_style_text_color(
      selectedSubtitleLabel,
      lv_color_hex(0x9DB1BC),
      LV_PART_MAIN
  );

  lv_obj_align(
      selectedSubtitleLabel,
      LV_ALIGN_TOP_MID,
      0,
      148
  );

  valueBar =
      lv_bar_create(screen);

  lv_obj_set_size(
      valueBar,
      470,
      22
  );

  lv_bar_set_range(
      valueBar,
      0,
      100
  );

  lv_obj_align(
      valueBar,
      LV_ALIGN_TOP_MID,
      0,
      184
  );

  lv_obj_set_style_bg_color(
      valueBar,
      lv_color_hex(0x1C2C35),
      LV_PART_MAIN
  );

  lv_obj_set_style_bg_color(
      valueBar,
      lv_color_hex(0x44B9C9),
      LV_PART_INDICATOR
  );

  lv_obj_set_style_radius(
      valueBar,
      8,
      LV_PART_MAIN
  );

  lv_obj_set_style_radius(
      valueBar,
      8,
      LV_PART_INDICATOR
  );

  // Botao menos.
  minusButton =
      lv_btn_create(screen);

  lv_obj_set_size(
      minusButton,
      70,
      58
  );

  lv_obj_align(
      minusButton,
      LV_ALIGN_TOP_LEFT,
      38,
      124
  );

  styleButton(
      minusButton,
      0x17262E,
      0x3D5966
  );

  lv_obj_add_event_cb(
      minusButton,
      minusEventCallback,
      LV_EVENT_CLICKED,
      nullptr
  );

  lv_obj_t *minusLabel =
      lv_label_create(minusButton);

  lv_label_set_text(
      minusLabel,
      "-"
  );

  lv_obj_set_style_text_font(
      minusLabel,
      &lv_font_montserrat_30,
      LV_PART_MAIN
  );

  lv_obj_center(minusLabel);

  // Botao mais.
  plusButton =
      lv_btn_create(screen);

  lv_obj_set_size(
      plusButton,
      70,
      58
  );

  lv_obj_align(
      plusButton,
      LV_ALIGN_TOP_RIGHT,
      -38,
      124
  );

  styleButton(
      plusButton,
      0x17262E,
      0x3D5966
  );

  lv_obj_add_event_cb(
      plusButton,
      plusEventCallback,
      LV_EVENT_CLICKED,
      nullptr
  );

  lv_obj_t *plusLabel =
      lv_label_create(plusButton);

  lv_label_set_text(
      plusLabel,
      "+"
  );

  lv_obj_set_style_text_font(
      plusLabel,
      &lv_font_montserrat_30,
      LV_PART_MAIN
  );

  lv_obj_center(plusLabel);

  // Cartoes: 4 colunas x 2 linhas.
  constexpr int cardWidth = 185;
  constexpr int cardHeight = 92;
  constexpr int firstX = 12;
  constexpr int gapX = 10;
  constexpr int firstY = 265;
  constexpr int gapY = 10;

  for (
      uint8_t i = 0;
      i < AUDIO_ITEM_COUNT;
      ++i
  ) {
    const int column = i % 4;
    const int row = i / 4;

    cards[i] =
        lv_obj_create(screen);

    lv_obj_set_size(
        cards[i],
        cardWidth,
        cardHeight
    );

    lv_obj_set_pos(
        cards[i],
        firstX +
        column * (cardWidth + gapX),
        firstY +
        row * (cardHeight + gapY)
    );

    lv_obj_clear_flag(
        cards[i],
        LV_OBJ_FLAG_SCROLLABLE
    );

    lv_obj_add_flag(
        cards[i],
        LV_OBJ_FLAG_CLICKABLE
    );

    lv_obj_set_style_pad_all(
        cards[i],
        10,
        LV_PART_MAIN
    );

    lv_obj_set_style_radius(
        cards[i],
        12,
        LV_PART_MAIN
    );

    lv_obj_add_event_cb(
        cards[i],
        cardEventCallback,
        LV_EVENT_CLICKED,
        reinterpret_cast<void *>(
            static_cast<intptr_t>(i)
        )
    );

    cardTitleLabels[i] =
        lv_label_create(cards[i]);

    lv_label_set_text(
        cardTitleLabels[i],
        itemName(
            static_cast<AudioItem>(i)
        )
    );

    lv_obj_set_style_text_font(
        cardTitleLabels[i],
        &lv_font_montserrat_16,
        LV_PART_MAIN
    );

    lv_obj_align(
        cardTitleLabels[i],
        LV_ALIGN_TOP_LEFT,
        0,
        0
    );

    cardValueLabels[i] =
        lv_label_create(cards[i]);

    lv_obj_set_style_text_font(
        cardValueLabels[i],
        &lv_font_montserrat_16,
        LV_PART_MAIN
    );

    lv_obj_align(
        cardValueLabels[i],
        LV_ALIGN_BOTTOM_LEFT,
        0,
        0
    );
  }
}

void updateAudioUI() {
  char mainValue[40];
  char mainSubtitle[80];

  formatItemValue(
      selectedItem,
      mainValue,
      sizeof(mainValue),
      mainSubtitle,
      sizeof(mainSubtitle)
  );

  lvgl_port_lock(-1);

  lv_label_set_text(
      selectedTitleLabel,
      itemName(selectedItem)
  );

  lv_label_set_text(
      selectedValueLabel,
      mainValue
  );

  lv_label_set_text(
      selectedSubtitleLabel,
      mainSubtitle
  );

  lv_bar_set_value(
      valueBar,
      itemBarValue(selectedItem),
      LV_ANIM_OFF
  );

  if (dspPresent) {
    lv_label_set_text(
        dspStatusLabel,
        "DSP 0x34  ONLINE"
    );

    lv_obj_set_style_text_color(
        dspStatusLabel,
        lv_color_hex(0x74E09A),
        LV_PART_MAIN
    );
  } else {
    lv_label_set_text(
        dspStatusLabel,
        "DSP 0x34  OFFLINE"
    );

    lv_obj_set_style_text_color(
        dspStatusLabel,
        lv_color_hex(0xFF8A80),
        LV_PART_MAIN
    );
  }

  lv_label_set_text(
      muteButtonLabel,
      muted ? "MUTE ON" : "MUTE"
  );

  if (muted) {
    lv_obj_set_style_bg_color(
        muteButton,
        lv_color_hex(0xA62F35),
        LV_PART_MAIN
    );

    lv_obj_set_style_border_color(
        muteButton,
        lv_color_hex(0xFF777E),
        LV_PART_MAIN
    );
  } else {
    lv_obj_set_style_bg_color(
        muteButton,
        lv_color_hex(0x26343C),
        LV_PART_MAIN
    );

    lv_obj_set_style_border_color(
        muteButton,
        lv_color_hex(0x536773),
        LV_PART_MAIN
    );
  }

  for (
      uint8_t i = 0;
      i < AUDIO_ITEM_COUNT;
      ++i
  ) {
    char cardValue[40];
    char ignoredSubtitle[80];

    const AudioItem cardItem =
        static_cast<AudioItem>(i);

    formatItemValue(
        cardItem,
        cardValue,
        sizeof(cardValue),
        ignoredSubtitle,
        sizeof(ignoredSubtitle)
    );

    lv_label_set_text(
        cardValueLabels[i],
        cardValue
    );

    const bool selected =
        i ==
        static_cast<uint8_t>(selectedItem);

    lv_obj_set_style_bg_color(
        cards[i],
        lv_color_hex(
            selected
            ? 0x163E49
            : 0x111E25
        ),
        LV_PART_MAIN
    );

    lv_obj_set_style_bg_opa(
        cards[i],
        LV_OPA_COVER,
        LV_PART_MAIN
    );

    lv_obj_set_style_border_width(
        cards[i],
        selected ? 3 : 1,
        LV_PART_MAIN
    );

    lv_obj_set_style_border_color(
        cards[i],
        lv_color_hex(
            selected
            ? 0x51D1E3
            : 0x2E4652
        ),
        LV_PART_MAIN
    );

    lv_obj_set_style_text_color(
        cardTitleLabels[i],
        lv_color_hex(
            selected
            ? 0xA9F2FC
            : 0x9CB0BA
        ),
        LV_PART_MAIN
    );

    lv_obj_set_style_text_color(
        cardValueLabels[i],
        lv_color_hex(0xFFFFFF),
        LV_PART_MAIN
    );
  }

  lvgl_port_unlock();

  uiDirty = false;
}

// ============================================================
// PEDIDOS DO TOUCH
// ============================================================

void serviceTouchRequests() {
  if (touchRequestedItem >= 0) {
    const int requested =
        touchRequestedItem;

    touchRequestedItem = -1;

    if (
        requested >= 0 &&
        requested < AUDIO_ITEM_COUNT
    ) {
      selectedItem =
          static_cast<AudioItem>(requested);

      uiDirty = true;
    }
  }

  if (touchDelta != 0) {
    int delta = touchDelta;
    touchDelta = 0;

    delta =
        constrain(
            delta,
            -10,
            10
        );

    changeSelectedValueBy(delta);
  }

  if (touchMuteRequested) {
    touchMuteRequested = false;
    toggleMute();
  }
}

// ============================================================
// INICIALIZACAO DO DISPLAY
// ============================================================

bool initializeDisplay() {
  Serial.println("A iniciar display...");

  board = new Board();
  board->init();

#if LVGL_PORT_AVOID_TEARING_MODE
  auto lcd = board->getLCD();

  lcd->configFrameBufferNumber(
      LVGL_PORT_DISP_BUFFER_NUM
  );

#if ESP_PANEL_DRIVERS_BUS_ENABLE_RGB && CONFIG_IDF_TARGET_ESP32S3
  auto lcdBus = lcd->getBus();

  if (
      lcdBus->getBasicAttributes().type ==
      ESP_PANEL_BUS_TYPE_RGB
  ) {
    static_cast<BusRGB *>(lcdBus)
        ->configRGB_BounceBufferSize(
            lcd->getFrameWidth() * 10
        );
  }
#endif
#endif

  if (!board->begin()) {
    Serial.println(
        "ERRO: board->begin() falhou"
    );

    return false;
  }

  if (
      !lvgl_port_init(
          board->getLCD(),
          board->getTouch()
      )
  ) {
    Serial.println(
        "ERRO: lvgl_port_init() falhou"
    );

    return false;
  }

  lvgl_port_lock(-1);
  createAudioUI();
  lvgl_port_unlock();

  uiDirty = true;

  Serial.println("Display pronto");
  return true;
}

// ============================================================
// SETUP E LOOP
// ============================================================

void setup() {
  Serial.begin(115200);
  delay(200);

  Serial.println();
  Serial.println(
      "VIEWE + ADAU1701 AUDIO MENU"
  );

  loadSettings();

  pinMode(
      ENC_A,
      INPUT_PULLUP
  );

  pinMode(
      ENC_B,
      INPUT_PULLUP
  );

  pinMode(
      ENC_SW,
      INPUT_PULLUP
  );

  const uint8_t initialA =
      digitalRead(ENC_A);

  const uint8_t initialB =
      digitalRead(ENC_B);

  isrPreviousAB =
      static_cast<uint8_t>(
          (initialA << 1) |
          initialB
      );

  attachInterrupt(
      digitalPinToInterrupt(ENC_A),
      encoderISR,
      CHANGE
  );

  attachInterrupt(
      digitalPinToInterrupt(ENC_B),
      encoderISR,
      CHANGE
  );

  if (!initializeDisplay()) {
    while (true) {
      delay(1000);
    }
  }

  updateAudioUI();

  // O touch usa o I2C interno da placa.
  // O ADAU1701 fica no segundo controlador I2C.
  DSPWire.begin(
      DSP_SDA,
      DSP_SCL,
      100000
  );

  // Margem para o SELFBOOT da EEPROM do ADAU1701.
  delay(800);

  dspPresent =
      i2cDevicePresent(
          DSPWire,
          ADAU_ADDR
      );

  Serial.printf(
      "ADAU1701 em 0x%02X: %s\n",
      ADAU_ADDR,
      dspPresent
      ? "OK"
      : "NAO ENCONTRADO"
  );

  if (dspPresent) {
    delay(20);

    const bool ok =
        applyAllSettings();

    Serial.printf(
        "Parametros iniciais: %s\n",
        ok ? "OK" : "ERRO"
    );
  }

  uiDirty = true;
}

void loop() {
  consumeEncoderTransitions();
  serviceEncoderButton();
  serviceTouchRequests();

  if (pendingEncoderSteps != 0) {
    const int steps =
        pendingEncoderSteps;

    pendingEncoderSteps = 0;

    changeSelectedValueBy(steps);
  }

  saveSettingsWhenIdle();

  // Permite ligar a TSA1701 depois do ESP32.
  static unsigned long lastDspRetry = 0;

  if (
      !dspPresent &&
      millis() - lastDspRetry >= 2000
  ) {
    lastDspRetry = millis();

    dspPresent =
        i2cDevicePresent(
            DSPWire,
            ADAU_ADDR
        );

    if (dspPresent) {
      Serial.println(
          "DSP encontrado; a aplicar parametros"
      );

      applyAllSettings();
    }

    uiDirty = true;
  }

  // Atualiza o ecrã fora das interrupcoes.
  static unsigned long lastUiRefresh = 0;

  if (
      uiDirty &&
      millis() - lastUiRefresh >= 25
  ) {
    lastUiRefresh = millis();
    updateAudioUI();
  }

  delay(1);
}
