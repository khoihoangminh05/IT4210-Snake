# Convert the simulator PPM screens to PNG + contact sheets:  python3 tools/ppm_to_png.py <dir>
import sys, glob, os
from PIL import Image
d=sys.argv[1]; files=sorted(glob.glob(os.path.join(d,"*.ppm")))
for f in files:
    Image.open(f).save(f[:-4]+".png")
cols=5; scale=1
ims=[Image.open(f) for f in files]
rows=(len(ims)+cols-1)//cols
W,H=240,320; pad=6
for part in range(0, len(ims), 10):
    chunk=ims[part:part+10]
    r=(len(chunk)+cols-1)//cols
    sheet=Image.new("RGB",(cols*(W+pad)+pad, r*(H+pad)+pad),(60,60,60))
    for i,im in enumerate(chunk):
        sheet.paste(im,(pad+(i%cols)*(W+pad), pad+(i//cols)*(H+pad)))
    sheet.save(os.path.join(d,"sheet_%d.png"%(part//10)))
print(len(ims))
