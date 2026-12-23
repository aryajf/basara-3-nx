#!/bin/bash
# dis.sh START END: disassembly main.dol antara dua alamat guest (hex, jalankan di WSL)
dol=~/nx/basara3-nx/disc/sys/main.dol
python3 - "$dol" "$1" "$2" > /tmp/dis.bin <<'P'
import struct,sys
d=open(sys.argv[1],'rb').read();a=int(sys.argv[2],16);b=int(sys.argv[3],16)
o=struct.unpack('>18I',d[0:72]);v=struct.unpack('>18I',d[72:144]);s=struct.unpack('>18I',d[144:216])
for i in range(18):
    if s[i] and v[i]<=a<v[i]+s[i]: sys.stdout.buffer.write(d[o[i]+a-v[i]:o[i]+b-v[i]])
P
powerpc-linux-gnu-objdump -D -b binary -m powerpc:750 -EB --adjust-vma=$1 /tmp/dis.bin | tail -n +8
