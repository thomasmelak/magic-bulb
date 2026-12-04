import struct
def decode(path):
    d=open(path,'rb').read()
    off=struct.unpack('<I',d[10:14])[0]; w,h=struct.unpack('<ii',d[18:26])
    img=[[0]*w for _ in range(h)]; x=y=0; i=off
    while i<len(d):
        a,b=d[i],d[i+1]; i+=2
        if a>0:
            for _ in range(a): img[y][x]=b; x+=1
        elif b==0: x=0; y+=1
        elif b==1: break
        elif b==2: x+=d[i]; y+=d[i+1]; i+=2
        else:
            for k in range(b): img[y][x]=d[i+k]; x+=1
            i+=b+(b&1)
    return w,h,img,d[54:off]
