#!/usr/bin/env python3
"""
blackdroid - the lightweight Android build platform for Black Engine.

Replaces: Android Studio + SDK + full NDK + Gradle + AGP + aapt2 + apksigner + JDK.
Needs:    Python 3.9+ and `pip install cryptography`. Nothing else.

  blackdroid.py setup                 fetch only the NDK pieces we need (HTTP range requests)
  blackdroid.py build   [project]     compile + link libblack.so for arm64-v8a
  blackdroid.py package [project]     write manifest/resources, align, sign -> .apk
  blackdroid.py run     [project]     adb install + launch + logcat (needs adb on PATH)
  blackdroid.py all     [project]     setup + build + package
"""
import sys, os, struct, zlib, json, hashlib, subprocess, threading, time, stat, platform, argparse, shutil
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import urllib.request

ROOT = Path(__file__).resolve().parent.parent
HOME = Path(os.environ.get("BLACKDROID_HOME", ROOT / ".cache" / "blackdroid"))
NDK_REV = "r30"
CLANG_MAJOR = "21"
API = 28
TARGET_API = 37  # Android 17; the minimum stays at Android 9 (API 28) so existing phones keep working
ABI, TRIPLE = "arm64-v8a", "aarch64-linux-android"
HOST = {"Linux": ("linux", "linux-x86_64"), "Darwin": ("darwin", "darwin-x86_64"), "Windows": ("windows", "windows-x86_64")}[platform.system()]
EXE = ".exe" if platform.system() == "Windows" else ""
URL = f"https://dl.google.com/android/repository/android-ndk-{NDK_REV}-{HOST[0]}.zip"
TC = HOME / "ndk" / "toolchains/llvm/prebuilt" / HOST[1]

def log(*a): print("[blackdroid]", *a, flush=True)

# ------------------------------------------------------------------ setup: partial zip over HTTP
def http_range(a, b):
    for attempt in range(5):
        try:
            r = urllib.request.Request(URL, headers={"Range": f"bytes={a}-{b}"})
            with urllib.request.urlopen(r, timeout=60) as f:
                d = f.read()
            if len(d) == b - a + 1: return d
        except Exception as e:
            err = e
        time.sleep(1 + attempt)
    raise SystemExit(f"download failed: {err}")

def wanted(name):
    p = name.split("/", 1)[1] if "/" in name else name
    if p in ("source.properties", "NOTICE"): return True
    if p.startswith("sources/android/native_app_glue/"): return True
    if p.startswith((f"shader-tools/{HOST[1]}/glslc", f"shader-tools/{HOST[1]}/libc++", f"shader-tools/{HOST[1]}/libwinpthread")): return True
    t = f"toolchains/llvm/prebuilt/{HOST[1]}/"
    if not p.startswith(t): return False
    q = p[len(t):]
    if q.startswith("bin/"):
        return q[4:].removesuffix(".exe") in (f"clang-{CLANG_MAJOR}", "clang", "clang++", "ld.lld", "lld") or q.endswith(".dll")
    if q.startswith(f"lib/clang/{CLANG_MAJOR}/include/"): return True
    if q.startswith(f"lib/clang/{CLANG_MAJOR}/lib/linux/"):
        return q.endswith("libclang_rt.builtins-aarch64-android.a") or "/aarch64/libunwind.a" in q or "/aarch64/libatomic.a" in q
    if q.startswith("lib/") and q.count("/") <= (2 if "x86_64-unknown-linux-gnu" in q else 1) and (".so" in q or ".dylib" in q) and not any(x in q for x in ("lldb", "python", "libclang")): return True
    if q.startswith("sysroot/usr/include/"):
        return not any(x in q for x in ("arm-linux-androideabi", "i686-linux-android", "x86_64-linux-android", "riscv64-linux-android"))
    l = f"sysroot/usr/lib/{TRIPLE}/"
    if q.startswith(l):
        r = q[len(l):]
        return r.startswith(f"{API}/") or r in ("libc++_static.a", "libc++abi.a")
    return False

def setup():
    if (HOME / "ndk/.ready").exists(): log("toolchain ready:", HOME / "ndk"); return
    r = urllib.request.urlopen(urllib.request.Request(URL, method="HEAD")); size = int(r.headers["Content-Length"])
    tail = http_range(size - 65557 - 22, size - 1); e = tail.rfind(b"PK\5\6")
    n, cds, cdo = struct.unpack("<HII", tail[e + 10:e + 20])
    cd = http_range(cdo, cdo + cds - 1); ents, o = [], 0
    while cd[o:o + 4] == b"PK\1\2":
        meth, = struct.unpack("<H", cd[o + 10:o + 12]); cs, us, nl, xl, cl = struct.unpack("<IIHHH", cd[o + 20:o + 34])
        ext, off = struct.unpack("<II", cd[o + 38:o + 46]); name = cd[o + 46:o + 46 + nl].decode()
        ents.append((off, cs, us, meth, ext >> 16, name)); o += 46 + nl + xl + cl
    ents.sort(); pick = []
    for i, x in enumerate(ents):
        end = ents[i + 1][0] if i + 1 < len(ents) else cdo
        if not x[5].endswith("/") and wanted(x[5]): pick.append((x, end))
    # merge close neighbours into ranges (<=256 KiB gap, <=16 MiB each)
    runs = []
    for x, end in pick:
        if runs and x[0] - runs[-1][1] < 262144 and end - runs[-1][0] < 16 << 20: runs[-1][1] = end; runs[-1][2].append((x, end))
        else: runs.append([x[0], end, [(x, end)]])
    total = sum(b - a for a, b, _ in runs); done = [0]; links = []; lock = threading.Lock()
    log(f"NDK {NDK_REV} is {size/1e6:.0f} MB; fetching only {total/1e6:.0f} MB ({len(pick)} of {len(ents)} files)")
    def job(run):
        a, b, items = run; buf = http_range(a, b - 1)
        for (off, cs, us, meth, mode, name), _ in items:
            p = off - a; nl, xl = struct.unpack("<HH", buf[p + 26:p + 30]); s = p + 30 + nl + xl
            d = buf[s:s + cs]; d = zlib.decompress(d, -15) if meth == 8 else d
            out = HOME / "ndk" / name.split("/", 1)[1]; out.parent.mkdir(parents=True, exist_ok=True)
            if stat.S_ISLNK(mode):
                with lock: links.append((out, d.decode()))
                continue
            out.write_bytes(d)
            if mode & 0o111: out.chmod(0o755)
        with lock: done[0] += b - a; print(f"\r  {done[0]*100//total:3d}%", end="", flush=True)
    with ThreadPoolExecutor(4) as ex: list(ex.map(job, runs))
    print()
    for out, tgt in links:
        if out.exists() or out.is_symlink(): out.unlink()
        try: os.symlink(tgt, out)
        except OSError: shutil.copy(out.parent / tgt, out)
    (HOME / "ndk/.ready").write_text(NDK_REV)
    used = sum(f.stat().st_size for f in (HOME / "ndk").rglob("*") if f.is_file() and not f.is_symlink())
    log(f"toolchain ready, {used/1e6:.0f} MB on disk")

# ------------------------------------------------------------------ build
def run_cmd(cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    if r.returncode: sys.stderr.write(r.stdout + r.stderr); raise SystemExit("build failed: " + str(cmd[-1]))
    return r

def build(project, release=True):
    T = ROOT / "third_party"; out = HOME / "obj"; out.mkdir(parents=True, exist_ok=True)
    cc = [TC / f"bin/clang{EXE}", f"--target={TRIPLE}{API}", f"--sysroot={TC/'sysroot'}"]
    common = ["-fPIC", "-O2", "-ffunction-sections", "-fdata-sections", "-fvisibility=hidden", "-DNDEBUG", "-DANDROID",
              "-DVK_NO_PROTOTYPES", "-DVK_USE_PLATFORM_ANDROID_KHR", "-DBLACK_ANDROID=1", "-march=armv8-a", "-ffast-math", "-fno-finite-math-only", "-w"]
    cxx = ["-std=c++20", "-fno-exceptions", "-fno-rtti"]
    inc = [f"-I{ROOT/'src'}", f"-I{HOME/'ndk/sources/android/native_app_glue'}"] + [f"-isystem{T/d}" for d in
           ("vulkan-headers/include", "volk", "vma", "imgui", "imguizmo", "stb", "json", "jolt", "lua/src", "miniaudio", "meshopt", "box2d/include", "box2d/src", "recast/Recast/Include", "recast/Detour/Include", "recast/DetourCrowd/Include")]
    ex = ["-fexceptions"]
    units = []
    for d in ("core", "runtime", "platform/android"): units += [(f, cxx + ex, 0) for f in sorted((ROOT / "src" / d).glob("*.cpp"))]
    units += [(T / "imgui" / f, cxx, 0) for f in ("imgui.cpp", "imgui_draw.cpp", "imgui_tables.cpp", "imgui_widgets.cpp", "backends/imgui_impl_vulkan.cpp")]
    units += [(f, cxx, 0) for f in sorted((T / "jolt/Jolt").rglob("*.cpp"))]
    units += [(f, cxx, 0) for f in sorted((T / "box2d/src").rglob("*.cpp"))]
    units += [(f, cxx, 0) for f in sorted((T / "recast").rglob("Source/*.cpp"))]
    units += [(f, ["-std=c11"], 0) for f in sorted((T / "lua/src").glob("*.c")) if f.name not in ("lua.c", "luac.c")]
    units += [(T / "volk/volk.c", ["-std=c11"], 0), (HOME / "ndk/sources/android/native_app_glue/android_native_app_glue.c", ["-std=c11"], 0)]
    def compile_one(u):
        src, flags, _ = u
        cmd = cc + common + flags + inc + (["-DIMGUI_IMPL_VULKAN_USE_VOLK"] if "imgui" in str(src) or "src" in src.parts else [])
        key = hashlib.sha1((str(src) + repr([str(c) for c in cmd])).encode()).hexdigest()[:16]
        obj = out / f"{src.stem}-{key}.o"; dep = obj.with_suffix(".d")
        if obj.exists() and dep.exists():
            t = obj.stat().st_mtime; deps = dep.read_text().replace("\\\n", " ").split(": ", 1)[1].split()
            try:
                if all(os.stat(d).st_mtime <= t for d in deps): return obj, False
            except OSError: pass
        run_cmd(cmd + ["-MMD", "-MF", dep, "-c", "-o", obj, src]); return obj, True
    jobs = int(os.environ.get("JOBS", os.cpu_count() or 2)); t0 = time.time(); objs = []; n = 0
    with ThreadPoolExecutor(jobs) as pool:
        for i, (o, did) in enumerate(pool.map(compile_one, units)):
            objs.append(o); n += did
            if did: print(f"\r  [{i+1}/{len(units)}] {units[i][0].name:44.44s}", end="", flush=True)
    if n: print()
    lib = HOME / "libblack.so"; rsp = HOME / "link.rsp"; rsp.write_text("\n".join(f'"{Path(o).as_posix()}"' for o in objs))
    run_cmd([TC / f"bin/clang++{EXE}", f"--target={TRIPLE}{API}", f"--sysroot={TC/'sysroot'}", "-shared", "-fuse-ld=lld", "-static-libstdc++",
             "-Wl,--gc-sections,--icf=safe,--no-undefined,-z,max-page-size=16384,-soname,libblack.so", "-u", "ANativeActivity_onCreate",
             "-Wl,-s", "-o", lib, f"@{rsp}", "-landroid", "-llog", "-ldl", "-lm"])
    log(f"libblack.so {lib.stat().st_size/1e6:.1f} MB  ({n} files compiled in {time.time()-t0:.0f}s)")
    return lib

# ------------------------------------------------------------------ binary XML + resource table (replaces aapt2)
def string_pool(strs):
    off, data = [], b""
    for s in strs:
        off.append(len(data)); u = s.encode("utf-16-le"); data += struct.pack("<H", len(u) // 2) + u + b"\0\0"
    data += b"\0" * (-len(data) % 4); hs = 28 + 4 * len(strs)
    return struct.pack("<HHIIIIII", 1, 28, hs + len(data), len(strs), 0, 0, hs, 0) + b"".join(struct.pack("<I", o) for o in off) + data

ATTR = dict(theme=0x01010000, label=0x01010001, icon=0x01010002, name=0x01010003, hasCode=0x0101000c, debuggable=0x0101000f, exported=0x01010010,
    launchMode=0x0101001d, screenOrientation=0x0101001e, configChanges=0x0101001f, value=0x01010024, minSdkVersion=0x0101020c,
    versionCode=0x0101021b, versionName=0x0101021c, targetSdkVersion=0x01010270, required=0x0101028e, isGame=0x010103f4,
    resizeableActivity=0x010104f6, extractNativeLibs=0x010104ea, version=0x01010519, enableOnBackInvokedCallback=0x0101066c)
NS = "http://schemas.android.com/apk/res/android"
class Ref(int): pass
class Hex(int): pass

def axml(root):
    names, strs = set(), []
    def walk(e):
        names.update(k for k in e[1] if k in ATTR)
        for c in e[2]: walk(c)
    walk(root); keys = sorted(names, key=ATTR.get); strs = list(keys)
    def S(s):
        if s not in strs[len(keys):] : strs.append(s)
        return strs.index(s, len(keys))
    S("android"); S(NS); body = b""
    def node(t, payload): return struct.pack("<HHIII", t, 16, 16 + len(payload), 1, 0xffffffff) + payload
    def emit(e):
        nonlocal body
        tag, at, kids = e; al = b""
        for k, v in sorted(at.items(), key=lambda kv: ATTR.get(kv[0], 0)):
            ns, nm = (S(NS), keys.index(k)) if k in ATTR else (0xffffffff, S(k)); raw = 0xffffffff
            if isinstance(v, str): raw = S(v); ty, dv = 3, raw
            elif isinstance(v, bool): ty, dv = 0x12, 0xffffffff if v else 0
            elif isinstance(v, Ref): ty, dv = 1, int(v)
            elif isinstance(v, Hex): ty, dv = 0x11, int(v)
            else: ty, dv = 0x10, v
            al += struct.pack("<IIIHBBI", ns, nm, raw, 8, 0, ty, dv)
        body += node(0x102, struct.pack("<IIHHHHHH", 0xffffffff, S(tag), 20, 20, len(at), 0, 0, 0) + al)
        for c in kids: emit(c)
        body += node(0x103, struct.pack("<II", 0xffffffff, S(tag)))
    pre = (S("android"), S(NS)); emit(root)
    body = node(0x100, struct.pack("<II", *pre)) + body + node(0x101, struct.pack("<II", *pre))
    rm = struct.pack("<HHI", 0x180, 8, 8 + 4 * len(keys)) + b"".join(struct.pack("<I", ATTR[k]) for k in keys)
    d = string_pool(strs) + rm + body
    return struct.pack("<HHI", 3, 8, 8 + len(d)) + d

def arsc(pkg, icon):
    ts, ks = string_pool(["mipmap"]), string_pool(["ic_launcher"])
    spec = struct.pack("<HHIBBHII", 0x202, 16, 20, 1, 0, 0, 1, 0)
    cfg = struct.pack("<I", 64) + b"\0" * 10 + struct.pack("<H", 640) + b"\0" * 48      # xxxhdpi
    entry = struct.pack("<HHI", 8, 0, 0) + struct.pack("<HBBI", 8, 0, 3, 0)
    ty = struct.pack("<HHIBBHII", 0x201, 20 + len(cfg), 20 + len(cfg) + 4 + len(entry), 1, 0, 0, 1, 20 + len(cfg) + 4) + cfg + struct.pack("<I", 0) + entry
    inner = ts + ks + spec + ty
    p = struct.pack("<HHII", 0x200, 288, 288 + len(inner), 0x7f) + pkg.encode("utf-16-le").ljust(256, b"\0") + struct.pack("<IIIII", 288, 1, 288 + len(ts), 1, 0) + inner
    g = string_pool([icon]); return struct.pack("<HHII", 2, 12, 12 + len(g) + len(p), 1) + g + p

# ------------------------------------------------------------------ zip writer w/ alignment (replaces zipalign)
class Zip:
    def __init__(s): s.b = bytearray(); s.cd = b""; s.n = 0
    def add(s, name, data, compress=True, align=4):
        c = zlib.compressobj(9, 8, -15) if compress else None; z = c.compress(data) + c.flush() if c else data
        if c and len(z) > len(data) * 0.97: c, z = None, data
        nb = name.encode(); crc = zlib.crc32(data); pad = 0 if c else -(len(s.b) + 30 + len(nb)) % align
        h = struct.pack("<HHHHHIIIHH", 20, 0x800, 8 if c else 0, 0, 0x5821, crc, len(z), len(data), len(nb), pad); o = len(s.b)
        s.b += b"PK\3\4" + h + nb + b"\0" * pad + z
        s.cd += b"PK\1\2" + struct.pack("<H", 20) + h[:-2] + struct.pack("<HHHHII", 0, 0, 0, 0, 0, o) + nb; s.n += 1

# ------------------------------------------------------------------ APK Signature Scheme v2 (replaces apksigner + keytool)
def signing_key(path):
    from cryptography import x509
    from cryptography.x509.oid import NameOID
    from cryptography.hazmat.primitives.asymmetric import rsa
    from cryptography.hazmat.primitives import serialization as S, hashes
    import datetime
    if not path.exists():
        k = rsa.generate_private_key(65537, 2048); nm = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "Black Engine Debug")])
        t = datetime.datetime(2024, 1, 1); c = x509.CertificateBuilder().subject_name(nm).issuer_name(nm).public_key(k.public_key()).serial_number(1).not_valid_before(t).not_valid_after(t + datetime.timedelta(days=10950)).sign(k, hashes.SHA256())
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(k.private_bytes(S.Encoding.PEM, S.PrivateFormat.PKCS8, S.NoEncryption()) + c.public_bytes(S.Encoding.PEM)); path.chmod(0o600)
    d = path.read_bytes(); k = S.load_pem_private_key(d, None); c = x509.load_pem_x509_certificate(d[d.index(b"-----BEGIN CERT"):])
    return k, c.public_bytes(S.Encoding.DER), k.public_key().public_bytes(S.Encoding.DER, S.PublicFormat.SubjectPublicKeyInfo)

def sign_v2(z, keyfile):
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import padding
    key, cert, pub = signing_key(keyfile); lp = lambda b: struct.pack("<I", len(b)) + b
    z.b += b"\0" * (-len(z.b) % 4096); entries = bytes(z.b)
    eocd = lambda off: b"PK\5\6" + struct.pack("<HHHHIIH", 0, 0, z.n, z.n, len(z.cd), off, 0)
    digs = []
    for sec in (entries, z.cd, eocd(len(entries))):
        for i in range(0, len(sec), 1 << 20):
            c = sec[i:i + (1 << 20)]; digs.append(hashlib.sha256(b"\xa5" + struct.pack("<I", len(c)) + c).digest())
    top = hashlib.sha256(b"\x5a" + struct.pack("<I", len(digs)) + b"".join(digs)).digest(); ALG = 0x0103
    signed = lp(lp(struct.pack("<I", ALG) + lp(top))) + lp(lp(cert)) + lp(b"")
    sig = key.sign(signed, padding.PKCS1v15(), hashes.SHA256())
    signer = lp(signed) + lp(lp(struct.pack("<I", ALG) + lp(sig))) + lp(pub); val = lp(lp(signer))
    pairs = struct.pack("<QI", 4 + len(val), 0x7109871a) + val
    pad = -(8 + len(pairs) + 24 + 12) % 4096; pairs += struct.pack("<QI", 4 + pad, 0x42726577) + b"\0" * pad
    sz = len(pairs) + 24; block = struct.pack("<Q", sz) + pairs + struct.pack("<Q", sz) + b"APK Sig Block 42"
    return entries + block + z.cd + eocd(len(entries) + len(block))

def load_project(p):
    p = Path(p); f = p / "black.project.json" if p.is_dir() else p
    j = json.loads(f.read_text()); return f.parent, j

def package(project, lib=None):
    pdir, pj = load_project(project); a = pj.get("android", {}); pkg = a.get("package", "org.blackengine.game"); t0 = time.time()
    lib = lib or HOME / "libblack.so"
    man = ("manifest", {"versionCode": a.get("versionCode", 1), "versionName": a.get("versionName", "1.0"), "package": pkg}, [
        ("uses-sdk", {"minSdkVersion": API, "targetSdkVersion": TARGET_API}, []),
        ("uses-feature", {"name": "android.hardware.vulkan.version", "version": Hex(0x401000), "required": True}, []),
        ("uses-permission", {"name": "android.permission.VIBRATE"}, []),
        ("uses-permission", {"name": "android.permission.INTERNET"}, []),
        ("application", {"label": pj["name"], "icon": Ref(0x7f010000), "hasCode": False, "extractNativeLibs": False, "isGame": True, "enableOnBackInvokedCallback": True, "debuggable": bool(a.get("debuggable", False)), "theme": Ref(0x01030007)}, [
            ("activity", {"name": "android.app.NativeActivity", "label": pj["name"], "exported": True, "launchMode": 2, "screenOrientation": 6, "resizeableActivity": False,
                          "configChanges": Hex(0x00001ff4 | 0x40000000 & 0)}, [
                ("meta-data", {"name": "android.app.lib_name", "value": "black"}, []),
                ("intent-filter", {}, [("action", {"name": "android.intent.action.MAIN"}, []), ("category", {"name": "android.intent.category.LAUNCHER"}, [])]),
            ])])])
    z = Zip(); z.add("AndroidManifest.xml", axml(man)); icon = pdir / a.get("icon", "icon.png")
    z.add("res/ic_launcher.png", icon.read_bytes(), False); z.add("resources.arsc", arsc(pkg, "res/ic_launcher.png"), False)
    z.add(f"lib/{ABI}/libblack.so", Path(lib).read_bytes(), False, 16384)
    z.add("assets/black.project.json", (pdir / "black.project.json").read_bytes())
    for base, pre in ((ROOT / "content", "engine"), (pdir / "content", "content")):
        for f in sorted(base.rglob("*")):
            if f.is_file(): z.add(f"assets/{pre}/{f.relative_to(base).as_posix()}", f.read_bytes())
    apk = sign_v2(z, HOME / "debug.pem" if not a.get("keyfile") else pdir / a["keyfile"])
    out = pdir / "dist_android" / f"{pj['name'].replace(' ', '')}.apk"; out.parent.mkdir(exist_ok=True); out.write_bytes(apk)
    log(f"{out}  {len(apk)/1e6:.1f} MB, {z.n} files, packaged + signed in {time.time()-t0:.1f}s"); return out

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=["setup", "build", "package", "run", "all"]); ap.add_argument("project", nargs="?", default=str(ROOT / "projects/glasshouse"))
    a = ap.parse_args()
    if a.cmd in ("setup", "build", "all"): setup()
    if a.cmd in ("build", "all"): build(a.project)
    if a.cmd in ("package", "all"): package(a.project)
    if a.cmd == "run":
        pdir, pj = load_project(a.project); pkg = pj["android"]["package"]; apk = pdir / "dist_android" / f"{pj['name'].replace(' ', '')}.apk"
        subprocess.check_call(["adb", "install", "-r", str(apk)]); subprocess.check_call(["adb", "shell", "am", "start", "-n", f"{pkg}/android.app.NativeActivity"])
        subprocess.call(["adb", "logcat", "-s", "BlackEngine:V", "AndroidRuntime:E", "DEBUG:E"])
if __name__ == "__main__": main()
