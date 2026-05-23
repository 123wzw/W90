# Sensor Monitor

A Qt (C++) desktop application that reads sensor data from a serial port in CSV format
(`timestamp, temperature, pressure`) and plots the values in real time with QCustomPlot.

## Build

Prerequisites:
- Qt 6 (Core, Gui, Widgets, SerialPort, PrintSupport)
- CMake 3.16+
- A C++17 compiler (MSVC / MinGW / GCC / Clang)

1. Place the QCustomPlot sources in `third_party/qcustomplot/`:
   - `qcustomplot.h`
   - `qcustomplot.cpp`
   Download from https://www.qcustomplot.com/

2. Build:
   ```
   cmake -S . -B build
   cmake --build build --config Release
   ```

## Run

Launch `build/Release/SensorMonitor.exe` (Windows) or `build/SensorMonitor` (Linux/macOS).

1. Click **Refresh** to list available serial ports, then pick the correct port and baud rate.
2. Click **Open** to start streaming.
3. Lines of the form `timestamp,temperature,pressure` are parsed and plotted live.
   Comments (lines starting with `#`) are ignored.
   Timestamps may be numeric seconds or ISO-like strings.

## Simulating a Sensor (no hardware)

Use a virtual COM pair (e.g. com0com on Windows, `socat` on Linux) and run the simulator:

```
pip install pyserial
python tools/sensor_simulator.py --port COM3 --baud 115200 --hz 10
```

Then open the paired port (e.g. `COM4`) in the application.
