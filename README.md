### Project Details
- **a. Project Title:** AuraSwitch: Edge AI Touchless Hand Gesture Controller
- **b. Team Members:**
  - Dilip Kumar — `[1BM26SCS001]`
  - `Thanushree V` — `[1BM26SCS012]`
  - `[Ananya B T]` — `[1BM26SCS004]`
- **c. Project Guide:** `[Dr.Umadevi V]`, `[Professor]`, Dept. of CSE, BMSCE
- **d. College Affiliation:** Postgraduate, 1st semester, Department of Computer Science and Engineering, B.M.S. College of Engineering, P.O. Box No.: 1908, Bull Temple Road, Bengaluru, Karnataka, 560019, India
- **e. Project Duration:** Oct-2026 to Jan-2027.

# AuraSwitch: Edge AI Touchless Hand Gesture Controller

**AuraSwitch** is a low-latency, fully offline Edge AI hand gesture recognition system built on an **ESP32 WROOM** microcontroller and an **APDS-9960** optical gesture sensor. It runs a quantized (`int8`) **1D Convolutional Neural Network (1D CNN)** directly on-device via Edge Impulse's **EON™ Compiler** to control macOS system actions (presentation slides, volume, and media playback) in real time with zero cloud dependency.

---

## Features
- **On-Device TinyML Inference:** Runs a compressed `int8` 1D CNN in **`6 ms`** using only **`5.2 KB` RAM** and **`35.1 KB` Flash**.
- **Bare-Metal I2C Sensor Driver:** Reads 4-directional IR photodiode FIFO bursts (`0xFC–0xFF`) directly over I2C (`400 kHz`) at an exact **50 Hz** sampling rate.
- **Motion-Aligned Windowing:** Uses a 15-frame (`300 ms`) pre-trigger ring buffer + 60 post-trigger frames (`1,200 ms`) so live inference matches training data alignment identically.
- **Confidence Gating:** Suppresses uncertain movements (`< 65%` Softmax confidence) as `LOW_CONF` to prevent accidental desktop triggers.
- **Zero-Cloud Host Automation:** Maps recognized gestures to native macOS `osascript` commands via USB serial (`115200` baud).

---

## Supported Gestures & Default Mappings

| Gesture | macOS Action | Shortcut / Command |
| :--- | :--- | :--- |
| `swipe_right` | Next Slide | Right Arrow (`key code 124`) |
| `swipe_left` | Previous Slide | Left Arrow (`key code 123`) |
| `swipe_up` | Volume Up | System Volume `+10%` |
| `swipe_down` | Volume Down | System Volume `-10%` |
| `hover` | Play / Pause | Spacebar (`key code 49`, 1.5s debounce) |
| `idle` | Standby | No action |

---

## Hardware & Wiring

- **Microcontroller:** ESP32 WROOM Dev Module
- **Sensor:** APDS-9960 Optical Gesture Sensor (I2C address `0x39`)
- **Logic Level:** **3.3V** (do **not** connect to 5V)

| APDS-9960 Pin | ESP32 WROOM Pin | Purpose |
| :--- | :--- | :--- |
| `VCC` | `3V3` | 3.3V Power Supply |
| `GND` | `GND` | Common Ground |
| `SDA` | `GPIO 21` | I2C Serial Data (`400 kHz`) |
| `SCL` | `GPIO 22` | I2C Serial Clock (`400 kHz`) |

---

## System Architecture

```text
┌───────────────────┐   I2C (400kHz)   ┌──────────────────────────────────────────┐   USB Serial    ┌──────────────────────────┐
│  APDS-9960 Sensor │ ───────────────► │           ESP32 WROOM Edge Board         │ ──────────────► │   macOS Host Controller  │
│  4 IR Photodiodes │  SDA=21, SCL=22  │  1. 50Hz FIFO Burst Driver (0xFC–0xFF)  │   115200 baud   │  (auraswitch_mapper.py)  │
│  (U, D, L, R)     │                  │  2. 15-Frame Pre-Trigger Ring Buffer     │  "ACTION:..."   │  osascript / AppleScript │
└───────────────────┘                  │  3. EON int8 Inference Engine (6ms)      │                 │  Slides & System Volume  │
                                       │  4. Confidence Gate (>= 65%)             │                 └──────────────────────────┘
                                       └──────────────────────────────────────────┘
```

---

## Dataset & Model Performance

- **Dataset:** 215 real-world motion-triggered samples across 6 classes (`172` train / `43` test), sampled at `50 Hz` (`1,500 ms` window = `75` timesteps $\times$ `4` channels = `300` features).
- **Pre-Processing:** Raw Data scaling (`0.0039`, mapping `0–255` IR intensity to `0.0–1.0`) with standard normalization.
- **Model Architecture:** `Reshape(75, 4)` $\rightarrow$ `Conv1D(16, k=5)` $\rightarrow$ `MaxPool(2)` $\rightarrow$ `Dropout(0.25)` $\rightarrow$ `Conv1D(32, k=3)` $\rightarrow$ `MaxPool(2)` $\rightarrow$ `Dropout(0.25)` $\rightarrow$ `Flatten` $\rightarrow$ `Dense(6, Softmax)`.
- **Validation Metrics:** **82.9% Accuracy**, **0.95 ROC AUC**, **0.82 Weighted F1-Score** (`100%` on `hover`, `idle`, and `swipe_left`).

### Model Compression (Quantized `int8` + EON™ vs. `float32`)

| Metric | Unoptimized (`float32`) | Quantized (`int8` + EON) | Gain |
| :--- | :--- | :--- | :--- |
| **Inference Latency** | `61 ms` | **`6 ms`** | **10.2× faster** |
| **Peak RAM** | `11.5 KB` (+ `1.2 KB` DSP) | **`5.2 KB`** (+ `1.2 KB` DSP) | **54.8% reduction** |
| **Flash / ROM** | `43.6 KB` | **`35.1 KB`** | **~19.5% smaller** |

---

## Getting Started

### 1. Flash the ESP32 Firmware
1. Open `firmware/auraswitch_esp32/auraswitch_esp32.ino` in **Arduino IDE**.
2. Install your exported Edge Impulse Arduino library via **Sketch → Include Library → Add .ZIP Library...** (`AuraSwitch_inferencing.h`).
3. Select **ESP32 Dev Module** and click **Upload**.

### 2. Set Up the macOS Controller
1. Install Python dependencies:
   ```bash
   pip install -r requirements.txt
   ```
2. Grant **Terminal** Accessibility access:
   * **System Settings → Privacy & Security → Accessibility** → Toggle **Terminal ON**.
3. Run the listener (make sure Arduino Serial Monitor is closed):
   ```bash
   python python/auraswitch_mapper.py
   ```

---

## Future Scope
- Add an **OLED display** on the I2C bus to show real-time recognized gesture icons and confidence percentages.
