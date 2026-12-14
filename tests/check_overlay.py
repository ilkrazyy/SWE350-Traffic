"""Kainoa Yee | SWE-350 | Milestone 4 | Inspect the FDT and the executable map."""
import sys
import re
import struct
import subprocess
from pathlib import Path

if not __debug__:
    raise SystemExit("Run without -O so all checks are enabled.")
legacy = "--legacy" in sys.argv
stem = "swe350_mm" if legacy else "DE10_Standard_Computer"
binary = "./traffic_swe350" if legacy else "./traffic_sim"
dts = Path("fpga", stem + ".dts").read_text()
blob = Path("fpga", stem + ".dtbo").read_bytes()
magic, total, pos, strings, _, version, _, _, strings_len, structure_len = struct.unpack_from(">10I", blob)
assert magic == 0xd00dfeed and total == len(blob) and version >= 17
end_structure = pos + structure_len
nodes = []
properties = {}
while pos < end_structure:
    token, = struct.unpack_from(">I", blob, pos)
    pos += 4
    if token == 1:
        end = blob.index(0, pos, end_structure)
        nodes.append(blob[pos:end].decode())
        pos = (end + 4) & ~3
    elif token == 2:
        nodes.pop()
    elif token == 3:
        length, name_offset = struct.unpack_from(">II", blob, pos)
        pos += 8
        assert name_offset < strings_len
        start = strings + name_offset
        name = blob[start:blob.index(0, start, strings + strings_len)].decode()
        properties[("/".join(nodes), name)] = blob[pos:pos + length]
        pos = (pos + length + 3) & ~3
    elif token == 9:
        assert not nodes
        break
    else:
        assert token == 4

def prop(node, name):
    return properties[(node, name)]

overlay = "/fragment@0/__overlay__"
bus = overlay + "/swe350_peripherals"
target = re.search(r'target-path = "([^"]+)"', dts).group(1)
firmware = re.search(r'firmware-name = "([^"]+)"', dts).group(1)
ranges = tuple(int(x, 16) for x in re.search(r"ranges = <([^>]+)>", dts).group(1).split())
assert prop("/fragment@0", "target-path") == target.encode() + b"\0"
assert prop(overlay, "firmware-name") == firmware.encode() + b"\0"
assert struct.unpack(">4I", prop(bus, "ranges")) == ranges
assert prop(bus, "status") == b"disabled\0"
assert firmware == stem + ".rbf"
assert target == "/soc/base-fpga-region"
assert ranges == (0,0,0xff200000,0x200000)
if legacy:
    assert Path("fpga", firmware).stat().st_size > 0
else:
    print("Standard RBF must be provided separately or already active.")
header = Path("fpga/reference/address_map_arm.h").read_text()
aliases = dict(zip(["LEDR","HEX3-0","HEX5-4","SWITCHES","KEYS"],["LEDR","HEX3_HEX0","HEX5_HEX4","SW","KEY"]))
print(f"Overlay target {target}, firmware {firmware}, base {ranges[2]:#010x}, span {ranges[3]:#x}")
app_map = dict(re.findall(r"^\s+(\S+)\s+(0x[\da-f]+)$",
                          subprocess.check_output([binary, "--show-map"], text=True), re.M))
mapping = {"led_pio": "LEDR", "dipsw_pio": "SWITCHES", "button_pio": "KEYS",
           "hex3_0_pio": "HEX3-0", "hex5_4_pio": "HEX5-4"}
for node, unit, offset, size in re.findall(
    r"(\w+_pio)@(\w+)\s*\{[^}]*?reg = <(0x\w+) (0x\w+)>", dts, re.S
):
    offset, size = int(offset, 16), int(size, 16)
    if not legacy:
        assert int(re.search(r"#define\s+" + aliases[mapping[node]] + r"_BASE\s+(0x\w+)", header).group(1),16) == offset
    assert size == 16
    assert int(unit, 16) == offset
    node_path = f"{bus}/{node}@{unit}"
    assert struct.unpack(">2I", prop(node_path, "reg")) == (offset, size)
    assert prop(node_path, "status") == b"disabled\0"
    assert int(app_map.pop(mapping[node]), 16) == ranges[2] + offset
    print(f"PASS {mapping[node]}: offset {offset:#06x}, physical {ranges[2] + offset:#010x}, PIO size {size:#x}")
assert not app_map
