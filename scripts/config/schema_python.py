"""Select the editor and hook interpreter for the offline definition reader."""
from functools import lru_cache
import os
from pathlib import Path
import shutil
import subprocess
import sys

from ue_conf import UEConfError, resolve_conf


@lru_cache(maxsize=1)
def resolve_python():
    candidates = [sys.executable]
    config_dir = Path(__file__).resolve().parent
    failures = []
    try:
        settings, _ = resolve_conf(str(config_dir))
    except (OSError, UEConfError, UnicodeDecodeError) as exc:
        failures.append(f"Configured engine Python unavailable: {exc}")
        settings = {}
    for engine in (settings.get("UE_PATH"), os.environ.get("UE_PATH")):
        if engine:
            candidates.append(str(Path(engine) / "Engine/Binaries/ThirdParty/Python3/Win64/python.exe"))
    candidates.extend(filter(None, (shutil.which(cmd) for cmd in ("python", "python3", "py"))))
    probe = ("import sys; assert sys.version_info >= (3, 10); "
             "from referencing import Registry; from jsonschema import Draft7Validator; "
             "r=Registry(); Draft7Validator({},registry=r,_resolver=r.resolver()).validate({}); "
             "print(sys.executable)")
    for executable in dict.fromkeys(candidates):
        try:
            result = subprocess.run([executable, "-E", "-B", "-c", probe], stdin=subprocess.DEVNULL,
                                    capture_output=True, text=True, timeout=10)
        except (OSError, subprocess.TimeoutExpired) as exc:
            failures.append(f"{executable}: {exc}")
            continue
        if result.returncode == 0 and Path(result.stdout.strip()).is_file():
            return result.stdout.strip()
        failures.append(f"{executable}: {result.stderr.strip() or result.returncode}")
    raise RuntimeError("Definition discovery requires Python with jsonschema >= 4.18 and referencing. "
                       "Install them in the configured engine Python or a Python on PATH.\n" + "\n".join(failures))


if __name__ == "__main__":
    try:
        print(resolve_python())
    except (OSError, ValueError, RuntimeError) as error:
        sys.exit(str(error))
