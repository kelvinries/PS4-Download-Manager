#!/bin/sh
# The browser extension's zip, with everything inside one folder (01/01/2027: without it, "extract here" spread the files).
#   sh tools/build-ext.sh -> build/PS4DM-extensao.zip and build/PS4DM-extensao-X.Y.Z.zip, the same bytes
set -eu
cd "$(dirname "$0")/.."
python3 -I - <<'P'
import json, os, shutil, zipfile
v = json.load(open("extension/manifest.json", encoding="utf-8"))["version"]
os.makedirs("build", exist_ok=True)
with zipfile.ZipFile("build/PS4DM-extensao.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for n in sorted(os.listdir("extension")):
        i = zipfile.ZipInfo("PS4DM-extensao/" + n, (2027, 1, 1, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16
        z.writestr(i, open("extension/" + n, "rb").read())
    assert z.testzip() is None and all(n.startswith("PS4DM-extensao/") for n in z.namelist())
shutil.copyfile("build/PS4DM-extensao.zip", "build/PS4DM-extensao-%s.zip" % v)
print("PS4DM-extensao-%s.zip:" % v, os.path.getsize("build/PS4DM-extensao.zip"), "bytes, in the folder PS4DM-extensao")
P
