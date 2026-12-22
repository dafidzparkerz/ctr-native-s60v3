import sys,glob,os
from PIL import Image,ImageChops
a,b=sys.argv[1:3]
for f in sorted(glob.glob(a+'/t*.ppm')):
    g=os.path.join(b,os.path.basename(f))
    if not os.path.exists(g): continue
    x=Image.open(f); y=Image.open(g); d=ImageChops.difference(x,y).convert('L'); h=d.histogram(); n=x.size[0]*x.size[1]
    print(os.path.basename(f),'pixels off by >8: %.2f%%  >32: %.2f%%'%(100*sum(h[9:])/n,100*sum(h[33:])/n))
