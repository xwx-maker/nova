import sys,pathlib,re
s=pathlib.Path(sys.argv[1]).read_text()
rows=re.findall(r'ISP2_114=([a-fA-F0-9]{8}) ((?:[0-9a-fA-F]{8} ){79}[0-9a-fA-F]{8})',s)
if len(rows)!=4 or len({seq for seq,_ in rows})!=4 or not all(int(seq,16) for seq,_ in rows):sys.exit("Need 4 distinct complete ISP samples.")
data=[bytes.fromhex(v) for _,v in rows]
print("Correlations only, 8-bit fingerprints:",[hex(0x114+2*i) for i,(a,b,c,d) in enumerate(zip(*data)) if a==c!=b==d])
