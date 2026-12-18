"""Send only the preselected Android data on a matching receiver request."""
import hashlib
import os
import select
import time

def request(payload):
    return b'PRE3_RECEIVE '+hashlib.sha256(payload).hexdigest().encode()+b'\n'

def transfer(port, payload):
    deadline=time.monotonic()+max(70,len(payload)/500000)
    sent=0
    # Pace by bytes rather than syscalls. Partial writes are common on macOS.
    tick=time.monotonic()
    window=0
    while sent<len(payload):
        if time.monotonic()>deadline: raise TimeoutError('Transfer timed out')
        if select.select([],[port],[],1)[1]:
            try:
                n=os.write(port,payload[sent:sent+4096])
                if not n: raise ConnectionError('Zero-length serial write')
                sent+=n
                window+=n
                if window>=4096:
                    pause=window/2048000-(time.monotonic()-tick)
                    if pause>0: time.sleep(pause)
                    tick=time.monotonic()
                    window=0
            except BlockingIOError: pass
    print('Payload sent',sent,flush=True)
