"""
Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
Host integration checks for the real executable in explicit simulation mode.
Reference: release test plan. These checks do not establish physical board results.
"""
import csv
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import threading
import time

BINARY = str(Path(sys.argv[1]).resolve())
passed = 0


def require(condition, message):
    """Stop on a failed integration assertion instead of reporting a false pass."""
    if not condition:
        raise AssertionError(message)


def simple_case(arguments, expected, marker):
    """Check an option path that must not open FPGA registers."""
    global passed
    result = subprocess.run([BINARY] + arguments, input="", text=True, capture_output=True, timeout=4)
    require(result.returncode == expected, repr(arguments) + " returned " + str(result.returncode))
    require(marker in result.stdout + result.stderr, "Missing output: " + marker)
    passed += 1
    print("PASS CLI", repr(arguments))


class Session:
    """Read child output in a thread so the program can continue polling inputs."""
    def __init__(self, arguments, cwd):
        self.lines = []
        self.process = subprocess.Popen([BINARY] + arguments, cwd=cwd, stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)
        self.reader = threading.Thread(target=self.collect, daemon=True)
        self.reader.start()

    def collect(self):
        """Keep the actual child transcript for assertions and optional evidence."""
        for line in self.process.stdout:
            self.lines.append(line.rstrip())

    def send(self, text):
        """Send one newline-terminated fake control command."""
        self.process.stdin.write(text + "\n")
        self.process.stdin.flush()

    def wait_line(self, marker, after=0, timeout=6):
        """Wait for a concrete output event with a bounded deadline."""
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            for index in range(after, len(self.lines)):
                if marker in self.lines[index]:
                    return index + 1
            if self.process.poll() is not None:
                break
            time.sleep(0.01)
        raise AssertionError("Timed out waiting for " + marker + "\n" + "\n".join(self.lines))

    def finish(self):
        """Wait for cleanup and close the parent process streams."""
        result = self.process.wait(timeout=4)
        self.reader.join(timeout=2)
        self.process.stdin.close()
        self.process.stdout.close()
        require(result == 0, "Simulation process failed")

    def abort(self):
        """Avoid leaving a child behind when an assertion fails."""
        if self.process.poll() is None:
            self.process.kill()
            self.process.wait(timeout=3)


def functional_session(directory):
    """Run a crossing and overrides through the executable, not just the engine."""
    global passed
    session = Session(["--simulate", "--lcd", "--log", "functional.csv"], directory)
    try:
        session.wait_line("Release 3 | SIMULATION - NO PHYSICAL I/O")
        session.send("demo on")
        time.sleep(0.05)
        session.send("run")
        index = session.wait_line("STATUS GREEN")
        session.send("request")
        index = session.wait_line("REQUEST ", after=index)
        index = session.wait_line("STATUS WALK", after=index)
        index = session.wait_line("STATUS CLEARANCE", after=index)
        index = session.wait_line("STATUS GREEN", after=index)
        session.send("emergency on")
        index = session.wait_line("STATUS EMERGENCY", after=index)
        session.send("emergency off")
        index = session.wait_line("STATUS ALL_RED", after=index)
        session.send("reset")
        index = session.wait_line("RESET ", after=index)
        session.send("stop")
        session.wait_line("STATUS IDLE", after=index)
        session.send("quit")
        session.finish()
        for message in ("GREEN | DO NOT WALK", "GREEN | WAIT", "YELLOW | WAIT",
                        "RED | WAIT", "WALK | CROSS NOW", "RED | FINISH ONLY",
                        "EMERGENCY | DO NOT WALK", "IDLE | DO NOT WALK"):
            require("LCD PREVIEW | " + message in session.lines, "Missing LCD state " + message)
        print("PASS LCD crossing, queued request, clearance and emergency")
        rows = list(csv.DictReader((Path(directory) / "functional.csv").open()))
        require(all(row["mode"] == "SIMULATION" for row in rows), "Incorrect mode label")
        require({"GREEN", "YELLOW", "WALK", "CLEARANCE", "EMERGENCY", "SHUTDOWN"}.issubset(
            {row["state"] for row in rows}), "Missing demonstrated states")
        require(rows[-1]["countdown"] == "-2" and rows[-1]["leds"] == "0x044", "Cleanup output")
        destination = os.environ.get("DE10_SMOKE_TRANSCRIPT")
        if destination:
            Path(destination).write_text("HOST SIMULATION TRANSCRIPT - NO BOARD USED\n" +
                                         "\n".join(session.lines) + "\n")
        passed += 1
        print("PASS complete executable crossing, emergency, reset, stop, CSV, and quit")
    finally:
        session.abort()


def signal_cleanup(directory):
    """A real SIGINT should request cleanup from the normal application loop."""
    global passed
    session = Session(["--simulate", "--log", "signal.csv"], directory)
    try:
        session.wait_line("NO PHYSICAL I/O")
        session.send("run")
        session.wait_line("STATUS ALL_RED")
        session.process.send_signal(signal.SIGINT)
        session.finish()
        require(any("SHUTDOWN" in line for line in session.lines), "No signal cleanup")
        passed += 1
        print("PASS SIGINT controlled shutdown")
    finally:
        session.abort()


def partial_line_does_not_block(directory):
    """Incomplete simulation input must not prevent the one-second timer exit."""
    global passed
    session = Session(["--simulate", "--seconds", "1", "--log", "partial.csv"], directory)
    try:
        session.wait_line("NO PHYSICAL I/O")
        session.process.stdin.write("r")
        session.process.stdin.flush()
        session.finish()
        require(any("SHUTDOWN" in line for line in session.lines), "Partial line blocked cleanup")
        passed += 1
        print("PASS partial input line stays nonblocking")
    finally:
        session.abort()


def file_failure(directory):
    """The application should keep running when CSV output cannot be opened."""
    global passed
    result = subprocess.run([BINARY, "--simulate", "--log", "missing/failure.csv"],
        cwd=directory, input="quit\n", text=True, capture_output=True, timeout=4)
    require(result.returncode == 0 and "CSV logging disabled" in result.stderr, "CSV fallback failed")
    require("SHUTDOWN" in result.stdout, "No cleanup after log error")
    passed += 1
    print("PASS unwritable log reports error and continues")


simple_case(["--help"], 0, "Usage:")
standard = ("0xff200000", "0xff200020", "0xff200030", "0xff200040", "0xff200050")
course = ("0xff203000", "0xff206000", "0xff207000", "0xff204000", "0xff205000")
for address in (course if Path(BINARY).name == "traffic_swe350" else standard):
    simple_case(["--show-map"], 0, address)
simple_case([], 2, "Invalid options")
simple_case(["--hardware"], 2, "map-confirmed")
simple_case(["--simulate", "--key-driver"], 2, "--key-driver requires hardware mode")
simple_case(["--hardware", "--key-driver"], 2, "map-confirmed")
simple_case(["--simulate", "--hardware", "--map-confirmed"], 2, "Invalid options")
simple_case(["--simulate", "--seconds", "abc"], 2, "Invalid options")
simple_case(["--simulate", "--seconds", "-1"], 2, "Invalid options")
simple_case(["--simulate", "--seconds", "0"], 2, "Invalid options")
with tempfile.TemporaryDirectory(prefix="de10_smoke_") as directory:
    # Exercise the diagnostic evidence path without opening physical registers.
    raw = Path(directory) / "inputs.csv"
    for attempt in range(2):
        subprocess.run([BINARY, "--simulate", "--io-check", "--log", str(raw)],
                       input="run\nrequest\n", text=True, capture_output=True, check=True, timeout=4)
    with raw.open() as stream:
        rows = list(csv.DictReader(stream))
    require(sum(r["event"] == "RAW" and r["normalized_pressed"] == "0x1" and
                r["switches"] == "0x001" for r in rows) == 2, "Missing input evidence")
    require(all(None not in r and None not in r.values() for r in rows), "CSV column count")
    passed += 1
    print("PASS raw inputs and repeated CSV append")
    raw.write_text("old,header\n")
    result = subprocess.run([BINARY, "--simulate", "--log", str(raw)], input="quit\n",
                            text=True, capture_output=True, check=True, timeout=4)
    require("Incompatible CSV" in result.stderr and raw.read_text() == "old,header\n", "Old CSV modified")
    passed += 1
    print("PASS preserve incompatible prior logs")
    functional_session(directory)
    signal_cleanup(directory)
    partial_line_does_not_block(directory)
    file_failure(directory)
print(f"SUMMARY: {passed} host integration scenarios passed; no physical board used.")
