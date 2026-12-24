"""Fraunces Italic for the iPod: plain b d h k l v w, a little less slant (letters can not overlap in a bitmap
font) and wider word gaps.   usage: fraunces.py in.ttf out.ttf degrees word_gap"""
import sys,math
from fontTools.ttLib import TTFont
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.pens.transformPen import TransformPen
src,dst,un,sp=sys.argv[1],sys.argv[2],float(sys.argv[3]),float(sys.argv[4])
f=TTFont(src); g=f['GSUB'].table; m={}
for r in g.FeatureList.FeatureRecord:
    if r.FeatureTag in('ss01',):
        for i in r.Feature.LookupListIndex:
            for st in g.LookupList.Lookup[i].SubTable:
                st=getattr(st,'ExtSubTable',st); m.update(getattr(st,'mapping',{}))
print({k:v for k,v in m.items() if len(k)==1})
for t in f['cmap'].tables:
    for c,n in list(t.cmap.items()): t.cmap[c]=m.get(n,n)
gs=f.getGlyphSet(); k=math.tan(math.radians(un)); new={}
for n in f.getGlyphOrder():
    p=TTGlyphPen(None)
    from fontTools.pens.recordingPen import DecomposingRecordingPen
    q=DecomposingRecordingPen(gs); gs[n].draw(q); q.replay(TransformPen(p,(1,0,-k,1,0,0))); new[n]=p.glyph()
for n,x in new.items(): f['glyf'][n]=x
for n in new:
    a,l=f['hmtx'][n]; gl=f['glyf'][n]; gl.recalcBounds(f['glyf']); f['hmtx'][n]=(a,getattr(gl,'xMin',0) if gl.numberOfContours else 0)
a,l=f['hmtx']['space']; f['hmtx']['space']=(int(a*sp),l)
for t in('fpgm','prep','cvt ','gasp','HVAR','MVAR','GSUB','GPOS','STAT'):
    if t in f: del f[t]
f.save(dst)
