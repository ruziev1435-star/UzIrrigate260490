# Uz-Irrigate

Uz-Irrigate is a one-pot irrigation prototype for a first-year computer programming project. An Arduino Uno uses two soil-moisture readings to decide whether to run a pump. A separate C++ program on a Mac records valid readings and pump commands in `history.csv`.

## How it works

| Status | What happens |
|---|---|
| **Wait** | At least one probe is at or below its cutoff. The pump stays off, the run counter resets, and the Uno logs the first Wait sample and then samples at least five seconds apart. |
| **Irrigate** | Both probes are above their cutoffs and fewer than three consecutive runs have occurred. The Uno commands a three-second run and then records fresh readings. |
| **Inspect** | Both probes still read dry after three consecutive runs. The pump stays off and the display asks for a check. |

The sketch uses provisional raw thresholds of **330** for the capacitive probe and **240** for the resistive probe. A reading equal to its cutoff counts toward Wait. The LCD shows both readings and the current status.

## Files

| File | Purpose |
|---|---|
| [PumpControl/PumpControl.ino](PumpControl/PumpControl.ino) | Reads the probes, controls the relay and LCD, and sends USB records. |
| [HistoryLogger.cpp](HistoryLogger.cpp) | Validates USB records, appends CSV rows, and sends recent pump runs back on request. |
| [StartHistory.command](StartHistory.command) | Builds the Mac logger, opens the USB serial port at 9600 baud, and runs the logger in serial mode. |
| [examples/serial-input.txt](examples/serial-input.txt) | Two valid sample records and one invalid test record. |

## Compile and run on the bench

**Requirements.** An Arduino Uno, Arduino IDE with the Arduino AVR Boards core, the **LiquidCrystal I2C 1.1.2** library, and a Mac with the C++ compiler from Xcode Command Line Tools. The Arduino AVR Boards core supplies `Wire`.

**Connections.** The capacitive probe uses **A0**, the resistive probe uses **A1**, and the active-high relay input uses **D7**. The 16×2 LCD uses I2C with the sketch set to address `0x27`. The pump circuit uses a separate supply rated for the pump. Keep the electronics dry and disconnect power before changing the wiring.

1. Open `PumpControl/PumpControl.ino` in Arduino IDE.
2. Select **Arduino Uno** and the connected board's port. Choose **Verify**, then **Upload**. To see raw output, open Serial Monitor at **9600 baud**.
3. Close Serial Monitor, then from the repository directory run:

   ```sh
   bash StartHistory.command
   ```

   If more than one serial port is present, give the launcher the port shown in Arduino IDE. Use **Control-C** to stop logging.

4. Open the generated `history.csv` in the repository folder. After the first Arduino status, the Mac requests history once. It sends back valid pump runs saved less than 72 hours ago. The full log stays on the Mac, and the Uno makes new watering decisions from fresh sensor readings.

## Screenshots from the demo

**Serial Monitor: status and sensor readings**

![Serial Monitor captured from the demo recording](demo/serial-monitor-frame.jpg)

**history.csv: saved sensor readings and timestamps**

![History file captured from the demo recording](demo/history-csv-frame.jpg)

## Demo recordings

- [Serial Monitor recording](demo/serial-monitor.mov) shows the Uno reporting Wait and sending raw sensor records.
- [CSV recording](demo/history-csv.mov) shows saved rows with the current five columns.

## Test the Mac logger without hardware

Run these commands from the repository root. They create a separate test CSV in a temporary folder.

```sh
project_dir="$PWD"
test_dir=$(mktemp -d)
clang++ -std=c++17 -Wall -Wextra HistoryLogger.cpp -o "$test_dir/logger" &&
  (cd "$test_dir" && ./logger < "$project_dir/examples/serial-input.txt" && cat history.csv)
```

The input has four comma-separated numbers in this order: start time in milliseconds since Uno startup, pump duration in milliseconds, resistive reading, and capacitive reading.

- `113466,2999,244,208` produces a pump row with start time `01:53:466`.
- `114000,2999,1024,208` is skipped because an Uno reading must be in the range 0–1023.
- `120166,0,230,324` produces a Wait row with start time `02:00:166` and duration zero.

The current CSV header is `startTimeSinceBoot,durationMs,resReading,capReading,savedAt`. The first column is readable Uno elapsed time. The last column is the Mac's save time in Tashkent time. Convert any older six-column log before using it with this version.

## Scope and sources

This is a bench prototype for **one pot**. The logged duration measures the pump command. Future work includes splash protection, calibration in known soil, and measuring water delivered before testing a greenhouse bed.

Project author: Anvar Ruziyev. The source comments acknowledge OpenAI ChatGPT help with portions of the prototype code. The screen recordings are from the project demonstration.

- [Arduino Uno R3](https://docs.arduino.cc/hardware/uno-rev3/)
- [Arduino analogRead reference](https://docs.arduino.cc/language-reference/en/functions/analog-io/analogRead/)
- [LiquidCrystal I2C library](https://github.com/marcoschwartz/LiquidCrystal_I2C)
