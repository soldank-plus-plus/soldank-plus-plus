import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time


def smoke_test(executable, arguments, runtime, env):
    log_path = runtime / (executable.stem + ".log")
    with log_path.open("wb") as log:
        with subprocess.Popen(
            [str(executable), *arguments],
            cwd=runtime,
            env=env,
            stdout=log,
            stderr=subprocess.STDOUT,
        ) as process:
            try:
                deadline = time.monotonic() + 60
                while time.monotonic() < deadline:
                    output = log_path.read_text(encoding="utf-8", errors="replace")
                    if process.poll() is not None:
                        raise RuntimeError(f"{executable.name} exited with code {process.returncode}")
                    if "Failed to listen" in output:
                        raise RuntimeError(f"{executable.name} failed to bind its port")
                    if re.search(r"FPS: [1-9][0-9]*\b", output):
                        print(f"{executable.name} reached its main loop", flush=True)
                        return
                    time.sleep(0.25)
                raise TimeoutError(f"{executable.name} did not report FPS within 60 seconds")
            finally:
                if process.poll() is None:
                    process.kill()
                    process.wait()
                print(log_path.read_text(encoding="utf-8", errors="replace")[-8000:], flush=True)


def main():
    build = Path(sys.argv[1]).resolve()
    binaries = build / sys.argv[2]
    repo = Path(__file__).resolve().parents[2]
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    assets = re.search(r"^CPM_PACKAGE_spp_assets_SOURCE_DIR:INTERNAL=(.+)$", cache, re.MULTILINE)
    if not assets:
        raise RuntimeError("The build did not download the runtime assets")

    env = os.environ.copy()
    if sys.platform.startswith("linux"):
        env["LIBGL_ALWAYS_SOFTWARE"] = "1"
        library_paths = [str(binaries)]
        if env.get("LD_LIBRARY_PATH"):
            library_paths.append(env["LD_LIBRARY_PATH"])
        env["LD_LIBRARY_PATH"] = os.pathsep.join(library_paths)

    suffix = ".exe" if os.name == "nt" else ""
    with tempfile.TemporaryDirectory(prefix="soldank-smoke-") as directory:
        runtime = Path(directory)
        shutil.copytree(assets[1], runtime, dirs_exist_ok=True)
        shutil.copytree(binaries / "fonts", runtime / "fonts", dirs_exist_ok=True)
        shutil.copytree(build / "daslib", runtime / "daslib")
        shutil.copyfile(repo / "docker/server.ini", runtime / "soldat.ini")
        (runtime / "lobby_servers.txt").touch()
        failed = False
        for name, arguments in (("server", []), ("client", ["--local", "--windowed"])):
            try:
                smoke_test(binaries / f"{name}{suffix}", arguments, runtime, env)
            except (OSError, RuntimeError) as error:
                print(error, file=sys.stderr, flush=True)
                failed = True
        if failed:
            sys.exit(1)


if __name__ == "__main__":
    main()
