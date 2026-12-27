"""Makes an installer that also brings a practice plan, like "Make an installer" in the plugin.

python plan_installer.py setup.exe "Name (plan).fpc" output.exe
"""
import struct
import sys

setup, pack, output = sys.argv[1:4]
exe, plan = open(setup, "rb").read(), open(pack, "rb").read()
if exe[:2] != b"MZ" or exe[-8:] == b"FPCSETUP":
    sys.exit("The first file must be the normal installer.")
if plan[:8] != b"FPCPACK1":
    sys.exit("That isn't an .fpc file.")
open(output, "wb").write(exe + plan + struct.pack("<Q", len(plan)) + b"FPCSETUP")
print("Made", output)
