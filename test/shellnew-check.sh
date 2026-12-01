#!/bin/sh
# File Explorer's New menu types that come with Stained Glass (shellfix3, ledger i1310): the
# desktop's and File Explorer's New menu offered only Folder and Text Document. As Windows':
# Bitmap image (Paint), Rich Text Document (WordPad), Compressed (zipped) Folder -- ShellNew keys
# in our registry defaults, which wine-sg's New menu (wine/sgshellnew.h) lists by the ProgID's name
# and makes from Data or NullFile. Checks the .reg files say so, byte for byte.
#   sh test/shellnew-check.sh
# Mutant: SG_SHELLNEW_DEFAULTS=<a copy without one of the keys> must FAIL.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
D="${SG_SHELLNEW_DEFAULTS:-$HERE/defaults}"
command -v python3 >/dev/null || { echo "SKIP: no python3"; exit 77; }
python3 - "$D" <<'PY'
import sys, os, re
d = sys.argv[1]
keys = {}
for name in sorted(os.listdir(d)):
    if not name.endswith('.reg'):
        continue
    text = open(os.path.join(d, name), encoding='latin-1').read().replace('\\\n', '')
    cur = None
    for line in text.splitlines():
        line = line.strip()
        m = re.match(r'^\[(.*)\]$', line)
        if m:
            cur = m.group(1).lower(); keys.setdefault(cur, {}); continue
        if cur is None or not line or line.startswith(';'):
            continue
        m = re.match(r'^(@|"[^"]*")=(.*)$', line)
        if m:
            keys[cur][m.group(1).strip('"').lower()] = m.group(2)
rc = 0
def check(ok, what):
    global rc
    print(("PASS  " if ok else "FAIL  ") + what)
    if not ok: rc = 1
C = 'hkey_local_machine\\software\\classes\\'
rtf = keys.get(C + '.rtf\\shellnew', {})
check(rtf.get('data') == '"{\\\\rtf1}"', 'Rich Text Document: .rtf\\ShellNew Data "{\\rtf1}" (rtffile is "Rich Text Document")')
bmp = keys.get(C + '.bmp\\paint.picture\\shellnew', {})
check('nullfile' in bmp and keys.get(C + 'paint.picture', {}).get('@') == '"Bitmap image"',
      'Bitmap image: .bmp\\Paint.Picture\\ShellNew NullFile, Paint.Picture named "Bitmap image"')
z = keys.get(C + '.zip\\compressedfolder\\shellnew', {}).get('data', '')
zb = bytes(int(x, 16) for x in z[4:].split(',')) if z.startswith('hex:') else b''
check(zb == b'PK\x05\x06' + bytes(18), 'Compressed (zipped) Folder: .zip\\CompressedFolder\\ShellNew Data = an empty archive (22 bytes)')
check(keys.get(C + 'compressedfolder', {}).get('@') == '"Compressed (zipped) Folder"', '...named "Compressed (zipped) Folder"')
print("RESULT: PASS" if rc == 0 else "RESULT: FAIL")
sys.exit(rc)
PY
