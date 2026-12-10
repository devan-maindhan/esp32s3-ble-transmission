# ESP32-S3 DHT11 BLE Sensor (`DHT11-S3`)

An ESP-IDF firmware project using the **NimBLE** Bluetooth Low Energy stack to read temperature and relative humidity from a **DHT11** sensor and expose the measurements over a custom BLE GATT service with read and notify support.

---

## Features

- **Custom DHT11 Bit-Banged Driver** (`dht11.c` / `dht11.h`):
  - Reads 40-bit sensor frames (humidity integer/decimal, temperature integer/decimal, and 8-bit checksum).
  - Validates frame checksums before accepting readings.
- **NimBLE GATT Server** (`ble_sensor.c` / `ble_sensor.h`):
  - Advertises as **`DHT11-S3`** (general discoverable, undirected connectable, BLE-only).
  - Exposes a custom GATT service (`0xFFF0`) and characteristic (`0xFFF1`) supporting both **Read** and **Notify**.
  - Protects shared sensor payload reads/writes with a FreeRTOS mutex (`reading_mutex`).
  - Automatically restarts BLE advertising on connection failure or client disconnect.
- **Periodic Sampling**:
  - Polls the DHT11 every **2 seconds** (`2000 ms`) in `app_main` and pushes BLE notifications when a valid reading is obtained.

---

## Hardware & Wiring

| Signal | ESP32 GPIO | Notes |
| --- | --- | --- |
| DHT11 Data | **GPIO 4** (`GPIO_NUM_4`) | Configured as `DHT11_GPIO` in `dht11.c`; internal pull-up enabled (`GPIO_PULLUP_ONLY`) |
| VCC | 3.3V | Check your DHT11 module's voltage rating |
| GND | GND | Common ground |

> [!NOTE]
> If you are using a bare 4-pin DHT11 sensor rather than a breakout board with an onboard resistor, an external pull-up resistor (typically 4.7 kΩ–10 kΩ) on the data line is recommended in addition to the internal pull-up.

---

## Project Structure

```text
.
├── CMakeLists.txt          # Top-level ESP-IDF project CMake file
├── sdkconfig.defaults      # Preconfigured NimBLE & GATT Server options
└── main/
    ├── CMakeLists.txt      # Component registration (requires bt, nvs_flash)
    ├── main.c              # Application entry point and 2-second sampling loop
    ├── dht11.c             # DHT11 single-wire protocol driver
    ├── dht11.h             # DHT11 data structures and function prototypes
    ├── ble_sensor.c        # NimBLE GAP/GATT initialization, advertising, and notifications
    └── ble_sensor.h        # BLE sensor API
```

---

## BLE GATT Profile

- **GAP Device Name:** `DHT11-S3`
- **Service UUID:** `0xFFF0` (16-bit vendor-specific primary service)
- **Characteristic UUID:** `0xFFF1`
  - **Properties:** `READ`, `NOTIFY`
  - **Initial Value:** `T=--.-C;RH=--.-%`
  - **Payload Format:** ASCII/UTF-8 string formatted as `T=<temp_int>.<temp_dec>C;RH=<hum_int>.<hum_dec>%`
    - Example: `T=24.0C;RH=58.0%`

---

## Build & Flash (ESP-IDF)

`sdkconfig.defaults` automatically enables Bluetooth, NimBLE, the BLE Peripheral role, the GATT server, and the GAP service, so manual `menuconfig` setup is not required.

1. **Set your target** (e.g., ESP32-S3):
   ```bash
   idf.py set-target esp32s3
   ```

2. **Build, flash, and monitor**:
   ```bash
   idf.py build flash monitor
   ```

*(If you previously ran `idf.py build` without `sdkconfig.defaults`, delete `sdkconfig` or run `idf.py fullclean` so the defaults are picked up.)*

---

## Phone App Setup & Testing

### 1. Install the App
Download and install **nRF Connect for Mobile** (by Nordic Semiconductor) on your smartphone:
- **Android:** [nRF Connect for Mobile on Google Play](https://play.google.com/store/apps/details?id=no.nordicsemi.android.mcp)
- **iOS:** [nRF Connect for Mobile on the App Store](https://apps.apple.com/app/nrf-connect-for-mobile/id1054362403)

*(Make sure Bluetooth—and Location Services on older Android versions—are turned on.)*

### 2. Connect & Read Sensor Data
1. Open **nRF Connect** and tap **Scan**.
2. Find **`DHT11-S3`** in the device list and tap **Connect**.
3. Under the **Client** tab, expand the Unknown Service **`0xFFF0`**.
4. Locate characteristic **`0xFFF1`**:
   - Tap the **Read** icon (single down-arrow) to fetch the latest reading on demand.
   - Tap the **Enable Notifications** icon (triple down-arrow) to stream live updates every 2 seconds.
5. **View as readable text:** If the value displays as raw hex bytes, tap/hold the value or use the characteristic format toggle in nRF Connect and select **UTF-8** / **Text** to view strings like `T=25.0C;RH=60.0%`.

### Example Serial Monitor Output

```text
DHT11 + BLE starting...
I (xxx) DHT11_BLE: Advertising as DHT11-S3
Temperature: 25.0 C, Humidity: 60.0 %
I (xxx) DHT11_BLE: Phone connected
I (xxx) DHT11_BLE: Data subscription changed: notifications=1
```

---

## Customization

- **Change GPIO pin:** Update `#define DHT11_GPIO GPIO_NUM_4` in `main/dht11.c`.
- **Change BLE device name:** Update `#define DEVICE_NAME "DHT11-S3"` in `main/ble_sensor.c`.
- **Change polling interval:** Update `vTaskDelay(pdMS_TO_TICKS(2000))` in `main/main.c` (note that the DHT11 hardware typically requires at least 1–2 seconds between reads).
