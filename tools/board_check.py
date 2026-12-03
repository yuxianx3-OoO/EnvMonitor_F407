import argparse
import json
import re
import time


def wait_line(port, prefix, timeout):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        line = port.readline().decode("ascii", errors="replace").strip()
        if line.startswith(prefix):
            return line
    raise TimeoutError(f"Timed out waiting for {prefix!r}")


def request(port, command, prefix):
    port.write(command.encode("ascii") + b"\n")
    return wait_line(port, prefix, 4)


def check_monitor(port):
    report = {
        "lcd": request(port, "lcd", "LCD ID="),
        "stack": request(port, "stacks", "stack min free bytes:"),
        "before": request(port, "status", "bat="),
    }
    request(port, "rxtest", "RXTEST READY")
    payload = (bytes(range(256)) * 391)[:100000]
    port.write(payload)
    port.flush()
    result = wait_line(port, "RXTEST DONE", 15)
    report["rx"] = result
    report["pass"] = re.fullmatch(r"RXTEST DONE errors=0 overflow=0", result) is not None
    return report


def check_esp(port):
    responses = []
    for command in ("AT", "AT+GMR", "AT+CWMODE?", "AT+CWJAP?", "AT+CIFSR"):
        port.write(command.encode("ascii") + b"\r\n")
        lines = []
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            line = port.readline().decode("ascii", errors="replace").strip()
            if line:
                lines.append(line)
            if line in ("OK", "ERROR", "FAIL"):
                break
        responses.append({"command": command, "lines": lines})
    return {"at_responses": responses, "pass": all(item["lines"][-1:] == ["OK"] for item in responses)}


def soak(port, hours, output):
    end = time.monotonic() + hours * 3600
    count = failures = 0
    with open(output, "x", encoding="utf-8") as log:
        while time.monotonic() < end:
            count += 1
            try:
                record = {"status": request(port, "status", "bat="),
                          "stack": request(port, "stacks", "stack min free bytes:")}
            except TimeoutError as error:
                failures += 1
                record = {"error": str(error)}
            record["unix_time"] = time.time()
            print(json.dumps(record), file=log, flush=True)
            time.sleep(max(0, min(60, end - time.monotonic())))
    return {"samples": count, "timeouts": failures, "pass": count > 0 and failures == 0}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", choices=("monitor", "esp", "soak"))
    parser.add_argument("port")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--hours", type=float, default=24)
    parser.add_argument("--output", default="soak.jsonl")
    args = parser.parse_args()
    import serial
    connection = serial.Serial(baudrate=args.baud, timeout=0.2, write_timeout=20)
    connection.dtr = False
    connection.rts = False
    connection.port = args.port
    with connection as port:
        time.sleep(2)
        port.reset_input_buffer()
        if args.mode == "soak":
            report = soak(port, args.hours, args.output)
        else:
            report = check_monitor(port) if args.mode == "monitor" else check_esp(port)
    print(json.dumps(report, indent=2))
    return 0 if report["pass"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
