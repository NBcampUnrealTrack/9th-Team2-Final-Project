import sys, json, numpy as np
from scipy import ndimage as ndi
NAME, FL = sys.argv[1], sys.argv[2]
SUF = sys.argv[3] if len(sys.argv) > 3 else ''
XR=(float(sys.argv[4]),float(sys.argv[5])); YR=(float(sys.argv[6]),float(sys.argv[7]))
cb = json.load(open('plan/common_bounds.json')); wx0, wy0 = cb['line_min']
z = np.load('trace3h/w3_%s.npz' % NAME); x0, x1, y0, y1 = z['region']
mp = np.load('plan/%s_walls_world%s.npy' % (FL, SUF))
def vlist(m, ox, oy, minlen_cm=100):
    v=ndi.binary_opening(m,structure=np.ones((int(minlen_cm/2.5),1)))
    lab,n=ndi.label(v); out=[]
    for sl in ndi.find_objects(lab):
        a=ox+sl[1].start*2.5; b=ox+sl[1].stop*2.5; c=oy+sl[0].start*2.5; d=oy+sl[0].stop*2.5
        if XR[0]<=a<=XR[1] and d>YR[0] and c<YR[1]: out.append((int(a),int(b),int(c),int(d)))
    return sorted(out)
r0=int((YR[0]-wy0)/2.5); r1=int((YR[1]-wy0)/2.5)
print('map  vertical (x0,x1,y0,y1):', vlist(mp[r0:r1], wx0, YR[0]))
lr0=int((YR[0]-y0)/2.5); lr1=int((YR[1]-y0)/2.5)
print('level vertical:', vlist(z['wall'][lr0:lr1], x0, YR[0]))
