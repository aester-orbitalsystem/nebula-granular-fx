"""Writes phrase.wav, the sound of the render_tool test. Usage: python3 tests/audio/phrase.py"""
import math
import pathlib
import struct
import wave

RATE = 22050
# start in seconds, length in seconds, MIDI note
NOTES = [(0.0, 0.45, 65), (0.5, 0.3, 68), (0.85, 0.7, 72), (1.7, 0.25, 70), (2.0, 0.9, 68),
         (3.1, 0.3, 63), (3.45, 0.3, 65), (3.8, 1.2, 60)]

sound = [0.0] * int(5.3 * RATE)
for start, length, note in NOTES:
    pitch = 440.0 * 2.0 ** ((note - 69) / 12.0)
    first = int(start * RATE)
    for i in range(int(length * RATE)):
        t = i / RATE
        level = min(1.0, t / 0.02) * min(1.0, (length - t) / 0.08)
        phase = 2.0 * math.pi * pitch * t + 0.15 * math.sin(2.0 * math.pi * 5.0 * t)
        # The higher harmonics come later and leave earlier, as in a brass instrument.
        sound[first + i] += level * sum(level ** k / k * math.sin(k * phase) for k in range(1, 9))

loudest = max(map(abs, sound))
with wave.open(str(pathlib.Path(__file__).with_name("phrase.wav")), "wb") as file:
    file.setnchannels(1)
    file.setsampwidth(2)
    file.setframerate(RATE)
    file.writeframes(b"".join(struct.pack("<h", round(0.7 * 32767 * s / loudest)) for s in sound))
