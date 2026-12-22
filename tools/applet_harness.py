#!/usr/bin/env python3
# applet_harness.py - one command per applet TID: boot the HLE stack, ask the
# harness (nx2_loader -> fs_nx2 nx2:hlp relay -> pm:shell LaunchProgramEx ->
# nx2:ldr dynamic create) to launch that TID, then emit an automatic verdict
# (PASS/FAIL + reason), the guest framebuffer as PPM, and the serial log.
#
# usage: applet_harness.py <tid-hex> [timeout_s]      # single applet
#        applet_harness.py --default [timeout_s]      # no applet: boot regression
#
# Outputs land in nx2_sysmodule_runner/shots/:
#   ser_<tid>.log    full serial log
#   frame_<tid>.ppm  framebuffer snapshot at end of run
#   verdict_<tid>.txt  one-line verdict + counters
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parent
DUMP_DIR = os.environ.get("NX2_DUMP_DIR", str(REPO_ROOT / "dump"))
BOOT = os.environ.get("NX2_BOOT_DIR", str(REPO_ROOT / "boot_cache"))
SHOTS = str(REPO_ROOT / "shots")
QEMU = os.environ.get("NX2_QEMU_BIN", str(REPO_ROOT / "third_party" / "qemu" / "build" / "qemu-system-aarch64"))
GPU_HOST = os.environ.get("NX2_GPU_BIN", str(REPO_ROOT / "gpu_host" / "nx2_gpu_host"))
MESO_DIR = os.environ.get("NX2_MESO_DIR", str(REPO_ROOT / "third_party" / "Atmosphere" / "mesosphere"))
MESO = f"{BOOT}/mesosphere_virt8.bin"
DEVKITPRO = os.environ.get("DEVKITPRO", "/opt/devkitpro")
CACHE_DIR = os.environ.get(
    "NX2_GPU_CACHE_DIR",
    os.path.join(os.environ.get("XDG_CACHE_HOME", os.path.expanduser("~/.cache")), "nx2_gpu_host", "spirv"),
)

NAMES = {
    0x0400000000001000: "System",
    0x0400000000001001: "Pin",
    0x0400000000001003: "Controller",
    0x0400000000001005: "Viewer",
    0x0400000000001007: "Account",
    0x0400000000001008: "TextEditor",
    0x0400000000001009: "MiiEdit",
    0x040000000000100c: "Overlay",
    0x040000000000100d: "Album",
    0x040000000000100e: "Setting",
    0x040000000000100f: "LibAppletOff",
    0x0400000000001013: "MyPage",
    0x0400000000001015: "Maintenance",
    0x0400000000001041: "NxSwkbd",
    0x0400000000001042: "SystemWeb",
    0x0400000000001043: "LibAppletWeb",
    0x0400000000001045: "News",
    0x0400000000001048: "Splay",
    0x040000000000104b: "LibAppletOff2",
    0x040000000000104c: "QuestSA",
    0x040000000000104d: "Hdr",
    0x0400000000001054: "Vgc",
}

# Native Switch 2 launch specs per TID (from nx2_am.bin 0x1b1360..0x1b1aa8).
APPLET_SPECS = {
    0x0400000000001000: {"mode": "default"},
    0x040000000000100c: {"mode": "am_lib", "applet_id": 0x03, "la_version": 1, "la_mode": 0, "action": 1, "arg_hex": ""},
    0x0400000000001001: {"mode": "am_lib", "applet_id": 0x0a, "la_version": 2, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x0400000000001003: {"mode": "am_lib", "applet_id": 0x0c, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x0400000000001005: {"mode": "am_lib", "applet_id": 0x0e, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x0400000000001007: {"mode": "am_lib", "applet_id": 0x10, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x0400000000001008: {"mode": "am_lib", "applet_id": 0x11, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x0400000000001009: {"mode": "am_lib", "applet_id": 0x12, "la_version": 4, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x040000000000100d: {"mode": "am_lib", "applet_id": 0x15, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x040000000000100e: {"mode": "am_lib", "applet_id": 0x0b, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x040000000000100f: {"mode": "am_lib", "applet_id": 0x01000017, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x0400000000001013: {"mode": "am_lib", "applet_id": 0x1a, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x0400000000001015: {"mode": "maint"},
    0x0400000000001041: {"mode": "am_lib", "applet_id": 0x11, "la_version": 1, "la_mode": 1, "action": 2, "arg_hex": ""},
    0x0400000000001042: {"mode": "am_lib", "applet_id": 0x01000018, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x0400000000001043: {"mode": "am_lib", "applet_id": 0x01000013, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x0400000000001045: {"mode": "am_lib", "applet_id": 0x01000023, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x0400000000001048: {"mode": "am_lib", "applet_id": 0x01000064, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x040000000000104b: {"mode": "am_lib", "applet_id": 0x01000032, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x040000000000104c: {"mode": "sys_swap"},
    0x040000000000104d: {"mode": "am_lib", "applet_id": 0x01000027, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
    0x0400000000001054: {"mode": "am_lib", "applet_id": 0x66, "la_version": 1, "la_mode": 0, "action": 0, "arg_hex": ""},
}


def inspect_ppm(ppm_path):
    """Return (width, height, uniq_colors_nonhud, nonbg_ratio) for a P6 PPM."""
    if not os.path.exists(ppm_path):
        return None
    data = open(ppm_path, "rb").read()
    # Parse P6 header skipping comments
    idx = 0
    tokens = []
    while len(tokens) < 4 and idx < len(data):
        while idx < len(data) and data[idx] in b" \t\r\n":
            idx += 1
        if idx < len(data) and data[idx] == ord("#"):
            nl = data.find(b"\n", idx)
            idx = len(data) if nl < 0 else nl + 1
            continue
        start = idx
        while idx < len(data) and data[idx] not in b" \t\r\n":
            idx += 1
        tokens.append(data[start:idx].decode("ascii", "replace"))
    if len(tokens) < 4 or tokens[0] != "P6":
        return None
    w, h = int(tokens[1]), int(tokens[2])
    payload = data[idx + 1:]
    if len(payload) < w * h * 3 or h <= 48:
        return (w, h, 0, 0.0)
    # Inspect non-HUD region (y >= 48) sampled every 4th pixel for speed.
    row_bytes = w * 3
    bg = payload[48 * row_bytes : 48 * row_bytes + 3]
    colors = set()
    nonbg = 0
    sampled = 0
    for y in range(48, h, 2):
        row = payload[y * row_bytes : (y + 1) * row_bytes]
        for x in range(0, w, 4):
            px = row[x * 3 : x * 3 + 3]
            colors.add(px)
            sampled += 1
            if px != bg:
                nonbg += 1
    return (w, h, len(colors), (nonbg / sampled) if sampled else 0.0)


def newest(paths):
    m = 0.0
    for p in paths:
        try:
            m = max(m, os.path.getmtime(p))
        except OSError:
            pass
    return m


def ensure_packs(launch_list_path, mode="lpx", spec_path=""):
    base_env = {
        **os.environ,
        "DEVKITPRO": DEVKITPRO,
        "NX2_DUMP_DIR": DUMP_DIR,
        "NX2_BOOT_DIR": BOOT,
        "NX2_MESO_DIR": MESO_DIR,
    }
    os.makedirs(BOOT, exist_ok=True)
    if not os.path.exists(f"{BOOT}/sysdata_pack.bin"):
        subprocess.run([sys.executable, str(SCRIPT_DIR / "pack_sysdata.py")], check=True,
                       env=base_env, stdout=subprocess.DEVNULL)
    subprocess.run(["make", "-C", str(REPO_ROOT / "hle" / "applet_host")], check=True,
                   env=base_env, stdout=subprocess.DEVNULL)
    env = {**base_env, "NX2_LAUNCH_LIST": launch_list_path, "NX2_LAUNCH_MODE": mode}
    if spec_path:
        env["NX2_APPLET_SPEC"] = spec_path
    subprocess.run([sys.executable, str(SCRIPT_DIR / "prepare_nso.py")], check=True,
                   env=env, stdout=subprocess.DEVNULL)
    # nx2_loader embeds hle/build/nx2_meta.h (autostart flags, launch list layout):
    # rebuild it whenever prepare_nso.py regenerated that header.
    subprocess.run(["make", "-C", str(REPO_ROOT / "hle" / "nx2_loader")], check=True,
                   env=base_env, stdout=subprocess.DEVNULL)
    kips = [str(REPO_ROOT / "hle" / k / f"{k}.kip") for k in
            ("sm_nx2", "fs_nx2", "pm_nx2", "nx2_loader")]
    kips += [f"{MESO_DIR}/{k}/out/qemu_virt_arm64_armv8a/debug/{k}.bin"
             for k in ("kernel", "kernel_ldr")]
    if newest(kips) > (os.path.getmtime(MESO) if os.path.exists(MESO) else 0):
        subprocess.run([sys.executable, str(SCRIPT_DIR / "pack_virt8.py")], check=True,
                       env=base_env, stdout=subprocess.DEVNULL)


def run_boot(tag, timeout_s, ppm_path, ser_path, gpu_log_path):
    env = {**os.environ, "NX2_GPU_HEADLESS": "1"}
    gpu = None
    sock = f"{BOOT}/nx2_gpu_harness.sock"
    try:
        for f in (ppm_path, ser_path, gpu_log_path, sock):
            if os.path.exists(f):
                os.remove(f)
        gpu = subprocess.Popen(
            [GPU_HOST, "--sock", sock, "--log", gpu_log_path, "--dump-ppm", ppm_path,
             "--spirv-cache", CACHE_DIR],
            env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            start_new_session=True)
        for _ in range(50):
            if os.path.exists(sock):
                break
            time.sleep(0.1)
        cmd = [
            "timeout", str(timeout_s), QEMU,
            "-machine", "virt,gic-version=2,virtualization=on",
            "-cpu", "max,pauth-impdef=on",
            "-accel", "tcg,thread=single,tb-size=128",
            "-smp", "8", "-m", "5376M", "-display", "none",
            "-kernel", MESO,
            "-device", f"loader,file={BOOT}/sysdata_pack.bin,addr=0x140000000,force-raw=on",
            "-device", f"loader,file={BOOT}/exefs_pack.bin,addr=0x160000000,force-raw=on",
            "-serial", f"file:{ser_path}",
        ]
        logf = open(f"{BOOT}/qemu_harness_{tag}.log", "w")
        subprocess.run(cmd, env={**env, "NX2_GPU_SOCK": sock}, stdout=logf, stderr=logf)
        logf.close()
    finally:
        if gpu:
            subprocess.run(["pkill", "-TERM", "-P", str(gpu.pid)])
            gpu.terminate()
            try:
                gpu.wait(timeout=5)
            except subprocess.TimeoutExpired:
                gpu.kill()


def analyze(tid, ser_path, ppm_path, gpu_log_path, default_mode=False):
    text = open(ser_path, errors="replace").read()
    lines = text.splitlines()
    tidhex = f"0x{tid:016x}"
    verdict, reasons = "FAIL", []

    ppm_info = inspect_ppm(ppm_path)
    if os.path.exists(ppm_path):
        try:
            from PIL import Image
            Image.open(ppm_path).save(ppm_path.replace(".ppm", ".png"))
        except Exception:
            pass
    gpu_text = open(gpu_log_path, errors="replace").read() if os.path.exists(gpu_log_path) else ""
    has_gpu_draws = bool(re.search(r"\[draw3d\]|Draw3D", gpu_text))
    visual_ok = bool(ppm_info and ppm_info[2] > 16 and ppm_info[3] > 0.005)
    ppm_desc = (f"uniq={ppm_info[2]} nonbg={ppm_info[3]:.3f}" if ppm_info else "no_ppm")

    fatal_re = r"fatal:spy|Fatal|fatal handler|panic|SVC panic|UNHANDLED SVC|svcBreak|break\(\)|DataAbort|InstructionAbort"
    if re.search(fatal_re, text):
        reasons.append("fatal/break/abort in log")

    if default_mode:
        if not visual_ok:
            reasons.append(f"no rendered UI ({ppm_desc}, draws={has_gpu_draws})")
        if not reasons:
            verdict = "PASS"
        return verdict, reasons, None, lines, ppm_desc

    m = re.search(r"dyn_create\((\S+) tid=%s\) -> rc=0x0 pid=(\d+)" % re.escape(tidhex), text)
    pid = int(m.group(2)) if m else None
    if not m:
        if f"dyn_create(tid={tidhex}) -> not found" in text:
            reasons.append("dyn_create_miss (no NSO/npdm for TID in exefs_pack)")
        else:
            reasons.append("dyn_create never reached")
    if pid is not None:
        if not re.search(r"dyn_start\(\S+ pid=%d[^)]*\)=0x0" % pid, text):
            reasons.append(f"dyn_start failed/absent pid={pid}")
        if not re.search(r"KProcess::Run\(\) pid=%d " % pid, text):
            reasons.append(f"process never ran pid={pid}")
    if not visual_ok:
        reasons.append(f"blank/non-rendered framebuffer ({ppm_desc}, draws={has_gpu_draws})")
    if not reasons:
        verdict = "PASS"
    return verdict, reasons, pid, lines, ppm_desc


def main():
    if len(sys.argv) < 2:
        print("usage: applet_harness.py <tid-hex> [timeout_s] [--spawn] | --default [timeout_s]")
        return 2
    os.makedirs(SHOTS, exist_ok=True)
    default_mode = sys.argv[1] == "--default"
    spawn_mode = "--spawn" in sys.argv
    if "--home" in sys.argv:
        os.environ["NX2_AUTOSTART_HOME"] = "1"
    timeout_s = int(sys.argv[2]) if len(sys.argv) > 2 and sys.argv[2].isdigit() else (60 if default_mode else 75)
    tid = 0
    if not default_mode:
        for a in sys.argv[1:]:
            try:
                if len(a) >= 8 and int(a, 16):
                    tid = int(a, 16)
                    break
            except ValueError:
                pass
    tag = "default" if default_mode else f"{tid:016x}"

    ll = f"{BOOT}/launch_list_{tag}.txt"
    spec_path = ""
    mode = "lpx"
    if default_mode:
        open(ll, "w").write("")
    elif spawn_mode:
        mode = "spawn"
        open(ll, "w").write(f"{tid:016x}\n")
    else:
        spec = APPLET_SPECS.get(tid, {"mode": "lpx"})
        mode = spec.get("mode", "lpx")
        if mode == "default":
            open(ll, "w").write("")
            mode = "lpx"
        elif mode == "am_lib":
            open(ll, "w").write("")
            spec_path = f"{BOOT}/applet_spec_{tag}.json"
            open(spec_path, "w").write(json.dumps(spec))
        else:
            open(ll, "w").write(f"{tid:016x}\n")
    ensure_packs(ll, mode, spec_path)

    ppm = f"{SHOTS}/frame_{tag}.ppm"
    ser = f"{SHOTS}/ser_{tag}.log"
    glog = f"{SHOTS}/gpu_{tag}.log"
    run_boot(tag, timeout_s, ppm, ser, glog)

    verdict, reasons, pid, lines, ppm_desc = analyze(tid, ser, ppm, glog, default_mode)
    if default_mode:
        joined = open(ser, errors="replace").read()
        ok_boot = ("FAST BOOT READY" in joined and "dyn_create(System" in joined)
        if not ok_boot:
            verdict = "FAIL"
            reasons.append(f"boot regression: missing boot markers ({len(lines)} lines)")
    name = NAMES.get(tid, "?")
    out = (f"VERDICT tid={tag} name={name} pid={pid} {verdict} "
           f"{'|'.join(reasons) if reasons else 'clean'} "
           f"{ppm_desc} lines={len(lines)} ppm={ppm}")
    open(f"{SHOTS}/verdict_{tag}.txt", "w").write(out + "\n")
    print(out)
    return 0 if verdict == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
