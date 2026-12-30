"""Run FreeplayCheckpoint's SDK-independent tests with an available C++17 compiler.
Usage: python verification/run_portable_tests.py [g++ | clang++ | cl]
"""
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
TESTS = (
    "tests/ring_test.cpp", "tests/timeline_test.cpp", "tests/resume_selection_test.cpp", "tests/dodge_history_test.cpp",
    "tests/physics_input_pairing_test.cpp", "tests/flip_angle_bridge_test.cpp", "tests/protocol_test.cpp", "tests/dodge_sidecar_test.cpp",
    "tests/shot_history_test.cpp", "tests/training_store_test.cpp", "tests/checkpoint_cursor_test.cpp", "tests/delete_confirm_test.cpp", "tests/shot_order_test.cpp", "tests/practice_test.cpp", "tests/shot_edit_test.cpp", "tests/round_tracker_test.cpp", "tests/shared_keys_test.cpp", "tests/plan_trip_test.cpp", "tests/tag_shots_test.cpp", "tests/quick_training_test.cpp", "tests/preset_blocks_test.cpp", "tests/shot_twins_test.cpp", "tests/future_path_test.cpp", "tests/hold_still_test.cpp",
    "verification/rollback_regression_test.cpp",
)
if (ROOT / "ControllerInputOverlay/tests/protocol_test.cpp").is_file():
    TESTS += ("ControllerInputOverlay/tests/protocol_test.cpp",)

compiler = sys.argv[1] if len(sys.argv) > 1 else next((name for name in ("clang++", "g++", "cl") if shutil.which(name)), None)
if not compiler:
    raise SystemExit("No C++ compiler found. Supply compiler path or install C++17 compiler.")


def run(folder, i, name):
    target = pathlib.Path(folder) / (f"test_{i}.exe" if os.name == "nt" else f"test_{i}")
    source = ROOT / name
    if pathlib.Path(compiler).name.lower() in ("cl", "cl.exe"):
        cmd = [compiler, "/nologo", "/std:c++17", "/EHsc", "/W4", f"/I{ROOT}", f"/I{ROOT / 'ControllerInputOverlay' / 'include'}", str(source), f"/Fe:{target}", f"/Fo:{target}.obj"]
    else:
        cmd = [compiler, "-std=c++17", "-Wall", "-Wextra", "-pedantic", "-O1", "-I", str(ROOT), "-I", str(ROOT / "ControllerInputOverlay" / "include"), str(source), "-o", str(target)]
    print("compile:", name, flush=True)
    subprocess.run(cmd, check=True)
    subprocess.run([str(target)], check=True)


with tempfile.TemporaryDirectory(prefix="checkpoint-tests-") as folder:
    with ThreadPoolExecutor(3) as pool:  # Each test stands on its own.
        for done in [pool.submit(run, folder, i, name) for i, name in enumerate(TESTS)]:
            done.result()
    print(f"PASS: {len(TESTS)} portable C++ tests with {compiler}")
