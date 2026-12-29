# Tunggu laptop masuk Wi-Fi yang sama dengan ESP, simpan sambungan otomatis di ESP, lalu uji satu skor.
import subprocess
from at import *
def ssid():
    o=subprocess.run('netsh wlan show interfaces',capture_output=True,text=True,errors='ignore').stdout
    m=re.search(r'^\s*SSID\s*: (.*)$',o,re.M); return m.group(1).strip() if m else ''
akhir=time.time()+1500
while ssid()!=RAHASIA[0]:
    if time.time()>akhir: print('BELUM PINDAH WI-FI'); sys.exit(1)
    time.sleep(2)
print('Laptop sudah di Wi-Fi yang sama',flush=True); time.sleep(6); baca(.3,())
at('AT'); at('AT+CWMODE_DEF=1')
b=at(f'AT+CWJAP_DEF="{esc(RAHASIA[0])}","{esc(RAHASIA[1])}"',25)
if b'OK' not in b: print('ESP GAGAL WI-FI'); sys.exit(1)
ips=re.findall(r'IPv4 Address[ .]*: ([\d.]+)',subprocess.run('ipconfig',capture_output=True,text=True).stdout); tuju=None
for x in ips:
    if x.startswith('169.254'): continue
    b=at(f'AT+CIPSTART="TCP","{x}",5050',8); at('AT+CIPCLOSE')
    if b'CONNECT' in b: tuju=x; break
if not tuju: print('ESP TIDAK BISA MENCAPAI LAPTOP'); sys.exit(1)
b=at(f'AT+SAVETRANSLINK=1,"{tuju}",5050,"TCP"')
if b'OK' not in b: print('GAGAL SIMPAN'); sys.exit(1)
at('AT+RST',1); print('ESP menyala ulang, menunggu tersambung sendiri',flush=True); time.sleep(15); baca(.5,())
kirim(b'{"score":2,"kills":0,"time":1}\n'); time.sleep(6)
print('Lihat jendela penerus.mjs: harus ada "Masuk website" dengan score 2')
