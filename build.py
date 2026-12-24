#!/usr/bin/env python3
"""Gerador da wiki (só biblioteca standard). Uso: python3 build.py [pasta-de-saida]
Sem argumentos, regenera as páginas na raiz do repositório. Fontes: src/pages, src/css, assets/."""
import re,os,sys,shutil,hashlib,json,html,unicodedata
from html.parser import HTMLParser
class ThemeStructure(HTMLParser):
    def __init__(self): super().__init__(); self.stack=[]; self.errors=[]
    def handle_starttag(self,tag,attrs):
        cls=dict(attrs).get("class", "").split()
        if ((tag=="main" and "content" in cls) or (tag=="aside" and "wiki-sidebar-v2" in cls)) and not any("wiki-sheet" in c for _,c in self.stack): self.errors.append(tag)
        if tag not in {"area","base","br","col","embed","hr","img","input","link","meta","param","source","track","wbr"}: self.stack.append((tag,cls))
    def handle_startendtag(self,tag,attrs): pass
    def handle_endtag(self,tag):
        for i in range(len(self.stack)-1,-1,-1):
            if self.stack[i][0]==tag: del self.stack[i:]; break
ROOT=os.path.dirname(os.path.abspath(__file__)); OUT=os.path.abspath(sys.argv[1]) if len(sys.argv)>1 else ROOT
BASE='https://wiki.ct1jqj.eu/'
INFRA=[('homelab','Home Lab'),('redes','Redes e VLANs'),('pfsense','pfSense'),('proxmox','Proxmox'),('tailscale','Tailscale'),('cloudflare','Cloudflare e alojamento')]
SERV=[('banana-pi-m5','Banana Pi M5'),('home-assistant','Home Assistant'),('homarr','Homarr'),('monitorizacao','Monitorização')]
CASOS=[('banana-pi-docker-rede','Docker arrancou antes da rede')]
LAB=[('projetos','Coleção do museu'),('ferranti','1951 · Ferranti Mark I'),('ibm701','1952 · IBM 701'),('ibm650','1954 · IBM 650'),('norc','1954 · IBM NORC'),('hp2100','1966–1981 · Hewlett-Packard'),('os360','1972 · IBM OS/360 MFT'),('retro-simh','1976–1984 · Retro-SIMH'),('mainframes','1981 · IBM MVS 3.8j TK4-'),('86box','1981–1988 · 86Box'),('dos','1982–1994 · MS-DOS'),('windows-antigos','1985–1993 · Windows sobre DOS'),('windows-nt','1993–2009 · Windows NT'),('redhat-samba','2001 · Red Hat 7.1 + Samba'),('suse9','2003 · SuSE Linux 9.0'),('pxe-iventoy','PXE e iVentoy'),('fog','FOG Project')]
ELET=[('eletronica','Montagens práticas'),('relay-computer','Somador com relés — MK I'),('somador-1bit-transistores','Somador com transístores — MK I'),('somadores-integrados','Somadores com circuitos integrados — MK I'),('somador-4bit','Somador com circuitos integrados — MK II'),('comparacao-somadores','Da lógica eletromecânica à integração digital'),('sequenciador-555-4017','Sequenciador digital com 555 e 4017 — MK I'),('sonda-alta-tensao','Sonda de alta tensão — 1000:1'),('retro-audio-scope','Osciloscópio de áudio retro'),('part-db','Part-DB — Inventário de componentes'),('adau1701','ADAU1701 — Primeiras experiências com DSP'),('webradio','WebRadio — Uma ideia de 2020 revisitada'),('tang-nano-20k','Tang Nano 20K — Da lógica discreta à FPGA'),('soldadura-pcb','Do percloreto de ferro ao ferro de soldar'),('xgecu-t48','XGecu T48 — Mais uma ferramenta para a bancada'),('temporizador-sequencial','Do fundo do baú — Um temporizador sequencial'),('reforcador-graves','Do TDA1514A ao DSP — Mais de 30 anos a reforçar os graves'),('temporizador-attiny85','Da Elektor ao ATtiny85 — Duas formas de temporizar a alimentação')]
TOP=[('index','Início'),('artigos','Biblioteca'),('linha-do-tempo','Timeline retro'),('sobre','Sobre')]
ORDER=[k for k,_ in INFRA+SERV+CASOS+LAB+ELET if '#' not in k]; TITLES=dict(INFRA+SERV+CASOS+LAB+ELET)
THEMES=[('arquivo','Default'),('verde','Verde CRT'),('hercules','Hércules Âmbar'),('mf3270','Mainframe 3270'),('mf3279','3279 a cores'),('nextstep','NeXTSTEP'),('os2warp','IBM OS/2 Warp'),('solaris','Sun Solaris CDE'),('experimental','Experimental')]  # fonte única dos temas (menu, <head> e site.js)
INDEX_PAGES={'index','artigos','linha-do-tempo','sobre','homelab','projetos','eletronica','microcomputadores'}
ARTICLE_GROUPS=[[k for k,_ in group if '#' not in k and k not in INDEX_PAGES] for group in (INFRA,SERV,CASOS,LAB,ELET)]
# O guia de instalação pertence à sequência de artigos retro, após o 86Box.
ARTICLE_GROUPS[3].insert(ARTICLE_GROUPS[3].index('86box')+1,'86box-instalacao')
TITLES['86box-instalacao']='Instalação do 86Box'
rd=lambda p:open(p,encoding='utf-8').read()
def put(p,t):
    os.makedirs(os.path.dirname(p),exist_ok=True); open(p,'w',encoding='utf-8').write(t)
hv=lambda p:hashlib.md5(open(p,'rb').read()).hexdigest()[:8]
def link(it,cur):
    k,t=it; slug,_,a=k.partition('#'); c=' class="cur" aria-current="page"' if slug==cur and not a else ''
    return '<a href="%s.html%s"%s>%s</a>'%(slug,'#'+a if a else '',c,t)
def header(cur):
    top=lambda k,t:'<a href="%s.html"%s>%s</a>'%(k,' aria-current="page"' if k==cur else '',t)
    menu=lambda t,L:'<details class="wiki-menu"><summary>%s</summary><div class="wiki-submenu">%s</div></details>'%(t,''.join(link(i,cur) for i in L))
    def split_menu(k,t,L,description):
        return (top(k,t).replace('<a ', '<a class="wiki-split-link" ',1)
                + '<details class="wiki-menu wiki-split-menu"><summary aria-label="%s" title="%s"></summary><div class="wiki-submenu">%s</div></details>'%(description,description,''.join(link(i,cur) for i in L)))
    return ('<header class="bar"><div class="wrap"><a class="brand" href="index.html" aria-label="Laboratório &amp; Museu — Início">Laboratório &amp; Museu</a><nav aria-label="Navegação principal">'
        +top('index','Início')+menu('Infraestrutura',INFRA)+menu('Serviços e casos',SERV+CASOS)
        +split_menu('projetos','Coleção',LAB[1:],'Escolher artigo da coleção')
        +split_menu('eletronica','Eletrónica',ELET[1:],'Escolher montagem de eletrónica')
        +top('microcomputadores','Microcomputadores')+top('artigos','Biblioteca')+top('linha-do-tempo','Timeline retro')+top('sobre','Sobre')+'</nav></div></header>')

def global_sidebar(cur):
    groups=[('Wiki',[('index','Início'),('artigos','Biblioteca'),('linha-do-tempo','Cronologia'),('sobre','Sobre')]),('Bancada',[('microcomputadores','Microcomputadores'),('z80-mbc2','Z80-MBC2'),('eletronica','Electrónica'),('retro-audio-scope','Osciloscópio de áudio'),('part-db','Part-DB'),('adau1701','ADAU1701'),('webradio','WebRadio'),('tang-nano-20k','Tang Nano 20K'),('xgecu-t48','XGecu T48')]),('Museu',[('projetos','Colecção'),('retro-simh','Retro-SIMH'),('mainframes','Mainframes'),('86box','86Box')]),('Infraestrutura',INFRA),('Serviços',SERV+CASOS)]
    return '<aside class="archive-nav" aria-label="Navegação do site"><details open><summary>Explorar a Wiki</summary><nav>'+''.join('<div class="archive-nav-group"><h2>'+t+'</h2>'+''.join(link(i,cur) for i in L)+'</div>' for t,L in groups)+'</nav></details></aside>'

def sidebar(cur):
    g=lambda t,L:'<div class="wiki-side-group"><span class="wiki-side-title">%s</span>%s</div>'%(t,''.join(link(i,cur) for i in L))
    return g('PRINCIPAL',[('artigos','Biblioteca'),('linha-do-tempo','Timeline retro'),('microcomputadores','Microcomputadores')])+g('INFRAESTRUTURA',INFRA)+g('SERVIÇOS E AUTOMAÇÃO',SERV)+g('CASOS PRÁTICOS',CASOS)+g('LABORATÓRIO RETRO',LAB)+g('ELETRÓNICA',ELET)
def section_sidebar(body,slug):
    m=re.search(r'<main\b[^>]*>.*?</main>',body,re.S)
    if not m: return body
    content=m.group(); level='2' if re.search(r'<h2\b',content) else '3'
    used=set(re.findall(r'\bid=["\']([^"\']+)',body)); entries=[]
    def heading(h):
        attrs,label=h.groups(); plain=html.unescape(re.sub(r'<[^>]+>','',label)).strip()
        if not plain: return h.group()
        existing=re.search(r'\bid=["\']([^"\']+)',attrs)
        if existing: anchor=existing.group(1)
        else:
            base='sec-'+re.sub(r'[^a-z0-9]+','-',unicodedata.normalize('NFKD',plain).encode('ascii','ignore').decode().lower()).strip('-')
            anchor=base; i=2
            while anchor in used: anchor=base+'-'+str(i); i+=1
            used.add(anchor); attrs+=' id="'+anchor+'"'
        entries.append('<a href="#'+html.escape(anchor,quote=True)+'">'+html.escape(plain)+'</a>')
        return '<h'+level+attrs+'>'+label+'</h'+level+'>'
    new=re.sub(r'<h'+level+r'\b([^>]*)>(.*?)</h'+level+r'>',heading,content,flags=re.S)
    if not entries: return body
    body=body[:m.start()]+new+body[m.end():]
    group=next((g for g in (INFRA,SERV,CASOS,LAB,ELET) if slug in dict(g)),[])
    back='eletronica' if group==ELET else 'projetos' if group==LAB else 'artigos'
    if slug in ('z80-mbc2','uterm'): back='microcomputadores'
    if slug in INDEX_PAGES: back='artigos'
    title='NESTA PÁGINA' if slug in INDEX_PAGES else 'NESTE PROJECTO' if group==ELET or slug in ('z80-mbc2','uterm') else 'NESTE ARTIGO'
    local='<div class="wiki-side-group project-toc"><span class="wiki-side-title">'+title+'</span>'+''.join(entries)+'</div>'
    return re.sub(r'(<aside[^>]*wiki-sidebar-v2[^>]*>).*?(</aside>)',lambda a:a.group(1)+local+a.group(2),body,flags=re.S)
def parse(p):
    t=rd(p); m=re.match(r'---\n(.*?)\n---\n',t,re.S)
    return dict(l.split(': ',1) for l in m.group(1).split('\n') if ': ' in l),t[m.end():]
STRIP='<div class="redesign-strip"><span class="strip-time">ESTAÇÃO 2026 / LABORATÓRIO &amp; MUSEU</span><span>Redes · sistemas antigos · serviços · testes reais   <a href="linha-do-tempo.html">Explorar timeline ↗</a></span></div>'
FOOT='<footer class="wiki-global-footer"><div class="wrap"><span class="wiki-footer-credit">© 2026 Nuno Brandão · Wiki pessoal e técnica</span><span class="wiki-visit-counter" hidden>Visitas à Wiki <output aria-label="Total de visitas"></output></span><a class="wiki-footer-link" href="artigos.html">Voltar à Biblioteca ↑</a></div></footer>'
# 1) CSS único com versão automática
os.makedirs(OUT+'/assets/css',exist_ok=True)
if OUT!=ROOT: shutil.copytree(ROOT+'/assets',OUT+'/assets',dirs_exist_ok=True)
put(OUT+'/assets/css/site.css',rd(ROOT+'/src/css/site-base.css'))
made={'site.css'}
for theme,_ in THEMES:
    put(OUT+'/assets/css/theme-'+theme+'.css',rd(ROOT+'/src/css/themes/theme-'+theme+'.css')); made.add('theme-'+theme+'.css')
for f in os.listdir(ROOT+'/src/css/extra'): shutil.copy(ROOT+'/src/css/extra/'+f,OUT+'/assets/css/'+f); made.add(f)
for f in os.listdir(OUT+'/assets/css'):  # remove CSS que já não existe na origem
    if f.endswith('.css') and f not in made: os.remove(OUT+'/assets/css/'+f)
TH={t:hv(OUT+'/assets/css/theme-'+t+'.css') for t,_ in THEMES}
V={n:hv(OUT+'/assets/'+n) for n in ('css/site.css','js/site.js','js/wiki-nav.js','js/gallery-modal-20261113.js')}
# 2) páginas
MES=['jan.','fev.','mar.','abr.','mai.','jun.','jul.','ago.','set.','out.','nov.','dez.']
import datetime
try: _d=datetime.date.fromisoformat(rd(ROOT+'/src/updated.txt').strip())  # data estável: editar src/updated.txt
except Exception: _d=datetime.date.today()
HOJE='%d %s %d'%(_d.day,MES[_d.month-1],_d.year); ISO=_d.isoformat()

def img_size(p):
    """Largura e altura de PNG/JPEG/WebP sem bibliotecas externas."""
    try:
        b=open(p,'rb').read(65536)
        if b[:8]==b'\x89PNG\r\n\x1a\n': return int.from_bytes(b[16:20],'big'),int.from_bytes(b[20:24],'big')
        if b[:4]==b'RIFF' and b[8:12]==b'WEBP':
            k=b[12:16]
            if k==b'VP8X': return 1+int.from_bytes(b[24:27],'little'),1+int.from_bytes(b[27:30],'little')
            if k==b'VP8 ': return int.from_bytes(b[26:28],'little')&0x3fff,int.from_bytes(b[28:30],'little')&0x3fff
            if k==b'VP8L':
                v=int.from_bytes(b[21:25],'little'); return (v&0x3fff)+1,((v>>14)&0x3fff)+1
        if b[:2]==b'\xff\xd8':
            i=2
            while i<len(b)-9:
                if b[i]!=0xff: i+=1; continue
                m=b[i+1]
                if m in(0xd8,0x01) or 0xd0<=m<=0xd7: i+=2; continue
                L=int.from_bytes(b[i+2:i+4],'big')
                if 0xc0<=m<=0xcf and m not in(0xc4,0xc8,0xcc): return int.from_bytes(b[i+7:i+9],'big'),int.from_bytes(b[i+5:i+7],'big')
                i+=2+L
    except Exception: pass
    return None
def fix_imgs(body):
    """width/height (evita saltos de layout) e carregamento diferido, excepto na 1.ª imagem."""
    first=[True]
    def one(m):
        tag=m.group(); isfirst=first[0]; first[0]=False
        src=re.search(r'\bsrc="(assets/[^"?#]+)',tag)
        if src and not re.search(r'\bwidth=',tag) and not re.search(r'\bheight=',tag):
            wh=img_size(OUT+'/'+src.group(1))
            if wh: tag=tag[:-2].rstrip()+' width="%d" height="%d"/>'%wh if tag.endswith('/>') else tag[:-1].rstrip()+' width="%d" height="%d">'%wh
        if not isfirst and 'loading=' not in tag:
            tag=tag[:-2].rstrip()+' loading="lazy" decoding="async"/>' if tag.endswith('/>') else tag[:-1].rstrip()+' loading="lazy" decoding="async">'
        return tag
    return re.sub(r'<img\b[^>]*>',one,body)
index=[];PAGES={};esc=lambda s:s.replace('&','&amp;').replace('"','&quot;')
strip=lambda s:re.sub(r'\s+',' ',re.sub(r'<[^>]+>',' ',s)).strip()
for f in sorted(os.listdir(ROOT+'/src/pages')):
    slug=f[:-5]; fm,body=parse(ROOT+'/src/pages/'+f)
    audit=ThemeStructure(); audit.feed(body)
    if audit.errors: raise ValueError(f'{slug}: conteúdo/barra lateral fora de .wiki-sheet: {audit.errors}')
    body=re.sub(r'(<aside[^>]*wiki-sidebar-v2[^>]*>).*?(</aside>)',lambda m:m.group(1)+sidebar(slug)+m.group(2),body,flags=re.S)
    body=section_sidebar(body,slug)
    body=body.replace('{{N_ARTIGOS}}',str(len(ORDER))).replace('{{ATUALIZADO}}',HOJE)
    body=re.sub(r'<main(?![^>]*\bid=)([^>]*)>',r'<main id="conteudo"\1>',body,count=1)
    body=fix_imgs(body)
    sequence=next((group for group in ARTICLE_GROUPS if slug in group), [])
    if len(sequence)>1 and re.search(r'<main\b[^>]*class="[^"\n]*\bcontent\b',body):
        i=sequence.index(slug); pn=''
        if i>0: pn+='<a class="pn-prev" href="%s.html"><small>← Anterior</small>%s</a>'%(sequence[i-1],TITLES[sequence[i-1]])
        if i<len(sequence)-1: pn+='<a class="pn-next" href="%s.html"><small>Seguinte →</small>%s</a>'%(sequence[i+1],TITLES[sequence[i+1]])
        k=body.rfind('</main>'); body=body[:k]+'<nav class="pn" aria-label="Artigos vizinhos">'+pn+'</nav>'+body[k:]
    title,desc=fm['title'],fm['description']
    og=os.path.exists(OUT+'/assets/img/og.png')
    og=os.path.exists(OUT+'/assets/img/og.png')
    themes_js='window.WIKI_THEMES={%s};window.WIKI_SEARCH="assets/js/search-index.js?v=__SIDX__";'%','.join('%s:["%s","%s"]'%(t,n,TH[t]) for t,n in THEMES)
    apply_js='(function(){var d=document.documentElement,t="arquivo";try{t=localStorage.getItem("wiki-theme")||t}catch(e){}if(!WIKI_THEMES[t])t="arquivo";d.dataset.theme=t;document.getElementById("active-wiki-theme").href="assets/css/theme-"+t+".css?v="+WIKI_THEMES[t][1]})();'
    head=('<!DOCTYPE html><html lang="pt-PT" data-theme="arquivo"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="theme-color" content="#10191f">'
      '<title>%s</title><meta name="description" content="%s"><meta property="og:type" content="website"><meta property="og:locale" content="pt_PT"><meta property="og:title" content="%s"><meta property="og:description" content="%s"><meta property="og:url" content="%s%s.html"><link rel="canonical" href="%s%s.html">'%(esc(title),esc(desc),esc(title),esc(desc),BASE,slug,BASE,slug)
      +('<meta property="og:image" content="%sassets/img/og.png"><meta property="og:image:alt" content="Laboratório &amp; Museu — wiki técnica de Nuno Brandão"><meta name="twitter:card" content="summary_large_image">'%BASE if og else '')
      +'<link rel="icon" href="assets/img/favicon.svg" type="image/svg+xml"><script>'+themes_js+'</script>'
      '<link rel="stylesheet" href="assets/css/site.css?v=%s">'%V['css/site.css']
      +''.join('<link rel="stylesheet" href="assets/css/%s?v=%s">'%(c,hv(OUT+'/assets/css/'+c)) for c in fm.get('css','').split(',') if c)
      +'<link id="active-wiki-theme" rel="stylesheet" href="assets/css/theme-arquivo.css?v=%s"><script>%s</script>'%(TH['arquivo'],apply_js)
      +'<link rel="stylesheet" href="assets/css/editorial-v68c.css?v='+hv(OUT+'/assets/css/editorial-v68c.css')+'"></head>')
    js=''.join('<script defer src="assets/js/%s"></script>'%j for j in fm.get('js','').split(',') if j)
    tail=('<div class="crt-tint" aria-hidden="true"></div><div class="crt-lines" aria-hidden="true"></div>'
      '<script defer src="assets/js/visit-counter.js?v=77"></script><script defer src="assets/js/site.js?v=%s"></script><script defer src="assets/js/wiki-nav.js?v=%s"></script><script defer src="assets/js/gallery-modal-20261113.js?v=%s"></script>%s</body></html>'%(V['js/site.js'],V['js/wiki-nav.js'],V['js/gallery-modal-20261113.js'],js))
    page=head+'<body><a class="skip-link" href="#conteudo">Saltar para o conteúdo</a><div id="crt">'+header(slug)+body+((FOOT.replace('<a class="wiki-footer-link" href="artigos.html">Voltar à Biblioteca ↑</a>','') if slug=='artigos' else FOOT) if fm.get('footer')=='1' else '')+'</div>'+tail
    PAGES[slug]=page
    txt=strip(re.sub(r'<aside.*?</aside>|<nav class="pn".*?</nav>','',body,flags=re.S))
    h1=re.search(r'<h1[^>]*>(.*?)</h1>',body,re.S)
    index.append({'u':slug+'.html','t':strip(h1.group(1)) if h1 else title.split(' | ')[0].split(' — ')[0],'d':desc,'h':[strip(h) for h in re.findall(r'<h[23][^>]*>(.*?)</h[23]>',body,re.S)][:25],'x':txt[:40000]})
SIDX_JS='window.WIKI_INDEX='+json.dumps(index,ensure_ascii=False,separators=(',',':'))+';'
put(OUT+'/assets/js/search-index.js',SIDX_JS); SIDX=hashlib.md5(SIDX_JS.encode()).hexdigest()[:8]
for slug,page in PAGES.items(): put(OUT+'/%s.html'%slug,page.replace('__SIDX__',SIDX))
# sitemap, robots e 404 (o índice de pesquisa só é pedido quando se abre a pesquisa)
put(OUT+'/sitemap.xml','<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'+''.join('<url><loc>%s%s.html</loc><lastmod>%s</lastmod></url>\n'%(BASE,e['u'][:-5],ISO) for e in index)+'</urlset>\n')
put(OUT+'/robots.txt','User-agent: *\nAllow: /\n\nSitemap: '+BASE+'sitemap.xml\n')
put(OUT+'/404.html','<!DOCTYPE html><html lang="pt-PT" data-theme="arquivo"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><base href="'+BASE+'"><meta name="robots" content="noindex"><title>Página não encontrada | Laboratório &amp; Museu</title><link rel="icon" href="assets/img/favicon.svg" type="image/svg+xml"><link rel="stylesheet" href="assets/css/site.css?v='+V['css/site.css']+'"><link rel="stylesheet" href="assets/css/theme-arquivo.css?v='+TH['arquivo']+'"><link rel="stylesheet" href="assets/css/editorial-v68c.css?v='+hv(OUT+'/assets/css/editorial-v68c.css')+'"></head><body><div id="crt">'+header('404')+'<main id="conteudo" class="wrap" style="padding:4rem 0;min-height:50vh"><h1>Página não encontrada</h1><p>O endereço que abriste não existe (ou mudou de sítio). Experimenta a <a href="artigos.html">Biblioteca</a>, a <a href="linha-do-tempo.html">Timeline retro</a> ou volta ao <a href="index.html">Início</a>.</p></main></div><script>window.WIKI_THEMES={};</script><script defer src="assets/js/wiki-nav.js"></script></body></html>')
# Preserve the previous public address without duplicating the index entry.
put(OUT+'/futuros-projectos.html', '<!DOCTYPE html><html lang="pt-PT"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><meta http-equiv="refresh" content="0; url=microcomputadores.html"><link rel="canonical" href="'+BASE+'microcomputadores.html"><title>Microcomputadores</title></head><body><p>A página mudou para <a href="microcomputadores.html">Microcomputadores</a>.</p></body></html>')
# 3) verificação de ligações e imagens
bad=[]
for f in os.listdir(OUT):
    if f.endswith('.html'):
        for u in re.findall(r'(?:href|src)="([^"#:]+?)(?:[?#][^"]*)?"',re.sub(r'<script>.*?</script>','',rd(OUT+'/'+f),flags=re.S)):
            if not os.path.exists(os.path.join(OUT,u)): bad.append((f,u))
print('%d páginas geradas em %s | ligações/recursos em falta: %s'%(len(index),OUT,sorted(set(bad)) or 'nenhum'))
