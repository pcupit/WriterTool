"""Generate the short WriterOS timer bell as a 16-bit PCM WAV."""

import math
import struct
import sys
import wave


rate = 48000
frames = bytearray()
for index in range(rate * 3 // 5):
    time = index / rate
    strike = min(time * 250, 1.0)
    tone = 0.57 * math.exp(-time * 9) * math.sin(math.tau * 880 * time)
    tone += 0.24 * math.exp(-time * 13) * math.sin(math.tau * 1320 * time)
    tone += 0.19 * math.exp(-time * 24) * math.sin(math.tau * 2376 * time)
    taper = min((0.6 - time) * 200, 1.0)
    frames.extend(struct.pack("<h", round(20000 * strike * tone * taper)))

with wave.open(sys.argv[1], "wb") as bell:
    bell.setparams((1, 2, rate, 0, "NONE", "not compressed"))
    bell.writeframes(frames)
