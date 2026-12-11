"""Check isolated city voices against the same placed host muted and restored in PIE."""
import argparse
from array import array
import json
from pathlib import Path
import wave


def loudest_window(wav, begin, end):
    rate = wav.getframerate()
    window = rate // 4
    wav.setpos(round(begin * rate))
    levels = []
    while wav.tell() + window <= min(wav.getnframes(), int(end * rate)):
        samples = array("h", wav.readframes(window))
        levels.append((sum(x*x for x in samples) / len(samples)) ** 0.5)
    if not levels:
        raise ValueError(f"No complete samples between {begin} and {end}")
    return max(levels)


def compare(folder, voice):
    timing = json.loads((folder / "timing.json").read_bytes())
    valid_recipe = (timing["wind"] > 0 and timing["bird"] == timing["raven"] == 0 if voice == "wind"
                    else timing["wind"] == 0 and timing["bird"] > 0 and timing["raven"] > 0)
    with wave.open(str(folder / "listener.wav")) as wav:
        if wav.getsampwidth() != 2 or not valid_recipe:
            raise ValueError(f"Unexpected recording format or recipe in {folder}")
        on = loudest_window(wav, 0.8, timing["mute"] - 0.8)
        muted = loudest_window(wav, timing["mute"] + 0.8, timing["restore"] - 0.8)
        restored = loudest_window(wav, timing["restore"] + 0.8, timing["end"] - 0.8)
    result = dict(voice=voice, audible=on, muted=muted, restored=restored)
    (folder / "levels.json").write_text(json.dumps(result, indent=2))
    if muted != 0 or min(on, restored) <= 1:
        raise ValueError(f"Listener control failed: {result}")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("voice", choices=("wind", "bird"))
    args = parser.parse_args()
    print(compare(args.folder, args.voice))
