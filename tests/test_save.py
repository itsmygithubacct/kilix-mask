"""A failed regular-file save must preserve the previous mask."""
import ctypes
import os
from pathlib import Path
import resource
import signal
import subprocess
import tempfile

build = Path(os.environ.get("BUILD_DIR", "build"))
lib = ctypes.CDLL(str((build / "libkilix-mask.so").resolve()))
lib.kmask_save.restype = ctypes.c_bool
lib.kmask_create.restype = ctypes.c_bool
mask = ctypes.c_void_p()
assert lib.kmask_create(ctypes.byref(mask), 32, 32, 1)
with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / "mask.png"
    name = os.fsencode(path)
    assert lib.kmask_save(mask, name)
    original = path.read_bytes()
    if os.geteuid():
        path.chmod(0o200)
        result = subprocess.run([build / "kilix-mask", "--size", "256x256", "--render",
                                 Path(directory) / "out.ppm", path])
        path.chmod(0o600)
        assert result.returncode != 0
    signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
    limit = resource.getrlimit(resource.RLIMIT_FSIZE)
    resource.setrlimit(resource.RLIMIT_FSIZE, (128, limit[1]))
    assert not lib.kmask_save(mask, name)
    assert path.read_bytes() == original
    assert list(path.parent.iterdir()) == [path]
