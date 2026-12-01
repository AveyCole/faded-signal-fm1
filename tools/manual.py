# SPDX-License-Identifier: GPL-3.0-only
# The manual: docs/manual.src.html with its screens drawn by the firmware itself (tests/manual_shots.c), inlined
# as PNGs into docs/manual.html, then printed to docs/faded-signal-manual.pdf with Edge or Chrome (headless).
#   python tools/manual.py            (from the repo's root; needs python -m ziglang and Pillow)
# In the source, <img src="shot:NAME"> is the screen NAME (the renderer's), "file:PATH" a file in the repo.
import base64, io, os, re, shutil, subprocess, sys, tempfile
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
tmp = tempfile.mkdtemp(prefix="fs_manual_")
exe = os.path.join(tmp, "shots.exe" if os.name == "nt" else "shots")
subprocess.run([sys.executable, "-m", "ziglang", "cc", "-O2", "-Wno-unused-function", "-DDINGHY_HOST", '-DAPP_VER="manual"',
                "-Ifirmware/hal", "-Ifirmware/src", "-Ifirmware/gen", "tests/manual_shots.c", "-o", exe], check=True)
subprocess.run([exe, tmp], check=True)

def png64(img):
    b = io.BytesIO(); img.save(b, "PNG", optimize=True)
    return "data:image/png;base64," + base64.b64encode(b.getvalue()).decode()

def sub(m):
    kind, name = m.group(1), m.group(2)
    if kind == "shot":
        return 'src="' + png64(Image.open(os.path.join(tmp, name + ".ppm")).convert("RGB")) + '"'
    return 'src="' + png64(Image.open(name)) + '"'

src = open("docs/manual.src.html", encoding="utf8").read()
html = re.sub(r'src="(shot|file):([^"]+)"', sub, src)
open("docs/manual.html", "w", encoding="utf8", newline="\n").write(html)
print("docs/manual.html: %d KB" % (len(html) // 1024))

browser = next((p for p in [r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
                            r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
                            r"C:\Program Files\Google\Chrome\Application\chrome.exe",
                            shutil.which("chromium") or "", shutil.which("google-chrome") or ""] if p and os.path.exists(p)), None)
if not browser:
    print("no Edge / Chrome found: the PDF is not rebuilt"); sys.exit(0)
pdf = os.path.abspath("docs/faded-signal-manual.pdf")
url = "file:///" + os.path.abspath("docs/manual.html").replace("\\", "/")
subprocess.run([browser, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", "--virtual-time-budget=8000",
                "--print-to-pdf=" + pdf, url], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
print("docs/faded-signal-manual.pdf: %d KB" % (os.path.getsize(pdf) // 1024))
