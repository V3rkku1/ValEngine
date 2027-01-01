"""Shortens what `extractor logic <blueprint>` prints: drops the casts and puts each temporary where it is used.

    extractor logic /Game/.../Ability_X | python tools/study/logic.py
"""
import re, sys
# shortens the logic dump: drops casts, inlines temporaries
out=[];tmp={}
for l in sys.stdin:
    l=l.rstrip('\n')
    if l.startswith('[') : continue
    if l.startswith('DEFAULT'): out.append(l[:2500]); continue
    if l.startswith('FUNCTION'): tmp={}; out.append(l); continue
    m=re.match(r'  (\d+): (.*)$',l)
    if not m: out.append(l[:400]); continue
    n,b=m.groups()
    def sub(s):
        for _ in range(4):
            s2=re.sub(r'(?:CallFunc|K2Node|Temp)_\w+',lambda q: tmp.get(q.group(0),q.group(0)),s)
            if s2==s: break
            s=s2
        return s
    a=re.match(r'((?:CallFunc|K2Node|Temp)_\w+) = (.*)$',b)
    if a:
        v=sub(a.group(2)); c=re.match(r'Cast\(\w+, (.*)\)$',v)
        if c: v=c.group(1)
        v=re.sub(r'_(DoubleDouble|VectorVector|VectorFloat)','',v)
        v=re.sub(r'DynamicCast\((\w+), (.*)\)$',r'\2:\1',v)
        v=re.sub(r'(?:DoubleConst|IntConst|FloatConst|ObjectConst|NameConst)\(([^()]*)\)',r'\1',v)
        if len(v)<260: tmp[a.group(1)]=v
        if re.search(r'\w\(',v) and not re.match(r'(Multiply|Add|Subtract|Divide|Make|Normal|Greater|Less|FClamp|Get|Not_|Boolean|Is|Lerp|Equal|Select|V|FM)',v.split('.')[-1]): out.append(f'  {n}: {a.group(1)[:40]} = {v[:500]}')
        continue
    b=sub(b); b=re.sub(r'(?:DoubleConst|IntConst|FloatConst|ObjectConst|NameConst)\(([^()]*)\)',r'\1',b)
    if b.startswith('Return('): continue
    out.append(f'  {n}: {b[:700]}')
print('\n'.join(out))
