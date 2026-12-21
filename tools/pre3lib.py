"""Shared parts of the Pre 3 scripts on the computer: finding the phone,
bringing it into bootie, starting the setup image and talking to it.

Sectors are 512 bytes everywhere."""
import hashlib, os, re, select, struct, subprocess as sp, sys, time, tty
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NOVACOM = ROOT / 'sources/sdk/novacom/build-novacom/novacom'
SETUP_IMAGE = ROOT / 'out/pre3/k49/Pre3-49-setup.uImage'
MiB = 2048  # sectors


def say(*a):
    print(*a, flush=True)


def usb():
    """What tools/usb sees: one line such as '0830:8051 Pre 3 bootie'."""
    return sp.check_output([ROOT / 'tools/usb'], text=True, timeout=5).strip()


def novacom_list():
    return sp.check_output([NOVACOM, '-l'], text=True, timeout=5).splitlines()


def in_bootie():
    lines = novacom_list()
    return len(lines) == 1 and 'mantaray-bootie' in lines[0] and usb() == '0830:8051 Pre 3 bootie'


def ports():
    return set(Path('/dev').glob('cu.usbmodem*'))


class Line:
    """A line to the phone: fd_in and fd_out may be the same serial port."""

    def __init__(self, fd_in, fd_out=None):
        self.fin, self.fout = fd_in, fd_in if fd_out is None else fd_out
        self.buf = bytearray()

    def put(self, data, seconds=120):
        end = time.monotonic() + seconds
        data = memoryview(data)
        while data:
            if time.monotonic() > end:
                raise TimeoutError('sending')
            if select.select([], [self.fout], [], 1)[1]:
                try:
                    data = data[os.write(self.fout, data[:16384]):]
                except BlockingIOError:
                    pass

    def line(self, seconds):
        """The next line, without the newline; None after `seconds`."""
        end = time.monotonic() + seconds
        while True:
            cut = self.buf.find(b'\n')
            if cut >= 0:
                row = bytes(self.buf[:cut]).rstrip(b'\r')
                del self.buf[:cut + 1]
                return row.decode('ascii', 'replace')
            left = end - time.monotonic()
            if left <= 0:
                return None
            if select.select([self.fin], [], [], min(left, 1))[0]:
                try:
                    got = os.read(self.fin, 65536)
                except BlockingIOError:
                    continue
                if not got:
                    raise OSError('the line closed')
                self.buf += got

    def take(self, n, seconds):
        """Exactly n raw bytes."""
        end = time.monotonic() + seconds
        while len(self.buf) < n:
            left = end - time.monotonic()
            if left <= 0:
                raise TimeoutError('reading data')
            if select.select([self.fin], [], [], min(left, 1))[0]:
                try:
                    got = os.read(self.fin, 1 << 20)
                except BlockingIOError:
                    continue
                if not got:
                    raise OSError('the line closed')
                self.buf += got
        data = bytes(self.buf[:n])
        del self.buf[:n]
        return data

    def expect(self, prefix, seconds):
        """The next line that starts with prefix; other SETUP_ lines are errors."""
        end = time.monotonic() + seconds
        while True:
            row = self.line(max(0, end - time.monotonic()))
            if row is None:
                raise TimeoutError('no answer ' + prefix)
            if row.startswith(prefix):
                return row
            if row.startswith('SETUP_'):
                raise RuntimeError('unexpected answer: ' + row)


class Setup(Line):
    """The setup image (tools/rib49/setup.c)."""

    def ask(self, text):
        self.put(text.encode() + b'\n')

    def who(self):
        self.ask('who')
        row = self.expect('SETUP_WHO', 20)
        v = dict(x.split('=') for x in row.split()[1:])
        p14, p15 = (tuple(map(int, v[k].split('+'))) for k in ('p14', 'p15'))
        return int(v['sectors']), p14, p15

    def hashes(self, at, count, step=MiB, seconds=3600):
        """SHA-256 of every `step` sectors, as {sector: hex}."""
        self.ask(f'hash {at} {count} {step}')
        out = {}
        end = time.monotonic() + seconds
        while True:
            row = self.line(max(0, end - time.monotonic()))
            if row is None:
                raise TimeoutError('hash')
            if row.startswith('SETUP_DONE'):
                return out
            if row.startswith('SETUP_HASH'):
                _, a, h = row.split()
                out[int(a)] = h

    def area(self, start, end):
        self.ask(f'area {start} {end}')
        if self.expect('SETUP_AREA', 20) != 'SETUP_AREA ok=1':
            raise RuntimeError('the kernel did not take the area')

    def write(self, at, data, tries=3):
        assert len(data) % 512 == 0
        sha = hashlib.sha256(data).hexdigest()
        for attempt in range(tries):
            self.ask(f'write {at} {len(data) // 512} {sha}')
            self.expect('SETUP_SEND', 20)
            self.put(data)
            row = self.expect('SETUP_WRITE', 120)
            if row.endswith('ok=1'):
                return
            say('  repeat', row)
            # The phone drops what still comes for two seconds.
            time.sleep(3)
            self.buf.clear()
            if 'refused' in row or 'size' in row:
                break
        raise RuntimeError(f'cannot write at sector {at}: {row}')

    def sink(self, data):
        """Sends data that the phone only checks; seconds it took."""
        t = time.monotonic()
        self.ask(f'sink {len(data) // 512} {hashlib.sha256(data).hexdigest()}')
        self.expect('SETUP_SEND', 20)
        self.put(data)
        if not self.expect('SETUP_WRITE', 120).endswith('ok=1'):
            raise RuntimeError('data got lost on the line')
        return time.monotonic() - t

    def zero(self, at, count):
        """Zeros where the phone has something else; sectors written."""
        self.ask(f'zero {at} {count}')
        row = self.expect('SETUP_ZERO', 3600)
        if ' ok=1 ' not in row:
            raise RuntimeError(row)
        return int(row.split('written=')[1].split()[0])

    def read(self, at, count):
        data = bytearray()
        for a in range(at, at + count, 8192):
            n = min(8192, at + count - a)
            self.ask(f'read {a} {n}')
            size = int(self.expect('SETUP_DATA', 30).split()[2])
            if size != n * 512:
                raise RuntimeError(f'cannot read sector {a}')
            data += self.take(size, 120)
        return bytes(data)

    def log(self):
        """Kernel messages, those of earlier starts first. They hold the
        phone's identity (nduid): keep them to yourself."""
        self.ask('log')
        size = int(self.expect('SETUP_DATA', 30).split()[2])
        return self.take(size, 120)

    def bye(self, how):
        self.ask(how)
        self.expect('SETUP_BYE', 20)


def sha_parts(f, at, count, step=MiB):
    """The same hashes as Setup.hashes, from a file holding a whole storage."""
    out = {}
    for a in range(at, at + count, step):
        n = min(step, at + count - a)
        f.seek(a * 512)
        out[a] = hashlib.sha256(f.read(n * 512)).hexdigest()
    return out


def lvm_volume(f, p15_start, name):
    """(first sector, sectors) of a logical volume, from the current LVM
    metadata in a storage file; it must be in one piece."""
    f.seek(p15_start * 512)
    head = f.read(8192)
    if head[512:520] != b'LABELONE':
        raise ValueError('no LVM label')
    mda = head[4096:4608]
    if mda[4:20] != b' LVM2 x[5A%r0N*>':
        raise ValueError('no LVM metadata header')
    start, size = struct.unpack_from('<QQ', mda, 24)
    offset, length = struct.unpack_from('<QQ', mda, 40)
    f.seek(p15_start * 512 + start + offset)
    text = f.read(length).rstrip(b'\0').decode('ascii')
    extent = int(re.search(r'\nextent_size = (\d+)', text).group(1))
    pe_start = int(re.search(r'\npe_start = (\d+)', text).group(1))
    lv = re.search(r'\n' + name + r' \{\n(.*?)\n\}\n\}', text, re.S)
    if not lv:
        raise ValueError('no volume ' + name)
    body = lv.group(1)
    if 'segment_count = 1\n' not in body or 'stripe_count = 1' not in body:
        raise ValueError(name + ' is not in one piece')
    count = int(re.search(r'extent_count = (\d+)', body).group(1))
    first = int(re.search(r'"pv0", (\d+)', body).group(1))
    return p15_start + pe_start + first * extent, count * extent


def to_bootie(wait=120):
    """Bring the phone into bootie from webOS or from the installed Android."""
    if in_bootie():
        return
    state = usb()
    if state.startswith('0830:8052'):
        say('webOS runs: restarting into bootie')
        sp.run([ROOT / 'tools/pre3-recover', '--once'], check=True)
    elif '0525:a4a7' in state and len(ports()) == 1:
        say('Android runs: restarting into bootie')
        fd = os.open(min(ports()), os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        tty.setraw(fd)
        line = Line(fd)
        for _ in range(10):
            line.put(b'\nhello\n')
            row = line.line(5)
            while row is not None and not row.startswith('RIB34_HELLO'):
                row = line.line(5)
            if row:
                line.put(b'recover\n')
                row = line.line(20)
                while row is not None and not row.startswith('RIB34_RECOVER'):
                    row = line.line(20)
                break
        else:
            # It may be the setup image, still waiting for commands.
            try:
                s = Setup(fd)
                s.who()
            except Exception:
                raise RuntimeError('Android does not answer over USB') from None
            say('the setup image runs: back to bootie')
            s.bye('bootie')
            row = 'setup'
        os.close(fd)
        if row is None:
            raise RuntimeError('Android did not take the request to restart into bootie')
    else:
        raise RuntimeError('Cannot see the phone. Connect it over USB and start it, or start bootie by hand '
                           '(hold volume up while switching it on).')
    end = time.monotonic() + wait
    while time.monotonic() < end:
        try:
            if in_bootie():
                return
        except sp.SubprocessError:
            pass
        time.sleep(1)
    raise TimeoutError('the phone did not come up in bootie')


def start_setup(image=SETUP_IMAGE):
    """Start the setup image from bootie and return a Setup on its USB line."""
    img = Path(image).read_bytes()
    magic, = struct.unpack_from('>I', img)
    if magic != 0x27051956 or len(img) > 4100000:
        raise ValueError('not a setup image bootie can start')
    before = ports()
    sp.run([NOVACOM, 'boot', 'mem://'], input=img, timeout=60, check=True)
    end = time.monotonic() + 90
    while time.monotonic() < end:
        new = ports() - before
        if len(new) == 1:
            time.sleep(1)
            fd = os.open(new.pop(), os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
            tty.setraw(fd)
            setup = Setup(fd)
            # What the phone said before the port was open is lost: ask.
            for _ in range(15):
                setup.ask('who')
                row = setup.line(2)
                while row is not None and not row.startswith('SETUP_WHO'):
                    row = setup.line(2)
                if row:
                    return setup
            raise TimeoutError('the setup image does not answer')
        time.sleep(.5)
    raise TimeoutError('the setup image did not answer over USB')


class Backup:
    """A backup made by tools/pre3-backup, and what it says about the phone."""

    def __init__(self, folder, check_sum=True):
        self.folder = Path(folder)
        path = self.folder / 'mmcblk0.img'
        device = (self.folder / 'device.txt').read_text().splitlines()
        self.sectors = int(device[3])
        self.parts = {w[0]: (int(w[1]), int(w[2])) for w in (l.split() for l in device)
                      if len(w) == 3 and w[0].startswith('mmcblk0p') and w[1].isdigit()}
        if path.stat().st_size != self.sectors * 512:
            raise ValueError('mmcblk0.img does not have the size of the storage in device.txt')
        if check_sum:
            say('checking the backup')
            want = [l.split()[0] for l in (self.folder / 'SHA256SUMS').read_text().splitlines()
                    if l.endswith(' mmcblk0.img')]
            with path.open('rb') as f:
                if [hashlib.file_digest(f, 'sha256').hexdigest()] != want:
                    raise ValueError('mmcblk0.img does not match SHA256SUMS')
        self.img = path.open('rb')
        self.boot = self.parts['mmcblk0p14']
        self.p15 = self.parts['mmcblk0p15'][0]
        self.media = lvm_volume(self.img, self.p15, 'media')
        self.same = {'partition table': (0, 1), 'bootie': self.parts['mmcblk0p12'],
                     'LVM metadata': (self.p15, 2048)}

    def identity(self, s):
        """Refuses a phone that is not the one of this backup."""
        n, p14, p15 = s.who()
        if (n, p14, p15[0]) != (self.sectors, self.boot, self.p15):
            raise RuntimeError(f'the phone does not have the layout of the backup: {n} {p14} {p15}')
        for name, (at, count) in self.same.items():
            if s.hashes(at, count, count) != sha_parts(self.img, at, count, count):
                raise RuntimeError(f'{name} differs from the backup: is it a backup of this phone?')
        say('the phone matches the backup')


def connect(test_disk=None, image=SETUP_IMAGE):
    """(Setup, child): the setup image on the phone, or with test_disk the
    same program in Docker against a file (child is then its process)."""
    if test_disk:
        host = ROOT / 'out/pre3/setup-host'
        child = sp.Popen(['docker', 'run', '--rm', '-i', '--network', 'none',
                          '-v', f'{host}:/setup:ro', '-v', f'{Path(test_disk).resolve()}:/disk',
                          'webos-android:pre3', '/setup', '/disk'], stdin=sp.PIPE, stdout=sp.PIPE)
        os.set_blocking(child.stdout.fileno(), False)
        s = Setup(child.stdout.fileno(), child.stdin.fileno())
        s.expect('SETUP_READY', 60)
        return s, child
    to_bootie()
    say('starting the setup image')
    return start_setup(image), None


def finish(s, child, ok):
    """End the session: a good one restarts the phone, a bad one goes to bootie."""
    if child:
        child.stdin.close()
        child.wait(timeout=30)
        return
    try:
        s.bye('restart' if ok else 'bootie')
    except Exception:
        pass
