import sys,numpy as np
from PIL import Image
a,b=sys.argv[1:3]
for f in ['1x-0','1x-39','2x-39']:
    A=np.asarray(Image.open(f'{a}/{f}.png').convert('RGB')).astype(int);B=np.asarray(Image.open(f'{b}/{f}.png').convert('RGB')).astype(int)
    d=abs(A-B).max(2); print(f,A.shape,'max',d.max(),'mean',round(d.mean(),4),'>16:',(d>16).mean().round(5),'>48:',(d>48).sum())

