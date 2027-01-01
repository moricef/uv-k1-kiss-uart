#!/usr/bin/env python3
"""CW FM texts, messages and Morse table, derived from CW Keyer / CW Mem."""

import os
import struct
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
from app_assets import Assets, cdefine

a = Assets("CWFM")
U = lambda n: cdefine("cwfm/cwfm_user.h", n)
# The user block starts the assets: CW FM Edit writes it in place.
CUSTOM = ["UR RST 599 599", "NAME", "QTH"]
user = struct.pack("<I", U("MEMU_MAGIC"))
user += b"".join(m.encode().ljust(U("MEMU_MSG_STRIDE"), b"\0") for m in CUSTOM)
assert len(user) == U("MEMU_LEN") and len(CUSTOM) == U("MEMU_MSG_COUNT")
a.prefix("MEM_USER", user)

a.text("T_TITLE", "CW FM")
a.text("T_TX", "TX")
a.text("T_DENIED", "TX OFF")
a.text("T_NOEDIT", "NO EDIT")
a.text("T_NOCALL", "Set MyCall")
a.text("T_WPM", " WPM")
a.text("T_F", "F")
a.text("T_SPK", "SPK")
a.text("T_HINT", "UP/DN WPM F+NR *SPK 0 EDIT")
a.text("T_HINT_TX", "ANY KEY STOPS")
a.table("T_LABEL", ["1 CQ", "2 ", "3 5NN ", "4 TU", "5 TU 73", "6 QRZ?",
                    "7 ", "8 ", "9 "])
# \x01 is the callsign, \x02 the serial number.
CALL, NR = "\x01", "\x02"
MSGS = [f"CQ CQ CQ DE {CALL} {CALL} K", CALL, f"5NN {NR}", f"TU {CALL}",
        "TU 73", "QRZ?"]
MSG_STRIDE = 32
assert all(len(m) < MSG_STRIDE for m in MSGS)
a.raw("MSG", b"".join(m.encode().ljust(MSG_STRIDE, b"\0") for m in MSGS))
a.const("MSG_STRIDE", MSG_STRIDE)
# Morse for ',' to 'Z': root bit 1, then dit 0 / dah 1 per element.
MORSE = {
    "A": ".-", "B": "-...", "C": "-.-.", "D": "-..", "E": ".", "F": "..-.",
    "G": "--.", "H": "....", "I": "..", "J": ".---", "K": "-.-", "L": ".-..",
    "M": "--", "N": "-.", "O": "---", "P": ".--.", "Q": "--.-", "R": ".-.",
    "S": "...", "T": "-", "U": "..-", "V": "...-", "W": ".--", "X": "-..-",
    "Y": "-.--", "Z": "--..", "0": "-----", "1": ".----", "2": "..---",
    "3": "...--", "4": "....-", "5": ".....", "6": "-....", "7": "--...",
    "8": "---..", "9": "----.", ",": "--..--", "-": "-....-", ".": ".-.-.-",
    "/": "-..-.", ":": "---...", ";": "-.-.-.", "=": "-...-", "?": "..--..",
    "@": ".--.-.",
}
def code(m):
    c = 1
    for e in m:
        c = c << 1 | (e == "-")
    assert c < 256
    return c
a.u8("MORSE", [code(MORSE[chr(c)]) if chr(c) in MORSE else 0
               for c in range(ord(","), ord("Z") + 1)])
a.main()
