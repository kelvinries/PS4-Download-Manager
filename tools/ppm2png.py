import sys,zlib,struct
b=open(sys.argv[1],"rb").read(); p=b.split(b"\n",1); w,h=map(int,p[0].split()[1:3]); d=p[1]
r=b"".join(b"\0"+d[y*w*3:(y+1)*w*3] for y in range(h)); c=lambda t,x:struct.pack(">I",len(x))+t+x+struct.pack(">I",zlib.crc32(t+x))
open(sys.argv[2],"wb").write(b"\x89PNG\r\n\x1a\n"+c(b"IHDR",struct.pack(">IIBBBBB",w,h,8,2,0,0,0))+c(b"IDAT",zlib.compress(r,6))+c(b"IEND",b""))
