"""Palm's files for Android on one Pre 3, gathered on the owner's computer.

The published Android package holds empty files where these belong
(tools/rib81/vendor.list). They come from HP's webOS Doctor for the Pre 3
(webosdoctorp224mantawr.jar), which the owner downloads, and from the phone:
webOS computes the Wi-Fi calibration at every start from the phone's own
values. The installer writes them into the data area, and the kernel lays them
over the empty files at every start. Nothing gathered here may be published.
"""
import hashlib
import posixpath
import re
import secrets
import struct
import tarfile
import zipfile
from functools import reduce
from operator import xor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIST = ROOT / 'tools/rib81/vendor.list'
DOCTOR_SHA1 = 'e510e6958e9e270adc814d133e7eeee371b7f980'
KEYMAPS = 'usr/lib/libLunaKeymaps.so'
KEYMAPS_SHA256 = '56b820d2035303ecbfdd55c6c5c0fb347312350eeb0e3c4f7dab6499bae8435d'
GENERIC_BOARD = 'lib/firmware/ath6k/hw2.1.1/bdata.SD32.bin'
# Where webOS leaves the calibration it computed at its start.
WEBOS_BOARD = '/lib/firmware/ath6k/token_bdata.SD32.bin'


def entries():
    """[(path in /system, source)] from vendor.list."""
    rows = []
    for row in LIST.read_text().splitlines():
        if row.strip() and not row.startswith('#'):
            dest, source = row.split()
            rows.append((dest, source))
    return rows


def check_doctor(jar):
    with open(jar, 'rb') as f:
        if hashlib.file_digest(f, 'sha1').hexdigest() != DOCTOR_SHA1:
            raise ValueError(f'{jar} is not the webOS Doctor 2.2.4 for the Pre 3 '
                             '(webosdoctorp224mantawr.jar)')


def doctor_files(jar, wanted):
    """{path: bytes} for the wanted paths of the Doctor's webOS, links followed."""
    check_doctor(jar)
    files, links = {}, {}
    with zipfile.ZipFile(jar) as z, tarfile.open(fileobj=z.open('resources/webOS.tar'), mode='r|') as t:
        for m in t:
            if not m.name.endswith('.rootfs.tar.gz'):
                continue
            with tarfile.open(fileobj=t.extractfile(m), mode='r|gz') as fs:
                for f in fs:
                    name = posixpath.normpath(f.name.removeprefix('./'))
                    if f.issym():
                        links[name] = f.linkname
                    elif f.isfile() and posixpath.dirname(name) in {posixpath.dirname(w) for w in wanted} | {'lib', 'usr/lib'}:
                        files[name] = fs.extractfile(f).read()
    found = {}
    for want in wanted:
        name = want
        for _ in range(10):
            if name not in links:
                break
            target = links[name]
            name = posixpath.normpath(target.lstrip('/') if target.startswith('/')
                                      else posixpath.join(posixpath.dirname(name), target))
        if name not in files:
            raise ValueError(f'the Doctor has no {want}')
        found[want] = files[name]
    return found


def keys(keymaps, generic_kl, generic_kcm):
    """The German keyboard from Palm's keymap, on Android's generic layout."""
    if hashlib.sha256(keymaps).hexdigest() != KEYMAPS_SHA256:
        raise ValueError('unexpected keyboard data')
    kl, kcm, mapping = generic_kl, generic_kcm, {}
    for scan in [11, *range(16, 26), *range(30, 39), *range(44, 53)]:
        key, base, upper, alt, *_ = struct.unpack_from('<7I', keymaps, 0x9210 + scan * 28)
        assert key == scan
        name = {11: 'AT', 51: 'COMMA', 52: 'PERIOD'}.get(scan, chr(upper))
        kl, count = re.subn(rf'^key +{scan} +\w+.*$', f'key {scan} {name}', kl, flags=re.M)
        assert count == 1, scan
        shifted = chr(alt).upper()
        alt_upper = ord(shifted) if len(shifted) == 1 else alt

        def char(c):
            return "'\\u%04x'" % c
        block = (f'key {name} {{\n    label: {char(upper)}\n    base: {char(base)}\n'
                 f'    shift, capslock: {char(upper)}\n    alt: {char(alt)}\n'
                 f'    shift+alt: {char(alt_upper)}\n}}')
        kcm, count = re.subn(rf'^key {name} \{{[^}}]*\}}', lambda m: block, kcm, flags=re.M)
        assert count == 1, name
        mapping[name] = chr(alt)
    assert ''.join(mapping[c] for c in ['AT', *'ERTDFGXCV']) == '0123456789'
    assert ''.join(mapping[c] for c in 'AOUSNI') == 'äöüß?)'
    assert re.search(r'^key +100 +ALT_RIGHT', kl, re.M)
    # The power key switches the screen, opening the slider wakes it. Android 8
    # wakes on these keys anyway and refuses the whole file for the old flag.
    power, count = re.subn(r'^key +107 +\w+.*$', 'key 107 POWER', kl, flags=re.M)
    assert count == 1
    return {'usr/keylayout/gpio-keys.kl': power + '\nkey 247 BUTTON_16\n',
            'usr/keylayout/rib-keypad.kl': kl + '\nkey 246 SYM\n',
            'usr/keychars/rib-keypad.kcm': kcm}


def board(raw):
    """The calibration with a new private Wi-Fi address, so that the phone's own
    address never leaves it."""
    b = bytearray(raw)

    def checksum():
        return reduce(xor, struct.unpack_from('<512H', b))
    if len(b) != 1792 or checksum() != 0xffff:
        raise ValueError('not Wi-Fi calibration data')
    b[22:28] = b'\x02' + secrets.token_bytes(5)
    struct.pack_into('<H', b, 4, 0)
    struct.pack_into('<H', b, 4, checksum() ^ 0xffff)
    assert checksum() == 0xffff
    return bytes(b)


def gather(jar, dest, generic_kl, generic_kcm, phone_board=None):
    """Write every file of vendor.list below dest. Returns where the Wi-Fi
    calibration came from."""
    rows = entries()
    wanted = {s for _, s in rows if s not in ('board', 'keys')} | {KEYMAPS, GENERIC_BOARD}
    got = doctor_files(jar, wanted)
    made = keys(got[KEYMAPS], generic_kl, generic_kcm)
    source = 'this phone' if phone_board else "Palm's generic values"
    made_board = board(phone_board or got[GENERIC_BOARD])
    dest = Path(dest)
    for path, src in rows:
        data = made_board if src == 'board' else made[path].encode() if src == 'keys' else got[src]
        out = dest / path
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(data)
        out.chmod(0o755 if path.startswith('bin/') else 0o644)
    return source
