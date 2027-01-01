#!/usr/bin/env python3
"""Patch Wine's ntdll.so so serial ports accept non-standard baud rates on macOS.

Stock Wine only knows a fixed list of baud rates on macOS and fails anything
else ("err:comm:set_baud_rate baudrate 10400"). The MEMS tools talk to the ECU
at 10400 baud, so that makes the cable unusable.

Three small changes:
  set_baud_rate: in the "unknown speed" branch, instead of failing, pass the
                 requested number to cfsetospeed() and carry on to the normal
                 tcsetattr() call.
  get_baud_rate: in the "unknown speed" branch, instead of failing, return the
                 number the port reports.
  wait_on:       WaitCommEvent() failed outright on macOS whenever EV_TXEMPTY
                 was in the event mask ("Returning error because of missing
                 capabilities"). The MEMS tools ask for every event, so their
                 reader thread never got a single byte. Wine already works out
                 "transmit queue empty" from TIOCOUTQ on macOS, so the check is
                 simply skipped.

The custom speed itself is applied by libserialfix.dylib (see src/serialfix.c),
which is loaded into Wine by the launcher.

Usage:  patch_ntdll.py <path to x86_64-unix/ntdll.so>     apply (keeps .orig)
        patch_ntdll.py --check <path>                      report only
"""
import os
import shutil
import sys

SITES = [
    # (name, file offset, original bytes, new bytes)
    (
        "set_baud_rate default case",
        0x40831,
        bytes.fromhex("0fb60554e5050083e00283f800743a488d"),
        bytes.fromhex(
            "488d7da8"      # lea  rdi, [rbp-0x58]      ; &port (struct termios)
            "488b45f0"      # mov  rax, [rbp-0x10]      ; sbr
            "8b30"          # mov  esi, [rax]           ; sbr->BaudRate
            "e86aa80400"    # call cfsetospeed
            "eb46"          # jmp  0x40888              ; common tail: cfsetispeed + tcsetattr
        ),
    ),
    (
        "get_baud_rate default case",
        0x3FA08,
        bytes.fromhex("0fb6057df3050083e00283"),
        bytes.fromhex(
            "488b45f0"      # mov  rax, [rbp-0x10]      ; sbr
            "8b4da4"        # mov  ecx, [rbp-0x5c]      ; speed from cfgetospeed
            "8908"          # mov  [rax], ecx           ; sbr->BaudRate = speed
            "eb46"          # jmp  0x3fa59              ; return STATUS_SUCCESS
        ),
    ),
    (
        "wait_on EV_TXEMPTY check",
        0x413FB,
        bytes.fromhex("83e00483f8007405e9b3020000"),
        bytes.fromhex(
            "83e004"        # and  eax, 4               ; EV_TXEMPTY
            "83f800"        # cmp  eax, 0
            "eb05"          # jmp  0x41408 (was je)     ; never "goto error_caps"
            "e9b3020000"    # (dead) jmp error_caps
        ),
    ),
]


def main() -> int:
    args = sys.argv[1:]
    check_only = "--check" in args
    args = [a for a in args if a != "--check"]
    if len(args) != 1:
        print(__doc__)
        return 2
    path = args[0]
    data = bytearray(open(path, "rb").read())

    states = []
    for name, off, old, new in SITES:
        assert len(new) <= len(old), name
        cur = bytes(data[off:off + len(old)])
        if cur == old:
            states.append("original")
        elif cur[:len(new)] == new:
            states.append("patched")
        else:
            states.append("unknown")
        print(f"{name}: {states[-1]}")

    if "unknown" in states:
        print("This is not the ntdll.so build this patch was written for. Nothing changed.")
        return 1
    if check_only or all(s == "patched" for s in states):
        return 0

    if not os.path.exists(path + ".orig"):
        if "patched" in states:
            print("No .orig backup next to a partly patched file. Nothing changed.")
            return 1
        shutil.copy2(path, path + ".orig")
    for (name, off, old, new), state in zip(SITES, states):
        if state == "original":
            data[off:off + len(new)] = new
    open(path, "wb").write(data)
    print(f"Patched. Original kept as {path}.orig")
    return 0


if __name__ == "__main__":
    sys.exit(main())
