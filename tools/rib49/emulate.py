"""Start the 4.9 image in QEMU, with memory where the Pre 3 has it. Registers are
plain memory, but this script plays the modem (proc_comm says yes to everything)
and runs the counter of the timer. There are no interrupts, so the kernel stops
at its first sleep. Shows the kernel's messages and where the CPU is at the end.
Runs in a container with qemu-system-arm: emulate.py ZIMAGE VMLINUX [SECONDS]"""
import json,mmap,threading,struct,subprocess as sp,socket,sys,time,os
img,vm=sys.argv[1:3]; secs=float(sys.argv[3]) if len(sys.argv)>3 else 12
d='/tmp/emu'; os.makedirs(d,exist_ok=True)
def tag(t,b): b+=bytes(-len(b)%4); return struct.pack('<II',2+len(b)//4,t)+b
cmd=b'root=/dev/mmcblk0p14 rootwait ro fbcon=disable console=ttyS2,115200n8 klog=0x4ff00000 klog_len=0x100000 boardtype=mantaray-pvt\0'
atags=tag(0x54410001,struct.pack('<III',0,4096,0))+tag(0x54410002,struct.pack('<II',0x0FD00000,0))+tag(0x54410002,struct.pack('<II',0x0FF00000,0x40000000))+tag(0x54410009,cmd)+struct.pack('<II',0,0)
open(d+'/atags','wb').write(atags)
n=0x3f000
klog=struct.pack('<5I',0x6b6c6f67,1,0x100000,1,0)+struct.pack('<I',0x100)
klog=klog.ljust(0x100,b'\0')+struct.pack('<4I',0x6b627566,n,0,0)
open(d+'/klog','wb').write(klog)
# mov r0,#0; ldr r1,=3076; ldr r2,=0x200100; ldr pc,=0x208000
open(d+'/stub','wb').write(struct.pack('<7I',0xe3a00000,0xe59f1004,0xe59f2004,0xe59ff004,3076,0x200100,0x208000))
args=['qemu-system-arm','-M','none,memory-backend=ram','-object',f'memory-backend-file,id=ram,size=3400M,mem-path={d}/ram,share=on','-cpu','cortex-a8','-m','3400','-display','none','-serial','none','-qmp','unix:/tmp/emu/mon,server,nowait','-d','int,guest_errors','-D',d+'/qemu.log']
for f,a in ((img,0x208000),(d+'/atags',0x200100),(d+'/klog',0x4ff00000),(d+'/stub',0x1000)): args+=['-device',f'loader,file={f},addr={a:#x},force-raw=on']
args+=['-device','loader,addr=0x1000,cpu-num=0']
SMEM,DGT=0x0FF00000,0xC0100028
with open(d+'/ram','wb') as f: f.truncate(3400<<20)
f=open(d+'/ram','r+b'); ram=mmap.mmap(f.fileno(),3400<<20)
get=lambda a:struct.unpack_from('<I',ram,a)[0]
put=lambda a,v:struct.pack_into('<I',ram,a,v&0xffffffff)
calls=[]
def modem():
    begin=time.time()
    while True:
        put(SMEM+0x14,1)                        # PCOM_READY
        put(DGT,int((time.time()-begin)*6144000))
        c=get(SMEM)
        if c>2:
            calls.append((c,get(SMEM+8),get(SMEM+12)))
            if c==31: put(SMEM+8,0)             # PCOM_VREG_SET_LEVEL returns an error code
            put(SMEM+4,1); put(SMEM,1)   # PCOM_CMD_SUCCESS, _DONE
p=sp.Popen(args); threading.Thread(target=modem,daemon=True).start(); time.sleep(1)
if p.poll() is not None: sys.exit('qemu ended')
s=socket.socket(socket.AF_UNIX); s.connect('/tmp/emu/mon'); q=s.makefile('rw'); q.readline()
def ask(**c):
    q.write(json.dumps(c)+'\n'); q.flush()
    while True:
        r=json.loads(q.readline())
        if 'return' in r or 'error' in r: return r.get('return',r)
ask(execute='qmp_capabilities')
def mon(c): return ask(execute='human-monitor-command',arguments={'command-line':c})
def look():
    e=mon(f'pmemsave 0x4ff00000 0x100000 "{d}/dump"'); e and print(e); return open(d+'/dump','rb').read()
last=None; end=time.time()+secs
while time.time()<end:
    b=look(); r=mon('info registers').split('s00=')[0]; now=(b[0x100:0x110],r.count('abt32') or r.count('und32'))
    if now==last and now[1]: break
    last=now; time.sleep(.5)
mon('stop'); b=look(); r=mon('info registers').split('s00=')[0]; p.kill(); print(r)
m,l,h,t=struct.unpack_from('<4I',b,0x100)
print('== klog head',h,'hung',b[0xfffe0:0xfffec].hex()); print((b[0x110+t:0x110+h] if h>=t else b[0x110+t:0x110+l]+b[0x110:0x110+h]).decode(errors='replace'))
print('== exceptions'); L=open(d+'/qemu.log').read().splitlines(); print(len(L)); print('\n'.join(L[:24]))
print('== calls to the modem',len(calls),calls[-12:])
