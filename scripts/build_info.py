# PlatformIO pre-build script: writes the git short hash, a dirty flag and the build stamp
# into a generated header in the build directory, so every image records which source it came from.
import datetime
import os
import subprocess

Import("env")  # noqa: F821  (provided by PlatformIO)


def git(*args):
    try:
        return subprocess.check_output(["git", *args], stderr=subprocess.DEVNULL, text=True).strip()
    except (OSError, subprocess.CalledProcessError):
        return ""


short_hash = git("rev-parse", "--short", "HEAD") or "nogit"
dirty = "-dirty" if git("status", "--porcelain") else ""
stamp = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")

gen_dir = os.path.join(env.subst("$BUILD_DIR"), "gen")
os.makedirs(gen_dir, exist_ok=True)
with open(os.path.join(gen_dir, "build_info_gen.h"), "w", encoding="utf-8") as f:
    f.write('#define BUILD_GIT_HASH "%s%s"\n' % (short_hash, dirty))
    f.write('#define BUILD_STAMP "%s"\n' % stamp)

env.Append(CPPPATH=[gen_dir])
