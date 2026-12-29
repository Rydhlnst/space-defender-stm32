# Keluar dari mode terus dan hapus sambungan otomatis di ESP, supaya bisa diatur ulang.
from at import *
time.sleep(1.2); kirim(b'+++'); time.sleep(1.5); baca(.3,())
at('AT'); at('AT+SAVETRANSLINK=0')
