"""Compare the CLI event listings and stereo harmonizer output of two builds."""
import argparse
import pathlib
import subprocess
import tempfile
import wave

import numpy as np


def signal(rate, filename):
    t = np.arange(rate * 12) / rate
    notes = np.array([55, 62, 69, 76, 71, 70, 72, 74, 67, 65, 57, 60,
                      62, 60, 69, 68, 67, 65, 60, 59, 57, 55, 55, 55])
    pitch = notes[(t * 2).astype(int)] - 69 + 0.12 * np.sin(35 * t)
    phase = np.cumsum(440 * 2 ** (pitch / 12) * 2 * np.pi / rate)
    level = 11500 * np.clip(np.minimum(t % .5, .44 - t % .5) * 50, 0, 1)
    tone = np.sin(phase) + .32 * np.sin(2 * phase) + .17 * np.sin(3 * phase)
    with wave.open(str(filename), 'wb') as out:
        out.setparams((1, 2, rate, 0, 'NONE', ''))
        out.writeframes((level * tone).astype('<i2').tobytes())


def render(build, source, dest):
    listing = subprocess.check_output([build / 'violinmidi_wav', source])
    subprocess.run([build / 'violinmidi_harmonize', source, dest], check=True,
                   stdout=subprocess.DEVNULL)
    if b' ON ' not in listing or dest.stat().st_size <= 44:
        raise SystemExit('Leere Messung')
    return listing, dest.read_bytes()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('baseline', type=pathlib.Path)
    parser.add_argument('candidate', type=pathlib.Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        folder = pathlib.Path(tmp)
        for rate in (44100, 48000):
            source = folder / f'{rate}.wav'
            signal(rate, source)
            first = render(args.baseline, source, folder / 'a.wav')
            second = render(args.candidate, source, folder / 'b.wav')
            if first != second:
                raise SystemExit(f'Abweichung bei {rate} Hz')
            print(f'{rate} Hz · Notenliste und Audio identisch')
