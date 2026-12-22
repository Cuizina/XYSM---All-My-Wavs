#!/usr/bin/env python3
"""Makes tools/window-2x.png, logo-2x.png and title-2x.png: parts of the design at twice the
size, sharpened with Real-ESRGAN (realesr-general-x4v3, BSD-3-Clause,
https://github.com/xinntao/Real-ESRGAN/releases/tag/v0.2.5.0).

    enlarge.py realesr-general-x4v3.pth design.png window-2x.png 388 240 1292 814
    enlarge.py realesr-general-x4v3.pth design.png logo-2x.png 1436 846 1604 892
    enlarge.py realesr-general-x4v3.pth design.png title-2x.png 452 34 1212 240

Needs numpy, opencv, onnx, onnxruntime.
"""
import pickle,zipfile,sys,numpy as np,onnx,onnxruntime as ort,cv2
from onnx import helper as h,numpy_helper as nh,TensorProto as T
z=zipfile.ZipFile(sys.argv[1]);D={'FloatStorage':np.float32}
class U(pickle.Unpickler):          # only tensors and dicts, nothing else can load
    def find_class(s,m,n):
        if n=='_rebuild_tensor_v2': return lambda st,off,size,stride,*a: np.lib.stride_tricks.as_strided(st[off:],size,[4*x for x in stride]).copy()
        if n=='OrderedDict': import collections; return collections.OrderedDict
        if n=='FloatStorage': return n
        raise pickle.UnpicklingError(m+n)
    def persistent_load(s,p): return np.frombuffer(z.read('archive/data/'+p[2]),D[p[1]])
sd=U(z.open('archive/data.pkl')).load(); sd=sd.get('params',sd)
idx=sorted({int(k.split('.')[1]) for k in sd}); nodes=[];init=[];x='x'
for i in idx:
    w=sd[f'body.{i}.weight']; o=f't{i}'
    if w.ndim==4:
        init+=[nh.from_array(w,f'w{i}'),nh.from_array(sd[f'body.{i}.bias'],f'b{i}')]
        nodes.append(h.make_node('Conv',[x,f'w{i}',f'b{i}'],[o],pads=[1]*4))
    else:
        init.append(nh.from_array(w.reshape(-1,1,1),f'w{i}')); nodes.append(h.make_node('PRelu',[x,f'w{i}'],[o]))
    x=o
nodes.append(h.make_node('DepthToSpace',[x],['s'],blocksize=4,mode='CRD'))
init.append(nh.from_array(np.array([1,1,4,4],np.float32),'sc')); nodes.append(h.make_node('Resize',['x','','sc'],['u'],mode='nearest',coordinate_transformation_mode='asymmetric',nearest_mode='floor'))
nodes.append(h.make_node('Add',['s','u'],['y']))
g=h.make_graph(nodes,'g',[h.make_tensor_value_info('x',T.FLOAT,[1,3,None,None])],[h.make_tensor_value_info('y',T.FLOAT,[1,3,None,None])],init)
m=h.make_model(g,opset_imports=[h.make_opsetid('',17)]);m.ir_version=8
s=ort.InferenceSession(m.SerializeToString())
im=cv2.imread(sys.argv[2]); x0,y0,x1,y1=map(int,sys.argv[4:8]); im=im[y0:y1,x0:x1][...,::-1].astype(np.float32)/255
out=s.run(None,{'x':im.transpose(2,0,1)[None]})[0][0].transpose(1,2,0)
out=cv2.resize(np.clip(out,0,1)[...,::-1]*255,None,fx=.5,fy=.5,interpolation=cv2.INTER_AREA)
cv2.imwrite(sys.argv[3],out.round().astype(np.uint8)); print(out.shape)
