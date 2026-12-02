#!/usr/bin/env python3
"""Generate offline neural TTS WAV audio pack for M5Stack Tab5 English Trainer.

Produces:
  - <out_dir>/english_trainer/vocab.json
  - <out_dir>/english_trainer/audio/<id>.wav        (standard speed, 16kHz mono 16-bit PCM)
  - <out_dir>/english_trainer/audio/<id>_slow.wav   (0.75x slow speed, -25% rate)
  - <out_dir>/english_trainer/audio/<id>_sent.wav   (full example sentence)
  - <out_dir>/english_trainer/audio/sfx_ok.wav      (correct chime)
  - <out_dir>/english_trainer/audio/sfx_err.wav     (wrong gentle tone)
  - <out_dir>/english_trainer/audio/sfx_win.wav     (celebration fanfare)
And zips the folder to --zip <path> for easy microSD card extraction.
"""

from __future__ import annotations

import argparse
import asyncio
import json
import math
import shutil
import struct
import subprocess
import tempfile
import wave
import zipfile
from pathlib import Path

import edge_tts
import imageio_ffmpeg

PROJECT_DIR = Path(__file__).resolve().parent.parent
DEFAULT_VOCAB = PROJECT_DIR / "data" / "vocab_grade5.json"
DEFAULT_VOICE = "en-US-JennyNeural"
SAMPLE_RATE = 16000


def write_tone_wav(path: Path, notes: list[tuple[float, float, float]], sample_rate: int = SAMPLE_RATE) -> None:
    """Synthesize a clean multi-note chime WAV (list of (freq_hz, duration_sec, volume))."""
    samples = bytearray()
    for freq, dur, vol in notes:
        n = int(sample_rate * dur)
        for i in range(n):
            t = i / sample_rate
            # Smooth attack & exponential decay envelope
            attack = min(1.0, i / max(1, int(sample_rate * 0.012)))
            decay = math.exp(-3.2 * (t / max(dur, 0.01)))
            env = attack * decay
            val = (
                0.78 * math.sin(2.0 * math.pi * freq * t)
                + 0.22 * math.sin(2.0 * math.pi * (freq * 2.0) * t)
            )
            pcm = int(max(-32767, min(32767, val * env * vol * 32767)))
            samples.extend(struct.pack("<h", pcm))
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        wf.writeframes(bytes(samples))


def generate_sfx(audio_dir: Path) -> None:
    # Pleasant Duolingo-style rising two-tone chime (C5 -> E5 -> G5)
    write_tone_wav(
        audio_dir / "sfx_ok.wav",
        [(523.25, 0.09, 0.55), (659.25, 0.09, 0.55), (783.99, 0.22, 0.65)],
    )
    # Gentle low two-tone wrong feedback (E4 -> C4)
    write_tone_wav(
        audio_dir / "sfx_err.wav",
        [(329.63, 0.14, 0.45), (261.63, 0.26, 0.45)],
    )
    # Cheerful level-complete fanfare (C5 -> E5 -> G5 -> C6)
    write_tone_wav(
        audio_dir / "sfx_win.wav",
        [
            (523.25, 0.11, 0.55),
            (659.25, 0.11, 0.55),
            (783.99, 0.11, 0.60),
            (1046.50, 0.42, 0.72),
        ],
    )


async def synth_one(
    sem: asyncio.Semaphore,
    ffmpeg_exe: str,
    voice: str,
    text: str,
    rate: str,
    wav_path: Path,
    tmp_dir: Path,
) -> None:
    if wav_path.exists() and wav_path.stat().st_size > 1000:
        return
    async with sem:
        mp3_path = tmp_dir / (wav_path.stem + ".mp3")
        for attempt in range(4):
            try:
                comm = edge_tts.Communicate(text=text, voice=voice, rate=rate)
                await comm.save(str(mp3_path))
                subprocess.run(
                    [
                        ffmpeg_exe,
                        "-y",
                        "-loglevel",
                        "error",
                        "-i",
                        str(mp3_path),
                        "-ac",
                        "1",
                        "-ar",
                        str(SAMPLE_RATE),
                        "-sample_fmt",
                        "s16",
                        "-af",
                        "silenceremove=start_periods=1:start_threshold=-45dB:detection=peak,areverse,silenceremove=start_periods=1:start_threshold=-45dB:detection=peak,areverse,apad=pad_dur=0.06",
                        str(wav_path),
                    ],
                    check=True,
                )
                mp3_path.unlink(missing_ok=True)
                return
            except Exception as exc:
                if attempt == 3:
                    raise RuntimeError(f"Failed TTS for {wav_path.name} ({text!r}): {exc}") from exc
                await asyncio.sleep(1.2 * (attempt + 1))


async def generate_all(vocab_path: Path, out_dir: Path, voice: str, concurrency: int) -> None:
    data = json.loads(vocab_path.read_text(encoding="utf-8"))
    pack_root = out_dir / "english_trainer"
    audio_dir = pack_root / "audio"
    audio_dir.mkdir(parents=True, exist_ok=True)
    shutil.copy2(vocab_path, pack_root / "vocab.json")

    generate_sfx(audio_dir)

    ffmpeg_exe = imageio_ffmpeg.get_ffmpeg_exe()
    sem = asyncio.Semaphore(concurrency)

    jobs = []
    with tempfile.TemporaryDirectory() as tmp_str:
        tmp_dir = Path(tmp_str)
        for unit in data["units"]:
            for item in unit["words"]:
                wid = item["id"]
                word = item["word"]
                sent = item["sentence"]
                jobs.append((word, "+0%", audio_dir / f"{wid}.wav"))
                jobs.append((word, "-25%", audio_dir / f"{wid}_slow.wav"))
                jobs.append((sent, "-5%", audio_dir / f"{wid}_sent.wav"))

        total = len(jobs)
        done = 0

        async def run_job(text: str, rate: str, target: Path) -> None:
            nonlocal done
            await synth_one(sem, ffmpeg_exe, voice, text, rate, target, tmp_dir)
            done += 1
            if done % 30 == 0 or done == total:
                print(f"[audio] {done}/{total} WAV files ready", flush=True)

        await asyncio.gather(*(run_job(t, r, p) for t, r, p in jobs))


def pack_zip(out_dir: Path, zip_path: Path) -> None:
    pack_root = out_dir / "english_trainer"
    zip_path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for file_path in sorted(pack_root.rglob("*")):
            if file_path.is_file():
                arcname = file_path.relative_to(out_dir)
                zf.write(file_path, arcname)
    print(f"[zip] Created {zip_path} ({zip_path.stat().st_size / (1024 * 1024):.2f} MB)")


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate offline neural TTS WAV pack for Tab5 English Trainer.")
    parser.add_argument("--vocab", type=Path, default=DEFAULT_VOCAB)
    parser.add_argument("--out-dir", type=Path, default=Path("/tmp/tab5_english_audio_build"))
    parser.add_argument("--zip", type=Path, default=PROJECT_DIR.parent.parent / "docs" / "firmware" / "english_trainer" / "english_trainer_sd_pack.zip")
    parser.add_argument("--voice", default=DEFAULT_VOICE)
    parser.add_argument("--concurrency", type=int, default=8)
    args = parser.parse_args()

    asyncio.run(generate_all(args.vocab, args.out_dir, args.voice, args.concurrency))
    pack_zip(args.out_dir, args.zip)


if __name__ == "__main__":
    main()
