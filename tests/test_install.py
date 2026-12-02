from collections import Counter
import errno
from pathlib import Path
import subprocess
import tempfile
from threading import Event, Thread

header_check = subprocess.run(["make", "-q", "-W", "src/kmask_ui.h", "build/kilix-mask"])
assert header_check.returncode == 1, "UI header change did not invalidate the editor"
with tempfile.TemporaryDirectory(dir=".") as tmp:
    root = Path(tmp).resolve()
    cmd = ["make", "-s", "install", f"DESTDIR={root}"]
    exe = root / "usr/local/bin/kilix-mask"
    subprocess.run(cmd, check=True)
    done = Event()
    counts = Counter()
    def launch():
        while not done.is_set():
            try:
                status = subprocess.run([exe, "--help"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode
                counts[f"exit {status}"] += 1
            except OSError as err:
                counts[errno.errorcode[err.errno]] += 1
    thread = Thread(target=launch)
    thread.start()
    try:
        for _ in range(12):
            subprocess.run(cmd, check=True)
    finally:
        done.set()
        thread.join()
    print(dict(counts))
    assert set(counts) == {"exit 0"}, counts
