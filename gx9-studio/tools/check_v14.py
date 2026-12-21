import re,struct,sys,pathlib
P=pathlib.Path
root=P(sys.argv[1])/'work/decoded_v15'
bins=[(0x3e80000,(root/'program.bin').read_bytes()),(0x47f0000,(root/'postboot1.bin').read_bytes())]
mac={k:int(v,16) for k,v in re.findall(r'#define\s+(GX9_\w+)\s+(0x[0-9a-fA-F]+)',P('sdk/gx9.h').read_text())}
n=0
for k,v in mac.items():
 if not re.search('SITE[0-9]*$',k) and k!='GX9_OSD_PLANE_FN':continue
 key=next((m for m in [k+'_ORIG',k.replace('SITE','ORIG'),k.replace('_FN','_ORIG')] if m!=k and m in mac),None)
 if not key:continue
 base,b=bins[v>=0x47f0000]
 actual=struct.unpack_from('<I',b,v-base)[0]
 assert actual==mac[key],(key,hex(v),hex(actual),hex(mac[key]))
 n+=1
print(n,'original site words match')
data=P('out/NOVAUI.BIN').read_bytes()
assert len(data)<=233472,f'NOVAUI.BIN too large: {len(data)}'
chars=set()
for sf in sorted(P('src').glob('*.[ch]')):
 raw=sf.read_text(errors='ignore');i=0;n=len(raw)
 while i<n:
  if raw[i:i+2]=='//':
   j=raw.find('\n',i);i=n if j<0 else j+1
  elif raw[i:i+2]=='/*':
   j=raw.find('*/',i+2);i=n if j<0 else j+2
  elif raw[i]=='"':
   i+=1
   while i<n and raw[i]!='"':
    if raw[i]=='\\' and i+1<n: i+=2
    else: chars.add(raw[i]);i+=1
   i+=1
  elif raw[i]=="'":
   i+=1
   while i<n and raw[i]!="'":
    i+=2 if (raw[i]=='\\' and i+1<n) else 1
   i+=1
  else: i+=1
for fi,off in enumerate(struct.unpack_from('<III',data,12)):
 n=struct.unpack_from('<H',data,off+4)[0]
 glyphs={chr(struct.unpack_from('<H',data,off+12+i*12)[0]) for i in range(n)}
 missing={c for c in chars if ord(c)>127}-glyphs
 print(f'F{fi}:',n,'glyphs, missing:',missing);assert not missing
