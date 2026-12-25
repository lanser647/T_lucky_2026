#!/usr/bin/env python3
"""Convert WAV ringtones to 16 kHz 16-bit signed LE mono raw PCM for firmware embedding."""
import argparse
import array
import math
from pathlib import Path
import struct
import wave


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DEFAULT_ENERGETIC = ROOT / "main/assets/audio/time-alarm.wav"
DEFAULT_GENTLE = ROOT / "main/assets/audio/notification-success-soft.wav"
DEFAULT_OUT_DIR = ROOT / "main/modules/audio/assets"

TARGET_SR = 16000
TARGET_PEAK_DBFS = -3.0
SILENCE_DBFS = -45.0
TRIM_MARGIN_MS = 5
FADE_MS = 10


def read_wav_mono(path: Path) -> tuple[int, list[float]]:
    """Read uncompressed PCM WAV (8/16/24/32-bit) and downmix to mono float [-1, 1]."""
    with wave.open(str(path), "rb") as wf:
        if wf.getcomptype() != "NONE":
            raise SystemExit(f"Unsupported compressed WAV: {path}")
        channels = wf.getnchannels()
        width = wf.getsampwidth()
        rate = wf.getframerate()
        raw = wf.readframes(wf.getnframes())

    frame_bytes = channels * width
    n_frames = len(raw) // frame_bytes
    samples = [0.0] * n_frames

    if width == 1:
        for i in range(n_frames):
            acc = 0.0
            base = i * frame_bytes
            for c in range(channels):
                acc += (raw[base + c] - 128) / 128.0
            samples[i] = acc / channels
    elif width == 2:
        vals = array.array("h")
        vals.frombytes(raw)
        if channels == 1:
            samples = [v / 32768.0 for v in vals]
        else:
            for i in range(n_frames):
                base = i * channels
                samples[i] = sum(vals[base : base + channels]) / (channels * 32768.0)
    elif width == 3:
        for i in range(n_frames):
            acc = 0.0
            base = i * frame_bytes
            for c in range(channels):
                pos = base + c * 3
                b0, b1, b2 = raw[pos], raw[pos + 1], raw[pos + 2]
                v = b0 | (b1 << 8) | (b2 << 16)
                if v & 0x800000:
                    v -= 0x1000000
                acc += v / 8388608.0
            samples[i] = acc / channels
    elif width == 4:
        vals = array.array("i")
        vals.frombytes(raw)
        if channels == 1:
            samples = [v / 2147483648.0 for v in vals]
        else:
            for i in range(n_frames):
                base = i * channels
                samples[i] = sum(vals[base : base + channels]) / (channels * 2147483648.0)
    else:
        raise SystemExit(f"Unsupported sample width {width} in {path}")
    return rate, samples


def resample_mono(samples: list[float], src_sr: int, dst_sr: int) -> list[float]:
    """Resample mono float audio using a windowed-sinc filter."""
    if src_sr == dst_sr or not samples:
        return list(samples)
    ratio = dst_sr / src_sr
    out_len = max(1, int(round(len(samples) * ratio)))
    cutoff = min(1.0, ratio) * 0.92
    half_width = int(math.ceil(8.0 / min(1.0, ratio)))
    out = [0.0] * out_len
    n = len(samples)

    for i in range(out_len):
        center = i / ratio
        start = max(0, int(math.floor(center)) - half_width)
        end = min(n - 1, int(math.floor(center)) + half_width)
        acc = 0.0
        norm = 0.0
        for j in range(start, end + 1):
            x = j - center
            if abs(x) < 1e-9:
                sinc = cutoff
            else:
                pix = math.pi * x
                sinc = math.sin(pix * cutoff) / pix
            u = (x / half_width + 1.0) * 0.5
            window = 0.42 - 0.5 * math.cos(2.0 * math.pi * u) + 0.08 * math.cos(4.0 * math.pi * u)
            w = sinc * window
            acc += samples[j] * w
            norm += w
        out[i] = acc / norm if norm > 1e-9 else 0.0
    return out


def trim_silence(samples: list[float], sr: int) -> list[float]:
    """Trim leading and trailing silence while preserving a short margin."""
    if not samples:
        return samples
    threshold = 10.0 ** (SILENCE_DBFS / 20.0)
    first = 0
    while first < len(samples) and abs(samples[first]) < threshold:
        first += 1
    if first >= len(samples):
        return samples
    last = len(samples) - 1
    while last > first and abs(samples[last]) < threshold:
        last -= 1
    margin = int(sr * TRIM_MARGIN_MS / 1000)
    return samples[max(0, first - margin) : min(len(samples), last + 1 + margin)]


def normalize_and_fade(samples: list[float], sr: int) -> list[int]:
    """Normalize peak loudness and apply 10 ms cosine fade-in / fade-out."""
    if not samples:
        return []
    peak = max(abs(x) for x in samples)
    target = 10.0 ** (TARGET_PEAK_DBFS / 20.0)
    gain = (target / peak) if peak > 1e-6 else 1.0
    scaled = [max(-1.0, min(1.0, x * gain)) for x in samples]

    fade = min(int(sr * FADE_MS / 1000), len(scaled) // 2)
    for i in range(fade):
        ramp = 0.5 * (1.0 - math.cos(math.pi * i / fade))
        scaled[i] *= ramp
        scaled[-1 - i] *= ramp

    return [max(-32768, min(32767, int(round(x * 32767.0)))) for x in scaled]


def synthesize_fallback(kind: str, sr: int = TARGET_SR) -> list[float]:
    """Offline fallback synthesis when external WAV files are absent."""
    if kind == "gentle":
        notes = [(0.00, 523.25), (0.18, 659.25), (0.36, 783.99), (0.54, 1046.50)]
        total = int(sr * 1.45)
        buf = [0.0] * total
        for onset, freq in notes:
            start = int(onset * sr)
            for i in range(start, total):
                t = (i - start) / sr
                attack = min(1.0, t / 0.008)
                env = attack * math.exp(-t * 5.2)
                buf[i] += env * (0.75 * math.sin(2.0 * math.pi * freq * t) +
                                 0.25 * math.sin(2.0 * math.pi * freq * 2.0 * t))
        return buf

    total = int(sr * 1.60)
    buf = [0.0] * total
    for beat in (0.0, 0.22, 0.44, 0.88, 1.10, 1.32):
        start = int(beat * sr)
        length = int(0.13 * sr)
        for j in range(length):
            if start + j >= total:
                break
            t = j / sr
            env = min(1.0, t / 0.004) * min(1.0, (length - 1 - j) / (0.01 * sr))
            buf[start + j] += env * (0.65 * math.sin(2.0 * math.pi * 1760.0 * t) +
                                     0.35 * math.sin(2.0 * math.pi * 2637.0 * t))
    return buf


def convert_one(src: Path | None, dst: Path, kind: str, synthesize: bool) -> None:
    if not synthesize and src and src.exists():
        sr, samples = read_wav_mono(src)
        origin = f"{src.name} ({sr} Hz)"
    else:
        sr = TARGET_SR
        samples = synthesize_fallback(kind, sr)
        origin = f"synthesized-{kind} ({sr} Hz)"

    samples = resample_mono(samples, sr, TARGET_SR)
    samples = trim_silence(samples, TARGET_SR)
    pcm = normalize_and_fade(samples, TARGET_SR)
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_bytes(struct.pack(f"<{len(pcm)}h", *pcm))
    peak = max((abs(v) for v in pcm), default=0)
    peak_db = 20.0 * math.log10(peak / 32767.0) if peak else -99.0
    print(f"{dst.name}: from {origin} -> {len(pcm)} frames ({len(pcm) / TARGET_SR:.2f}s, "
          f"{len(pcm) * 2} B, peak={peak_db:.1f} dBFS)")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--energetic", type=Path, default=DEFAULT_ENERGETIC)
    parser.add_argument("--gentle", type=Path, default=DEFAULT_GENTLE)
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT_DIR)
    parser.add_argument("--synthesize", action="store_true", help="Force offline synthetic tones")
    args = parser.parse_args()

    convert_one(args.energetic, args.out_dir / "alarm_energetic.pcm", "energetic", args.synthesize)
    convert_one(args.gentle, args.out_dir / "alarm_gentle.pcm", "gentle", args.synthesize)


if __name__ == "__main__":
    main()
