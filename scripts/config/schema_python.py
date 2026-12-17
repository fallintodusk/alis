"""Select the editor and hook interpreter for the offline definition reader."""
from functools import lru_cache
import os
from pathlib import Path
import shutil
import subprocess
import sys

from ue_conf import UEConfError, resolve_conf


def engine_python(root):
    directory = Path(root) / "Engine/Source/ThirdParty/Python3"
    result = subprocess.run(
        ["cmd.exe", "/d", "/u", "/c", "call", r".\PythonVersions.bat", "Win64", "&&", "set", "PYTHON_EXE"],
        cwd=directory, stdin=subprocess.DEVNULL, capture_output=True, timeout=10, check=True,
    )
    for line in result.stdout.decode("utf-16-le").splitlines():
        name, _, executable = line.partition("=")
        if name == "PYTHON_EXE" and Path(executable).is_absolute():
            return executable
    raise ValueError(f"{directory}/PythonVersions.bat did not report PYTHON_EXE")


def _candidates(failures):
    yield sys.executable
    config_dir = Path(__file__).resolve().parent
    try:
        settings, _ = resolve_conf(str(config_dir))
    except (OSError, UEConfError, UnicodeDecodeError) as exc:
        failures.append(f"Configured engine Python unavailable: {exc}")
        settings = {}
    root = settings.get("UE_PATH") or os.environ.get("UE_PATH")
    if sys.platform == "win32" and root:
        try:
            yield engine_python(root)
        except (OSError, ValueError, subprocess.SubprocessError) as exc:
            failures.append(f"Engine Python unavailable under {root}: {exc}")
    yield from filter(None, (shutil.which(cmd) for cmd in ("python", "python3", "py")))


@lru_cache(maxsize=1)
def resolve_python():
    failures = []
    seen = set()
    probe = ("import sys; assert sys.version_info >= (3, 10); "
             "from referencing import Registry; from jsonschema import Draft7Validator; "
             "r=Registry(); Draft7Validator({},registry=r,_resolver=r.resolver()).validate({}); "
             "print(sys.executable)")
    for executable in _candidates(failures):
        executable = os.path.normpath(executable)
        key = os.path.normcase(executable)
        if key in seen:
            continue
        seen.add(key)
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
