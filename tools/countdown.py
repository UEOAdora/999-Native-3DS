"""Align the ACG clock cues and pace the opening around repeated frames."""

import itertools

import numpy as np
from scipy.signal import butter, find_peaks, sosfilt

RATE = 24000
START = 228
STEP = 18
FPS = 15
# Times in the verified ACG reference capture, including two repeated bursts.
REFERENCE = np.array(
    [
        14.350,
        16.146,
        16.638,
        17.632,
        18.644,
        19.634,
        20.126,
        21.136,
        22.132,
        23.620,
        24.623,
    ]
)


def peaks(samples):
    # The high harmonic of the clock is well separated from the waves.
    band = butter(4, [4550, 4820], btype="bandpass", fs=RATE, output="sos")
    tone = sosfilt(band, samples)
    power = np.convolve(tone**2, np.ones(240) / 240, "same")
    return find_peaks(power, height=245**2, distance=RATE * 0.18)[0]


def splice(dst, at, src, center):
    # 200 ms of the original track with 30 ms raised cosine edges.
    half = RATE // 10
    edge = RATE * 30 // 1000
    gain = np.ones(half * 2)
    gain[:edge] = np.sin(np.linspace(0, np.pi / 2, edge)) ** 2
    gain[-edge:] = gain[:edge][::-1]
    region = dst[at - half : at + half]
    region += gain * (src[center - half : center + half] - region)


def align(pcm):
    src = np.frombuffer(pcm, "<i2").astype(float)
    old = peaks(src)
    if old.shape != REFERENCE.shape or np.max(abs(old / RATE - REFERENCE)) > 0.014:
        raise ValueError(
            "Unexpected ACG opening audio. Check the DeSmuME reference before editing cues."
        )
    dst = src.copy()
    for peak in old:
        # Fill the former burst from its own adjacent ambience.
        splice(dst, peak, src, peak - RATE // 4)
    unique = np.delete(old, [2, 6])
    # The loudest point is about 30 ms after the attack. Leave zero silent.
    target = (START + STEP * np.arange(9)) * (RATE // FPS) + RATE * 30 // 1000
    for at, peak in zip(target, unique, strict=True):
        splice(dst, at, src, peak)
    fixed = np.rint(dst).astype("<i2")
    if not np.array_equal(peaks(fixed), target):
        raise ValueError("Countdown failed cue alignment check")
    return fixed.tobytes()


def schedule(frames):
    """Bound motion holds while preserving every input frame and clock cue."""
    repeat = np.array([False] + [b == a for a, b in itertools.pairwise(frames)])
    moving = np.flatnonzero(~repeat & (np.arange(len(frames)) > 0))
    anchors = range(START, START + 10 * STEP, STEP)
    original = np.arange(len(frames)) * 4
    desired = original.astype(float)
    # Relax adjacent holds between motion changes. Limit each move to two
    # refreshes. A repeated frame needs only a copy, a new frame needs SD I/O.
    for _ in range(12):
        for a, b, c in zip(moving, moving[1:], moving[2:]):
            if b in anchors:
                continue
            low = max(original[b] - 2, desired[a] + 3 + 2 * (b - a - 1))
            high = min(original[b] + 2, desired[c] - 3 - 2 * (c - b - 1))
            desired[b] = np.clip((desired[a] + desired[c]) / 2, low, high)
    for a, b in itertools.pairwise(moving):
        if b - a == 2 and a + 1 not in anchors:
            desired[a + 1] = min(desired[b] - 3, (desired[b] + desired[a]) / 2)
    ticks = np.rint(desired).astype(int)
    assert np.all(ticks[list(anchors)] == original[list(anchors)])
    assert np.all(np.diff(ticks) >= np.where(repeat[1:], 2, 3))
    assert np.max(np.diff(ticks[moving])) <= 6
    return ticks, repeat
