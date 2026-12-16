# Copyright (c) 2026 Arm Limited. All rights reserved.
# SPDX-License-Identifier: Apache-2.0
# Generated with AI

"""Compare offline ctrace replays with the independent M4 and M7 reference exports."""

import argparse
import csv
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest


HEADER = "cycles,stream,type,packet,index,value,pc,address,opcode,note".split(",")
EXAMPLES = Path(__file__).resolve().parents[2] / "docs" / "examples"
CHECK = unittest.TestCase()


def records(path, check_header=False):
    with path.open(encoding="utf-8", newline="") as capture:
        reader = csv.DictReader(capture)
        if check_header:
            CHECK.assertEqual(reader.fieldnames, HEADER)
        for row in reader:
            if check_header:
                CHECK.assertNotIn(None, row)
                CHECK.assertIsNotNone(row["note"])
            yield row


def thumb_opcode(image, offset, width):
    data = image[offset:offset + width]
    CHECK.assertEqual(len(data), width)
    return "0x" + "".join(data[i:i + 2][::-1].hex() for i in range(0, width, 2))


def m4_instructions(reference, image):
    for row in records(reference / "capture.decoded.csv"):
        if row["packet"] != "INSTR_RANGE":
            continue
        # This exact final occurrence still awaits ETMv3 cancellation lookahead.
        if row["sequence"] == "8095":
            CHECK.assertEqual(int(row["start_address"], 16), 0x08100E34)
            CHECK.assertEqual(row["decoder_position"], "4071")
            continue
        CHECK.assertEqual(row["instruction_count"], "1")
        width = int(row["last_size"])
        opcode = thumb_opcode(image, int(row["start_address"], 16) - 0x08100000, width)
        compare = width == 2 and int(opcode, 16) & 0xF500 == 0xB100
        passed = row["last_executed"] == "1"
        taken = passed and row["last_type"] in ("1", "2")
        value = "0x03" if taken else "0x01" if compare or passed else "0x00"
        yield row["start_address"], opcode, value


def m7_instructions(reference, image):
    for row in records(reference / "capture.instructions.csv"):
        opcode = thumb_opcode(image, int(row["pc"], 16) - 0x08000000, int(row["instruction_size"]))
        CHECK.assertEqual(opcode, row["opcode"])
        value = {"unknown": "0xFF", "not_executed": "0x00",
                 "executed": "0x03" if row["branch_taken"] == "1" else "0x01"}[row["execution"]]
        yield row["pc"], opcode, value


def check_endpoints(reference, instructions, m4):
    count = 0
    for block in records(reference / "capture.decoded.csv"):
        if block["packet"] != "INSTR_RANGE" or (m4 and block["sequence"] == "8095"):
            continue
        end = count + int(block["instruction_count"])
        CHECK.assertEqual(instructions[count]["pc"], block["start_address"])
        last = instructions[end - 1]
        width = len(bytes.fromhex(last["opcode"][2:]))
        CHECK.assertEqual(width, int(block["last_size"]))
        CHECK.assertEqual(int(last["pc"], 16) + width, int(block["end_address_exclusive"], 16))
        count = end
    CHECK.assertEqual(count, len(instructions))


def replay(cli, reference, directory, m4):
    protocol, stream = ("etmv3", "34") if m4 else ("etmv4", "18")
    shutil.copy(EXAMPLES / reference.name / "capture.ctrace-run.yml", directory)
    shutil.copy(reference / "capture.TB.raw", directory)
    output = directory / "capture.TB.csv"
    command = [cli, directory, "--csv", "--channel", "TB"]

    # Exercise packet mode before copying the image.
    subprocess.run([*command, "--instructions", "packets"], check=True)
    packets = [row for row in records(output, True) if row["type"] != "info"]
    expected = list(records(reference / "capture.packets.csv"))
    CHECK.assertEqual(len(packets), 2653 if m4 else 1267)
    CHECK.assertEqual(len(packets), len(expected))
    for index, (row, original) in enumerate(zip(packets, expected)):
        CHECK.assertEqual((row["type"], row["stream"], row["packet"], row["opcode"], row["note"]),
                          (protocol, original["trace_id"], original["packet"], "", ""), f"packet {index}")

    shutil.copy(reference / "InstructionTrace.axf", directory)
    subprocess.run(command, check=True)
    default = output.read_bytes()
    subprocess.run([*command, "--instructions", "pc"], check=True)
    CHECK.assertEqual(default, output.read_bytes())
    rows = list(records(output, True))
    instructions = [row for row in rows if row["opcode"]]
    for row in rows:
        if row["type"] == protocol and not row["opcode"]:
            CHECK.assertTrue(row["packet"])
    image = (reference / "InstructionTrace.bin").read_bytes()
    expected = list((m4_instructions if m4 else m7_instructions)(reference, image))
    CHECK.assertEqual(len(instructions), 7933 if m4 else 3809)
    CHECK.assertEqual(len(instructions), len(expected))
    for index, (row, (pc, opcode, value)) in enumerate(zip(instructions, expected)):
        CHECK.assertEqual(list(row.values()), ["", stream, protocol, "", "", value, pc, "", opcode, ""],
                          f"instruction {index}")
    check_endpoints(reference, instructions, m4)
    CHECK.assertEqual(rows[-1]["packet"], "EO_TRACE")
    notes = [(row["packet"], row["note"]) for row in rows if row["type"] == protocol and row["note"]]
    if m4:
        CHECK.assertEqual(notes, [("EO_TRACE", "Incomplete reconstruction at end of trace")])
    else:
        CHECK.assertEqual(rows[-2]["packet"], "NO_SYNC")
        CHECK.assertEqual(notes, [("NO_SYNC", "Trace discontinuity (DISCARD)")])
    print(f"{reference.name} passed with {len(instructions)} instructions and {len(packets)} packets/status records")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ctrace", type=Path)
    parser.add_argument("reference_root", type=Path)
    args = parser.parse_args()
    for board, m4 in (("STM32H747I-DISCO-CM4-ETMv3", True), ("STM32H7B3I-DK-ETMv4", False)):
        with TemporaryDirectory(prefix="ctrace-replay-") as directory:
            replay(args.ctrace.resolve(), args.reference_root / board, Path(directory), m4)


if __name__ == "__main__":
    main()
