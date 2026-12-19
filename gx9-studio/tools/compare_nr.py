"""Compare the first 4 JPEG requests after boot at NR -5,+5,-5,+5."""
import sys,re,pathlib
s=pathlib.Path(sys.argv[1]).read_text()
rows=re.findall(r'ISP64=([a-fA-F0-9]{8}) ((?:[0-9a-fA-F]{8} ){15}[0-9a-fA-F]{8})',s)
if len(rows)!=4 or len({seq for seq,_ in rows})!=4 or not all(int(seq,16) for seq,_ in rows):sys.exit("Need 4 distinct complete ISP samples.")
data=[bytes.fromhex(v) for _,v in rows]
a,b,c,d=data
candidates=[hex(i*32) for i in range(0,64,2) if a[i:i+2]==c[i:i+2]!=b[i:i+2]==d[i:i+2]]
print("Repeatable 64-byte blocks (correlation only)", candidates)
