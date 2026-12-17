"""Start one node of the Windows process containment test tree."""
import os
from pathlib import Path
import subprocess
import sys
import time


def node(here: Path, depth: int, mode: str) -> None:
    marker = here / f'{depth}.tmp'
    marker.write_text(str(os.getpid()))
    marker.replace(here / f'{depth}.pid')
    print(f'owned node {depth}', flush=True)
    if depth:
        subprocess.Popen([sys.executable, '-S', '-B', __file__, str(here), str(depth - 1), mode])
        if mode == 'escape':
            deadline = time.monotonic() + 4
            while not (here / '0.pid').exists() and time.monotonic() < deadline:
                time.sleep(.02)
            return
    time.sleep(60)


if __name__ == '__main__':
    node(Path(sys.argv[1]), int(sys.argv[2]), sys.argv[3])
