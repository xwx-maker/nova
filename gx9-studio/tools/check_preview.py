from PIL import Image, ImageChops
from pathlib import Path
def load(name):return Image.open('out/'+name+'.ppm')
imgs=[load('meter_%02d'%k) for k in range(13)]
assert len({im.crop((816,56,864,178)).tobytes() for im in imgs})==13
assert len({im.crop((816,178,864,215)).tobytes() for im in imgs})==13
for im in imgs[1:]:
    box=ImageChops.difference(imgs[0],im).getbbox()
    assert box[0]>=816 and box[1]>44 and box[3]<=215,box
print('PASS M scale -2..+2 in 13 distinct positions with separate values; no changes outside EV')
for tag in ['before','v14_hud_normal','v14_hud_M','v14_hud_fn_open']:
    load(tag).save('out/'+tag+'.png')
