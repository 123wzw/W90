import argparse
import math
import random
import sys
import time

try:
    import serial
except ImportError:
    print("Please install pyserial: pip install pyserial", file=sys.stderr)
    sys.exit(1)


def generate(t: float) -> str:
    temperature = 25.0 + 5.0 * math.sin(t * 0.5) + random.uniform(-0.2, 0.2)
    pressure = 101325.0 + 100.0 * math.cos(t * 0.3) + random.uniform(-5.0, 5.0)
    return f"{t:.3f},{temperature:.3f},{pressure:.3f}\n"


def main() -> None:
    parser = argparse.ArgumentParser(description="Sensor simulator writing CSV lines to a COM port.")
    parser.add_argument("--port", required=True, help="Virtual COM port, e.g. COM3")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--hz", type=float, default=10.0, help="Samples per second")
    parser.add_argument("--duration", type=float, default=0.0, help="Seconds to run (0 = forever)")
    args = parser.parse_args()

    period = 1.0 / max(args.hz, 1e-3)
    start = time.time()
    last = 0.0

    with serial.Serial(args.port, args.baud, timeout=1.0) as ser:
        print(f"Simulating on {args.port} @ {args.baud} bps, {args.hz} Hz. Ctrl+C to stop.")
        try:
            while True:
                now = time.time() - start
                if args.duration > 0 and now >= args.duration:
                    break
                if now - last >= period:
                    line = generate(now)
                    ser.write(line.encode("utf-8"))
                    last = now
                else:
                    time.sleep(max(0.0, period - (now - last)))
        except KeyboardInterrupt:
            pass
    print("Stopped.")


if __name__ == "__main__":
    main()
