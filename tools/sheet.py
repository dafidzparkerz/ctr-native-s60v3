import sys
from PIL import Image
fs=sys.argv[2:]; ims=[Image.open(f).convert('RGB') for f in fs]; n=min(4,len(ims)); w,h=ims[0].size; r=(len(ims)+n-1)//n
o=Image.new('RGB',(w*n,h*r))
for i,m in enumerate(ims): o.paste(m,((i%n)*w,(i//n)*h))
o.save(sys.argv[1])
