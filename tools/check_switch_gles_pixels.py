"""Check the same pixel and checksum code used by the Switch probe."""
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parent.parent
FIXTURE = """
#include "pixels.h"
#include <stdint.h>

int main(void)
{
    uint8_t samples[GLES_SAMPLE_COUNT][4] = {
        {32, 64, 128, 255}, {255, 0, 0, 255}, {0, 255, 0, 255},
    };
    uint32_t checksum = 0;
    if (!switch_gles_check_pixels(samples, &checksum) || checksum != 0xbfa8ac8e)
        return 1;
    samples[2][1] = 254;
    if (switch_gles_check_pixels(samples, &checksum))
        return 2;
    return 0;
}
"""

with TemporaryDirectory(dir=ROOT) as directory:
    executable = Path(directory) / "pixels"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Werror", "-Iswitch/render",
                    "switch/render/pixels.c", "-x", "c", "-", "-o", executable],
                   cwd=ROOT, input=FIXTURE, text=True, check=True)
    subprocess.run([executable], check=True)
print("Switch GLES pixel verification OK")
