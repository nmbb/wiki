(function(){
var TH=window.WIKI_THEMES||{arquivo:['Default','']},T=Object.keys(TH),N={};T.forEach(function(t){N[t]=TH[t][0]});var H=document.documentElement,box,inp,list,res=[],sel=0,opener=null,timer=0,idxLoading=false;
var cur=function(){return H.dataset.theme||'arquivo'};
function lab(b){b.textContent='◐ '+N[cur()];b.setAttribute('aria-label','Tema: '+N[cur()]+'. Clicar para mudar.')}
function esc(s){return s.replace(/[&<>"]/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]})}
function norm(s){return s.toLowerCase().normalize('NFD').replace(/[\u0300-\u036f]/g,'')}
function mk(){box=document.createElement('div');box.className='busca';box.hidden=true;
 box.innerHTML='<div class="busca-box" role="dialog" aria-modal="true" aria-label="Pesquisar na wiki"><input type="search" placeholder="Pesquisar: VLAN, SIMH, Samba, DOS…" aria-label="Pesquisar" autocomplete="off"><ul></ul></div>';
 document.body.append(box);inp=box.querySelector('input');list=box.querySelector('ul');
 box.addEventListener('mousedown',function(e){if(e.target===box)close()});inp.addEventListener('input',function(){clearTimeout(timer);timer=setTimeout(run,60)});
 inp.addEventListener('keydown',function(e){if(e.key==='ArrowDown'||e.key==='ArrowUp'){e.preventDefault();mv(e.key==='ArrowDown'?1:-1)}else if(e.key==='Enter'&&res[sel])location.href=res[sel].u})}
function snip(r,q){var nx=r._nx||(r._nx=norm(r.x)),i=nx.indexOf(q);return i<0?r.d:(i>40?'…':'')+r.x.substr(Math.max(0,i-40),130)}
function run(){var q=norm(inp.value).split(/\s+/).filter(Boolean);res=[];
 if(q.length){(window.WIKI_INDEX||[]).forEach(function(p){var sc=0,ok=true,n=p._n||(p._n={t:norm(p.t),h:norm(p.h.join(' ')),d:norm(p.d),x:norm(p.x)}),t=n.t,h=n.h,d=n.d,x=n.x;
  q.forEach(function(w){var a=(t.indexOf(w)>-1?6:0)+(h.indexOf(w)>-1?3:0)+(d.indexOf(w)>-1?2:0)+(x.indexOf(w)>-1?1:0);if(!a)ok=false;sc+=a});
  if(ok)res.push({u:p.u,t:p.t,d:p.d,x:p.x,sc:sc})});res.sort(function(a,b){return b.sc-a.sc});res=res.slice(0,8)}
 list.innerHTML=res.length?res.map(function(r){return'<li><a href="'+r.u+'">'+esc(r.t)+'<small>'+esc(snip(r,q[0]))+'</small></a></li>'}).join(''):(q.length?'<li><small style="padding:10px 12px">Nada encontrado para “'+esc(inp.value)+'”.</small></li>':'');
 sel=0;mark()}
function mark(){list.querySelectorAll('a').forEach(function(a,i){a.setAttribute('aria-selected',i===sel)})}
function mv(d){var n=res.length;if(!n)return;sel=(sel+d+n)%n;mark();list.querySelectorAll('a')[sel].scrollIntoView({block:'nearest'})}
function load(cb){if(window.WIKI_INDEX||!window.WIKI_SEARCH){cb();return}if(idxLoading)return;idxLoading=true;list.innerHTML='<li><small style="padding:10px 12px">A carregar o índice…</small></li>';
 var sc=document.createElement('script');sc.src=window.WIKI_SEARCH;sc.onload=function(){idxLoading=false;cb()};sc.onerror=function(){idxLoading=false;list.innerHTML='<li><small style="padding:10px 12px">Não foi possível carregar o índice de pesquisa.</small></li>'};document.head.appendChild(sc)}
function open(){opener=document.activeElement;if(!box)mk();box.hidden=false;inp.value='';list.innerHTML='';inp.focus();load(function(){list.innerHTML='';if(inp.value)run()})}
function close(){if(box&&!box.hidden){box.hidden=true;if(opener&&opener.focus)opener.focus()}}
document.addEventListener('keydown',function(e){if(e.key==='Escape')close();
 if((e.key==='/'&&!/INPUT|TEXTAREA|SELECT/.test(e.target.tagName))||((e.ctrlKey||e.metaKey)&&e.key.toLowerCase()==='k')){e.preventDefault();open()}});
var nav=document.querySelector('header.bar nav'),hw=document.querySelector('header.bar .wrap');
if(nav&&hw){var w=document.createElement('span');w.className='nav-tools';
 var s=document.createElement('button');s.type='button';s.className='tool-btn tool-search';s.title='Pesquisar ( / )';s.setAttribute('aria-label','Pesquisar na wiki');s.innerHTML='<span aria-hidden="true">\u2315</span>';s.addEventListener('click',open);
 var pw=document.createElement('span');pw.className='theme-pop-wrap';
 var tb=document.createElement('button');tb.type='button';tb.className='tool-btn theme-btn';tb.title='Tema visual';tb.setAttribute('aria-label','Tema visual');tb.setAttribute('aria-haspopup','true');tb.setAttribute('aria-expanded','false');tb.setAttribute('aria-controls','theme-pop');tb.innerHTML='<span aria-hidden="true">\u25D0</span>';
 var pop=document.createElement('div');pop.id='theme-pop';pop.className='theme-pop';pop.hidden=true;pop.setAttribute('role','group');pop.setAttribute('aria-label','Tema visual');
 var cap=document.createElement('span');cap.className='theme-pop-title';cap.textContent='TEMA';pop.append(cap);
 function pmark(){[].forEach.call(pop.querySelectorAll('button'),function(x){x.setAttribute('aria-pressed',String(x.dataset.t===cur()))})}
 function popClose(f){pop.hidden=true;tb.setAttribute('aria-expanded','false');if(f)tb.focus()}
 T.forEach(function(t){var o=document.createElement('button');o.type='button';o.dataset.t=t;o.textContent=N[t];
  o.addEventListener('click',function(){var lk=document.getElementById('active-wiki-theme');if(lk)lk.href='assets/css/theme-'+t+'.css?v='+TH[t][1];H.dataset.theme=t;try{localStorage.setItem('wiki-theme',t)}catch(e){}if(t==='verde'){H.classList.add('boot');setTimeout(function(){H.classList.remove('boot')},600)}pmark();popClose(true)});pop.append(o)});
 tb.addEventListener('click',function(e){e.stopPropagation();var show=pop.hidden;pop.hidden=!show;tb.setAttribute('aria-expanded',String(show));if(show){pmark();var c=pop.querySelector('[aria-pressed="true"]');if(c)c.focus()}});
 document.addEventListener('click',function(e){if(!pop.hidden&&!pw.contains(e.target))popClose(false)});
 document.addEventListener('keydown',function(e){if(e.key==='Escape'&&!pop.hidden)popClose(true)});
 pw.append(tb,pop);w.append(s,pw);hw.append(w)}
var m=document.querySelector('main.content'),sb=document.querySelector('aside.wiki-sidebar-v2');
if(m&&sb&&!sb.querySelector('.project-toc')){var hs=[].slice.call(m.querySelectorAll('h2')).filter(function(h){return!h.closest('.home-timeline-callout')});
 if(hs.length>=3){var g=document.createElement('div');g.className='wiki-side-group toc-group';g.innerHTML='<span class="wiki-side-title">NESTA PÁGINA</span>';
  hs.forEach(function(h,i){var sc=h.closest('section[id]');if(!h.id)h.id=sc?sc.id+'-titulo':'sec-'+i;var a=document.createElement('a');a.href='#'+h.id;a.textContent=h.textContent.replace(/^\d+\s*[\/·.]\s*/,'').replace(/\.$/,'');g.append(a)});sb.prepend(g)}}
var lg=document.querySelector('.os-flow-legend'),st=document.querySelectorAll('.os-flow-stop');
if(lg&&st.length){var F=[['','Todos'],['os-flow-good','Funcional'],['os-flow-partial','Parcial'],['os-flow-bad','Falhou'],['os-flow-emulated','Só SIMH']],d=document.createElement('div');
 d.className='project-toolbar';d.setAttribute('role','group');d.setAttribute('aria-label','Filtrar por resultado');
 F.forEach(function(f,i){var x=document.createElement('button');x.type='button';x.textContent=f[1];x.setAttribute('aria-pressed',i===0);
  x.onclick=function(){d.querySelectorAll('button').forEach(function(y){y.setAttribute('aria-pressed',y===x)});st.forEach(function(s){s.style.display=(!f[0]||s.classList.contains(f[0]))?'':'none'})};d.append(x)});lg.after(d)}
})();
