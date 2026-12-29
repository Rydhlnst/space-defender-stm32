import socket,time,re,sys
C=open(r'C:\Users\LENOVO\Downloads\SukiLiar-Schematic\esp01s-web\config.h',encoding='utf-8-sig').read()
def cfg(k): return re.search(r'#define\s+'+k+r'\s+"((?:\\.|[^"\\])*)"',C).group(1)
RAHASIA=[cfg('WIFI_NAMA'),cfg('WIFI_SANDI'),cfg('KUNCI_ESP')]
def tutup(b):
    t=b.decode('latin1')
    for r in RAHASIA:
        if r: t=t.replace(r,'***')
    return repr(re.sub(r'\d+\.\d+\.\d+\.\d+','<ip>',re.sub(r'([0-9a-f]{2}:){5}[0-9a-f]{2}','<mac>',t)))
t=socket.create_connection(('127.0.0.1',4444),3); t.settimeout(.15); t.sendall(b'mww 0x40004408 128\n'); time.sleep(.3)
s=socket.create_connection(('127.0.0.1',9090),3); s.settimeout(.05)
def kirim(b): s.sendall(b)
def baca(d,sampai=(b'\r\nOK\r\n',b'ERROR',b'FAIL')):
    b=b'';e=time.time()+d
    while time.time()<e:
        try: b+=s.recv(4096)
        except socket.timeout: pass
        if any(x in b for x in sampai): time.sleep(.1); break
    return b
def at(c,d=2):
    t0=time.time(); kirim(c.encode()+b'\r\n'); b=baca(d); print(f"{time.time()-t0:5.1f}s",tutup(b)[:600]) if "CWLAP" not in c else None; return b
esc=lambda x: x.replace('\\\\','\\').replace('\\"','"').replace('\\','\\\\').replace('"','\\"').replace(',','\\,')
