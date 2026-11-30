import sys, json, numpy as np
NAME, FL = sys.argv[1], sys.argv[2]
SUF = sys.argv[3] if len(sys.argv) > 3 else ''
XR = (float(sys.argv[4]), float(sys.argv[5])) if len(sys.argv) > 5 else (-700, 1700)
cb = json.load(open('plan/common_bounds.json')); wx0, wy0 = cb['line_min']
z = np.load('trace3h/w3_%s.npz' % NAME); x0, x1, y0, y1 = z['region']
mp = np.load('plan/%s_walls_world%s.npy' % (FL, SUF))
def segs(row_fn, lo, hi):
    out=[];cur=None
    X=lo
    while X<=hi:
        v=row_fn(X)
        if v and cur is None: cur=X
        if not v and cur is not None: out.append((int(cur),int(X))); cur=None
        X+=5
    if cur is not None: out.append((int(cur),int(hi)))
    return out
def band(y_lo,y_hi):
    def lvf(X):
        c=int((X-x0)/2.5); r0=int((y_lo-y0)/2.5); r1=int((y_hi-y0)/2.5)
        return 0<=c<z['wall'].shape[1] and z['wall'][max(r0,0):r1,c].any()
    def h(hh):
        def f(X):
            c=int((X-x0)/2.5); r0=int((y_lo-y0)/2.5); r1=int((y_hi-y0)/2.5)
            return 0<=c<z[hh].shape[1] and z[hh][max(r0,0):r1,c].any()
        return f
    def mpf(X):
        c=int((X-wx0)/2.5); r0=int((y_lo-wy0)/2.5); r1=int((y_hi-wy0)/2.5)
        return mp[r0:r1,c].any()
    return segs(mpf,*XR), segs(lvf,*XR), segs(h('h50'),*XR), segs(h('h150'),*XR), segs(h('h250'),*XR)
for nm,(a,b) in (('top',(5430,5485)),('mid',(5835,5885)),('bottom',(6225,6275))):
    m,l,h50,h150,h250=band(a,b)
    print('==',nm,'Y',a,b); print(' map ',m); print(' wall',l); print(' h50 ',h50); print(' h150',h150); print(' h250',h250)
