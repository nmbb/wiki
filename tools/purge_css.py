#!/usr/bin/env python3
"""Remove regras CSS cujos seletores dependem de classes que nunca aparecem no site.
Uso: python3 tools/purge_css.py <pasta-com-site-gerado> <ficheiro.css>... [--write]
Conservador: uma classe conta como usada se aparecer em class="…", em qualquer palavra
de um <script>/ficheiro .js, ou dentro de :not(...) (que não restringe). Seletores com
:is/:where/:has ficam sempre. Não toca em @keyframes, @font-face, :root, etc."""
import re,sys,glob,os
def used_classes(site):
    u=set()
    for f in glob.glob(site+'/*.html'):
        t=open(f,encoding='utf-8').read()
        for m in re.findall(r'class="([^"]*)"',t): u.update(m.split())
        for s in re.findall(r'<script[^>]*>(.*?)</script>',t,re.S): u.update(re.findall(r'[\w-]+',s))
    for f in glob.glob(site+'/assets/js/*.js'):
        if 'search-index' in f: continue
        u.update(re.findall(r'[\w-]+',open(f,encoding='utf-8').read()))
    return u
def split_top(s):
    out=[];d=0;cur='';q=''
    for ch in s:
        if q:
            cur+=ch
            if ch==q:q=''
            continue
        if ch in'"\'':q=ch;cur+=ch;continue
        if ch in'([':d+=1
        if ch in')]':d-=1
        if ch==','and d==0: out.append(cur);cur='';continue
        cur+=ch
    out.append(cur);return out
def dead(sel,used):
    if re.search(r':(is|where|has)\(',sel): return False
    s=re.sub(r':not\((?:[^()]|\([^()]*\))*\)','',sel)
    s=re.sub(r'\[[^\]]*\]','',s); s=re.sub(r'"[^"]*"|\'[^\']*\'','',s)
    cl=re.findall(r'\.(-?[_a-zA-Z][\w-]*)',s)
    return any(c not in used for c in cl)
def parse(css,used,stats,depth=0):
    out=[];i=0;n=len(css)
    while i<n:
        j=css.find('{',i)
        if j<0: out.append(css[i:]);break
        head=css[i:j].strip(); k=j+1;d=1
        while k<n and d:
            if css[k]=='{':d+=1
            elif css[k]=='}':d-=1
            k+=1
        body=css[j+1:k-1]
        if head.startswith('@'):
            if re.match(r'@(media|supports|layer|container)',head):
                inner=parse(body,used,stats,depth+1)
                if inner.strip(): out.append(head+'{'+inner+'}')
                else: stats['rules']+=1
            else: out.append(head+'{'+body+'}')
        else:
            sels=split_top(head); keep=[s.strip() for s in sels if not dead(s,used)]
            stats['rules']+=1
            if keep:
                stats['rules']-=1
                stats['sel_removed']+=len(sels)-len(keep)
                out.append(', '.join(keep)+'{'+body.strip()+'}')
        i=k
    return '\n'.join(out)
if __name__=='__main__':
    args=[a for a in sys.argv[1:] if a!='--write']; write='--write' in sys.argv
    site=args[0]; used=used_classes(site); tot0=tot1=0
    for f in args[1:]:
        t=open(f,encoding='utf-8').read(); c=re.sub(r'/\*.*?\*/','',t,flags=re.S)
        st={'rules':0,'sel_removed':0}; new=parse(c,used,st)+'\n'
        tot0+=len(t.encode());tot1+=len(new.encode())
        print('%-52s %7d -> %7d bytes | regras removidas %d, seletores %d'%(f,len(t.encode()),len(new.encode()),st['rules'],st['sel_removed']))
        if write: open(f,'w',encoding='utf-8').write(new)
    print('total %d -> %d KB'%(tot0//1024,tot1//1024))
