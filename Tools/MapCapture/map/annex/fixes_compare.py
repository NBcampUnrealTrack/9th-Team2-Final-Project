# 별관 지도 보정 전후 비교 그림 -> Saved/UIMock/annex_fixes_compare.png
import json, numpy as np
from PIL import Image, ImageDraw, ImageFont
cb=json.load(open('plan/common_bounds.json')); wx0,wy0=cb['line_min']
k=0.35; pad=105
def P(x,y): return (pad+(x-wx0)*k, pad+(y-wy0)*k)
font=ImageFont.truetype('C:/Windows/Fonts/malgun.ttf',18)
cases=[('F1 1층 직원실 안 세로벽','1F',(1100,4100,2500,5300)),
       ('F2 지하 위쪽 방 사이 벽','B1',(-200,4100,1300,5300)),
       ('F3 2층 가운데 띠 오른쪽','2F',(200,5300,1900,6400)),
       ('F3 3층 가운데 띠 오른쪽','3F',(200,5300,1900,6400)),
       ('F4(제안) 1층 정문 (빨강 = 레벨 벽, 파랑 상자 = 나가기 트리거)','1F',(-2700,6800,-900,7950))]
rows=[]
for title,fl,(x0,y0,x1,y1) in cases:
    a0=P(x0,y0); a1=P(x1,y1); box=(int(a0[0]),int(a0[1]),int(a1[0]),int(a1[1]))
    tiles=[]
    for i,src in enumerate(('plan/%s_render_nofix.png'%fl, '../../annex_%s_preview.png'%fl, '../../annex_%s_preview.png'%fl)):
        im=Image.open(src).convert('RGBA'); bg=Image.new('RGBA',im.size,(250,248,240,255)); bg.alpha_composite(im)
        if i==2:
            d=ImageDraw.Draw(bg)
            lv=np.asarray(Image.open('level/%s_level_ink.png'%fl))>0
            ys,xs=np.where(lv)
            for y,x in zip(ys[::3],xs[::3]): d.point(P(-3000+x*5,4000+y*5),fill=(220,30,30,255))
            if fl=='1F':
                a=P(-2120,7660); b=P(-1620,7860); d.rectangle((a[0],a[1],b[0],b[1]),outline=(40,90,220,255),width=3)
        tiles.append(bg.crop(box))
    w,h=tiles[0].size
    row=Image.new('RGB',(w*3+40,h+34),'white'); dr=ImageDraw.Draw(row)
    dr.text((6,4),'%s — 왼쪽: 수정 전 / 가운데: 수정 후 / 오른쪽: 수정 후 + 레벨 벽(빨강 점, 50cm 광선)'%title,font=font,fill=(0,0,0))
    for i,t in enumerate(tiles): row.paste(t.convert('RGB'),(i*(w+20),30))
    rows.append(row)
W=max(r.width for r in rows); H=sum(r.height+10 for r in rows)
out=Image.new('RGB',(W,H),'white'); y=0
for r in rows: out.paste(r,(0,y)); y+=r.height+10
out.save('../../annex_fixes_compare.png'); print(out.size)
