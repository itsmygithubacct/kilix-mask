"""Exercise the README snippet with a deliberately insufficient capacity."""
from pathlib import Path
import subprocess
import tempfile

readme = Path("README.md").read_text()
section = readme.split("## Rectangles", 1)[1]
example = section.split("```c", 1)[1].split("```", 1)[0]
with tempfile.TemporaryDirectory() as tmp:
    source = Path(tmp) / "example.c"
    binary = Path(tmp) / "example"
    source.write_text("""
#include <stddef.h>
#include <stdbool.h>
#include <assert.h>
typedef struct { int x, y, w, h; } kmask_rect;
static int mask, other, region;
static bool kmask_decompose(int m, int r, kmask_rect *b, kmask_rect *h,
                            size_t capacity, size_t *needed) {
    *needed = capacity + 1;
    return false;
}
static void kmask_apply(int m, int r, kmask_rect *b, kmask_rect *h, size_t n) {
    assert(0 && "incomplete decomposition applied");
}
int main(void) {
""" + example + "\n}")
    subprocess.run(["cc", source, "-o", binary], check=True)
    subprocess.run([binary], check=True)
