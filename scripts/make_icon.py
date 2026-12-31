#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Draws the OccuCAD icon: an octopus with 4 soft and 4 mechanical arms in a gear.

Usage: python3 scripts/make_icon.py <folder>
It writes icon.svg, icon_dark.svg and icon_front.svg. The app uses icon.svg.
Android uses the PNG files in app/icons. Make them again after a change.
"""
import math,sys
def bez(p,n=80):
    # chain of cubic beziers: p0 c1 c2 p1 c1 c2 p2 ...
    out=[]
    for k in range(0,len(p)-1,3):
        a,b,c,d=p[k:k+4]
        for i in range(n+1):
            if k and i==0: continue
            t=i/n;u=1-t
            out.append(tuple(u**3*a[j]+3*u*u*t*b[j]+3*u*t*t*c[j]+t**3*d[j] for j in(0,1)))
    return out
def arc(pts):
    s=[0]
    for a,b in zip(pts,pts[1:]): s.append(s[-1]+math.dist(a,b))
    return s
def at(pts,s,d):
    d=max(0,min(d,s[-1]))
    i=next((i for i in range(1,len(s)) if s[i]>=d),len(s)-1)
    a,b=pts[i-1],pts[i];l=s[i]-s[i-1] or 1;t=(d-s[i-1])/l
    return a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t,math.atan2(b[1]-a[1],b[0]-a[0])
def off(x,y,a,f,r): # f forward, r to the right-hand side
    return x+f*math.cos(a)-r*math.sin(a), y+f*math.sin(a)+r*math.cos(a)
P=lambda q:'M'+'L'.join(f'{x:.1f} {y:.1f}' for x,y in q)+'Z'
def tentacle(p,w0,w1):
    pts=bez(p);s=arc(pts);L=s[-1];l=[];r=[]
    N=60
    for i in range(N+1):
        x,y,a=at(pts,s,L*i/N);w=(w0+(w1-w0)*(i/N)**.85)/2
        l.append(off(x,y,a,0,w));r.append(off(x,y,a,0,-w))
    x,y,a=at(pts,s,L)
    cap=[off(x,y,a,w1/2*math.sin(t*math.pi/6),w1/2*math.cos(t*math.pi/6)) for t in range(1,6)]
    return P(l+cap+r[::-1])
def suckers(p,w0,w1,side,n,a0=.3,a1=.72):
    pts=bez(p);s=arc(pts);o=[]
    for i in range(n):
        t=a0+(a1-a0)*i/(n-1);x,y,a=at(pts,s,s[-1]*t);w=w0+(w1-w0)*t**.85
        x,y=off(x,y,a,0,side*w*.2);o.append((x,y,w*.19))
    return o
def mech(p,w0,w1,n,start=.34,gap=5.5):
    pts=bez(p);s=arc(pts);L=s[-1];o=[];b=L*start;h=(L-b-gap)/n
    for i in range(n):
        d0=b+gap+i*h;d1=d0+h-gap
        wa=(w0+(w1-w0)*i/n)/2;wb=wa*.72
        x,y,_=at(pts,s,d0);X,Y,_=at(pts,s,d1);a=A=math.atan2(Y-y,X-x)
        o.append(P([off(x,y,a,0,wa),off(X,Y,A,0,wb),off(X,Y,A,0,-wb),off(x,y,a,0,-wa)]))
    e=at(pts,s,L);pts=pts+[(e[0]+7*math.cos(e[2]),e[1]+7*math.sin(e[2]))];s=arc(pts);LL=s[-1]
    core=P([off(*at(pts,s,LL*i/30),0,w1*.2) for i in range(31)]+[off(*at(pts,s,LL*i/30),0,-w1*.2) for i in range(30,-1,-1)])
    root=P([off(*at(pts,s,b*i/12-2),0,w0*.5) for i in range(13)]+[off(*at(pts,s,b*i/12-2),0,-w0*.5) for i in range(12,-1,-1)])
    return o+[core,root],e
def place(shape,e,k=1): return P([off(*e,f*k,r*k) for f,r in shape])
def claw(e,k=1):
    j=[(0,4),(6,12),(18,14),(30,5),(20,6),(13,4),(10,0)]
    return [place([(-3,-8),(12,-8),(12,8),(-3,8)],e,k),place(j,e,k),place([(f,-r) for f,r in j],e,k)]
def wrench(e,k=1):
    q=[off(*e,k*(14+15*math.cos(t)),k*15*math.sin(t)) for t in [math.radians(d) for d in range(32,329,8)]]
    return [P(q+[off(*e,k*12,-7*k),off(*e,k*12,7*k)])]
def drill(e,k=1):
    return [place([(-2,-11),(5,-11),(5,11),(-2,11)],e,k),place([(8,-9),(13,-7.5),(13,7.5),(8,9)],e,k),place([(16,-6.5),(33,0),(16,6.5)],e,k)]
def probe(e,k=1):
    x,y=off(*e,13*k,0);c=lambda R,w:f'M{x-R:.1f} {y:.1f}A{R} {R} 0 1 {w} {x+R:.1f} {y:.1f}A{R} {R} 0 1 {w} {x-R:.1f} {y:.1f}Z'
    return [c(14*k,1)+c(6*k,0)]
def gear(ro,rr,ri,n):
    st=2*math.pi/n;d=''
    for i in range(n):
        m=i*st-math.pi/2
        q=[(256+R*math.cos(m+f*st),256+R*math.sin(m+f*st)) for R,f in((rr,-.29),(ro,-.19),(ro,.19),(rr,.29))]
        d+=(f'A{rr} {rr} 0 0 1 ' if i else 'M')+f'{q[0][0]:.1f} {q[0][1]:.1f}L{q[1][0]:.1f} {q[1][1]:.1f}A{ro} {ro} 0 0 1 {q[2][0]:.1f} {q[2][1]:.1f}L{q[3][0]:.1f} {q[3][1]:.1f}'
        if not i: z=q[0]
    d+=f'A{rr} {rr} 0 0 1 {z[0]:.1f} {z[1]:.1f}Z'
    return d+f'M{256-ri} 256A{ri} {ri} 0 1 0 {256+ri} 256A{ri} {ri} 0 1 0 {256-ri} 256Z'
# left side: soft tentacles
T=[
 [(232,226),(180,238),(150,214),(140,178),(130,140),(92,150),(98,182)],
 [(232,238),(190,262),(152,262),(120,240),(88,222),(68,258),(98,272)],
 [(238,246),(214,292),(174,308),(136,302),(96,298),(94,346),(130,342)],
 [(246,250),(242,300),(222,338),(196,358),(164,384),(196,424),(218,396)],
]
mir=lambda p:[(512-x,y) for x,y in p]
M=[
 ([(280,220),(326,236),(358,218),(367,176)],claw,4),
 ([(280,234),(322,260),(350,258),(378,246)],drill,4),
 ([(272,246),(300,290),(334,308),(372,318)],wrench,4),
 ([(264,250),(270,300),(284,336),(304,376)],probe,4),
]
def art(fg,bg):
    o=[f'<path d="{gear(248,220,198,12)}" fill-rule="evenodd"/>']
    o.append('<g transform="translate(-10 -1) scale(1.04)">');s=[]
    for i,p in enumerate(T):
        o.append(f'<path d="{tentacle(p,38,12)}"/>');s+=suckers(p,38,12,-1,4)
    for p,t,n in M:
        d,e=mech(p,32,21,n);o.append(f'<path d="{"".join(d)}"/>')
        o+=[f'<path d="{q}" fill-rule="evenodd"/>' for q in t((e[0]+5*math.cos(e[2]),e[1]+5*math.sin(e[2]),e[2]),1.5)]
    o.append('<path d="M256 82C208 82 180 116 180 156C180 184 196 200 204 220C210 244 232 262 256 262C280 262 302 244 308 220C316 200 332 184 332 156C332 116 304 82 256 82Z"/></g>')
    e=[f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r:.1f}"/>' for x,y,r in s]
    e.append('<ellipse cx="228" cy="188" rx="13" ry="17"/><circle cx="286" cy="188" r="20"/>')
    return f'<g fill="{fg}">'+'\n'.join(o)+f'</g>\n<g transform="translate(-10 -1) scale(1.04)"><g fill="{bg}">'+'\n'.join(e)+f'</g>\n<g fill="{fg}"><circle cx="230" cy="190" r="6"/><circle cx="286" cy="188" r="13"/></g><circle cx="286" cy="188" r="6" fill="{bg}"/></g>'
def svg(fg,bg,rx=96,scale=.94):
    k=scale;t=256*(1-k)
    r=f'<rect width="512" height="512" rx="{rx}" fill="{bg}"/>' if rx is not None else ''
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="0 0 512 512">\n<!-- SPDX-License-Identifier: LGPL-2.1-or-later -->\n<!-- OccuCAD icon: original work. -->\n{r}\n<g transform="translate({t:.2f} {t:.2f}) scale({k})">\n{art(fg,bg)}\n</g>\n</svg>\n'
if __name__ == '__main__':
    # The full icon, then the two layers that Android can cut to a circle.
    # The dark layer has the opposite colors for a dark background.
    out = sys.argv[1]
    for name, text in (('icon', svg('#000', '#fff')),
                       ('icon_dark', svg('#fff', '#000')),
                       ('icon_front', svg('#000', '#fff', None, .64))):
        with open(f'{out}/{name}.svg', 'w') as f:
            f.write(text)
