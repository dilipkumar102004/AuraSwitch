#include <Wire.h>
#include <AuraSwitch_inferencing.h>

#define APDS_ADDR            0x39
#define CONFIDENCE_THRESHOLD 0.65f
#define TRIGGER_THRESHOLD    45     // Same threshold used in record_auraswitch.py
#define PRE_TRIGGER_FRAMES   15     // Same 15-frame pre-buffer used in recording
#define TOTAL_FRAMES         75     // 1500ms @ 50Hz

float pre_buf[PRE_TRIGGER_FRAMES * 4];
float inference_buf[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
uint8_t last_u = 0, last_d = 0, last_l = 0, last_r = 0;

bool capturing = false;
uint16_t capture_idx = 0;
unsigned long cooldown_until = 0;

void writeRegister(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(APDS_ADDR);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

uint8_t readRegister(uint8_t reg) {
  Wire.beginTransmission(APDS_ADDR);
  Wire.write(reg);
  Wire.endTransmission(false);
  Wire.requestFrom(APDS_ADDR, 1);
  return Wire.available() ? Wire.read() : 0xFF;
}

void readFIFOBlock(uint8_t *buf) {
  Wire.beginTransmission(APDS_ADDR);
  Wire.write(0xFC);
  Wire.endTransmission(false);
  Wire.requestFrom(APDS_ADDR, 4);
  for (int i = 0; i < 4; i++) {
    buf[i] = Wire.available() ? Wire.read() : 0;
  }
}

void runAlignedInference() {
  signal_t signal;
  numpy::signal_from_buffer(inference_buf, EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, &signal);

  ei_impulse_result_t result = { 0 };
  if (run_classifier(&signal, &result, false) != EI_IMPULSE_OK) {
    return;
  }

  // Find top 2 predictions for clear diagnostics
  size_t best_ix = 0, second_ix = 1;
  if (result.classification[1].value > result.classification[0].value) {
    best_ix = 1;
    second_ix = 0;
  }
  for (size_t ix = 2; ix < EI_CLASSIFIER_LABEL_COUNT; ix++) {
    if (result.classification[ix].value > result.classification[best_ix].value) {
      second_ix = best_ix;
      best_ix = ix;
    } else if (result.classification[ix].value > result.classification[second_ix].value) {
      second_ix = ix;
    }
  }

  const char* best_label = result.classification[best_ix].label;
  float best_score = result.classification[best_ix].value;

  if (best_score >= CONFIDENCE_THRESHOLD && strcmp(best_label, "idle") != 0) {
    Serial.print("ACTION:");
    Serial.print(best_label);
    Serial.print(" (");
    Serial.print(best_score * 100.0f, 0);
    Serial.print("% | 2nd: ");
    Serial.print(result.classification[second_ix].label);
    Serial.print(" ");
    Serial.print(result.classification[second_ix].value * 100.0f, 0);
    Serial.println("%)");
  } else {
    Serial.print("LOW_CONF: ");
    Serial.print(best_label);
    Serial.print(" (");
    Serial.print(best_score * 100.0f, 0);
    Serial.println("%)");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Wire.begin(21, 22);
  Wire.setClock(400000);

  writeRegister(0x80, 0x00);
  delay(10);
  writeRegister(0x8F, 0x01);
  writeRegister(0x90, 0x00);
  writeRegister(0xA0, 0x00);
  writeRegister(0xA1, 0x00);
  writeRegister(0xA2, 0x00);
  writeRegister(0xA3, 0x20);
  writeRegister(0x80, 0x45);
  writeRegister(0xAB, 0x01);

  memset(pre_buf, 0, sizeof(pre_buf));
  Serial.println("AuraSwitch Aligned Trigger Ready");
}

void loop() {
  uint64_t next_tick = micros() + 20000; // Exact 50Hz (20ms)

  if ((readRegister(0xAB) & 0x01) == 0) {
    writeRegister(0xAB, 0x01);
  }

  uint8_t fifo_level = readRegister(0xAE);
  if (fifo_level > 0) {
    uint8_t fifo[4];
    while (fifo_level > 0) {
      readFIFOBlock(fifo);
      last_u = fifo[0];
      last_d = fifo[1];
      last_l = fifo[2];
      last_r = fifo[3];
      fifo_level--;
    }
  }

  uint16_t signal_sum = (uint16_t)last_u + last_d + last_l + last_r;

  if (!capturing) {
    // Maintain 15-frame pre-trigger ring buffer
    memmove(pre_buf, pre_buf + 4, (PRE_TRIGGER_FRAMES - 1) * 4 * sizeof(float));
    size_t p_idx = (PRE_TRIGGER_FRAMES - 1) * 4;
    pre_buf[p_idx + 0] = (float)last_u;
    pre_buf[p_idx + 1] = (float)last_d;
    pre_buf[p_idx + 2] = (float)last_l;
    pre_buf[p_idx + 3] = (float)last_r;

    // Trigger capture identically to record_auraswitch.py when hand enters
    if (millis() > cooldown_until && signal_sum >= TRIGGER_THRESHOLD) {
      memcpy(inference_buf, pre_buf, PRE_TRIGGER_FRAMES * 4 * sizeof(float));
      capture_idx = PRE_TRIGGER_FRAMES;
      capturing = true;
    }
  } else {
    // Capture remaining 60 frames (1.2s) so swipe aligns at frames 15..35
    size_t idx = capture_idx * 4;
    inference_buf[idx + 0] = (float)last_u;
    inference_buf[idx + 1] = (float)last_d;
    inference_buf[idx + 2] = (float)last_l;
    inference_buf[idx + 3] = (float)last_r;
    capture_idx++;

    if (capture_idx >= TOTAL_FRAMES) {
      runAlignedInference();
      capturing = false;
      cooldown_until = millis() + 400; // Brief settle time before next swipe
    }
  }

  while (micros() < next_tick) {}
}
