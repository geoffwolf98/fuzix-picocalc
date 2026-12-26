"""Shows what a screen of 40 by 26 would have on it"""
import sys,re
d=sys.stdin.buffer.read().decode('latin1'); W,H=40,26
g=[[' ']*W for _ in range(H)]; r=c=0; i=0; odd=set()
def nl():
    global r
    if r<H-1: r+=1
    else: g.pop(0); g.append([' ']*W)
while i<len(d):
    ch=d[i]
    if ch=='\x1b':
        m=re.match(r'\x1b\[(\??)([\d;]*)([ !]?)([@-~])',d[i:])
        if m:
            i+=m.end(); a=[int(x or 0) for x in m[2].split(';')]; n=a[0] or 1; k=m[4]
            if m[1] or m[3]: odd.add(m[0]) ; continue
            if k=='H': r=min(n,H)-1; c=min((a[1] if len(a)>1 else 1) or 1,W)-1
            elif k=='C': c=min(c+n,W-1)
            elif k=='D': c=max(c-n,0)
            elif k=='J': 
                for y in range(r,H): g[y]=[' ']*W
            elif k=='K': g[r][c:]=[' ']*(W-c)
            else: odd.add(m[0])
            continue
        odd.add(d[i:i+2]); i+=2; continue
    i+=1
    if ch=='\r': c=0
    elif ch=='\n': nl()
    elif ch=='\b':
        if c: c-=1
        elif r: r-=1; c=W-1
    elif ch>=' ':
        if c>=W: c=0; nl()
        g[r][c]=ch; c+=1
print('\n'.join('|'+''.join(x).rstrip() for x in g).rstrip('|\n')); print('cursor',r,c,'other codes',sorted(odd))
