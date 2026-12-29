"""Makes a copy of the finished plugin that brings its own shots and plan.

python personal_version.py CheckpointTrainer.dll "Name (plan).fpc" output\\CheckpointTrainer.dll

The .fpc file comes from the Training tab (Plan options > Share). The plugin adds it
once, the first time it starts.
"""
import ctypes
import shutil
import sys
from ctypes import wintypes as w

RCDATA, PERSONAL, LANGUAGE = 10, 200, 0x0409

plugin, pack, output = sys.argv[1:4]
data = open(pack, "rb").read()
if data[:8] != b"FPCPACK1":
    sys.exit("That isn't an .fpc file.")
shutil.copyfile(plugin, output)
k = ctypes.WinDLL("kernel32", use_last_error=True)
k.BeginUpdateResourceW.restype = w.HANDLE
k.UpdateResourceW.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_void_p, w.WORD, ctypes.c_char_p, w.DWORD]
k.EndUpdateResourceW.argtypes = [w.HANDLE, w.BOOL]
handle = k.BeginUpdateResourceW(output, False)
if not handle or not k.UpdateResourceW(handle, RCDATA, PERSONAL, LANGUAGE, data, len(data)) or not k.EndUpdateResourceW(handle, False):
    sys.exit("Could not write it: error %d" % ctypes.get_last_error())
print("Made", output)
