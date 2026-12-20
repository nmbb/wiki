/* Timeline retro — agrupa por ano e mantém os filtros por experiência. */
(function () {
  'use strict';
  function init() {
    var root = document.querySelector('.hex-timeline');
    if (!root) return;
    var scroller = root.querySelector('#hex-timeline-window');
    var rail = root.querySelector('.rail');
    var cards = Array.from(root.querySelectorAll('.moment'));
    var buttons = Array.from(root.querySelectorAll('.filters [data-filter]'));
    if (!scroller || !rail || !cards.length || !buttons.length) return;
    cards.forEach(function(card) {
      var y=card.querySelector('.year');
      card.dataset.year=y.textContent.trim();
      y.remove();
      var c=card.querySelector('.connector'); if(c) c.remove();
      var a=card.querySelector('.moment-link');
      var p=card.querySelector('p');
      if(a && p) a.title=(a.title || card.querySelector('h3').textContent)+' — '+p.textContent;
    });
    function apply(value) {
      buttons.forEach(function(b){b.setAttribute('aria-pressed',String(b.dataset.filter===value));});
      var groups=new Map();
      cards.forEach(function(card){
        if(value!=='all' && ![card.dataset.state,card.dataset.platform,card.dataset.family].includes(value)) return;
        var y=card.dataset.year;
        if(!groups.has(y)) groups.set(y,{upper:[],lower:[]});
        var g=groups.get(y);
        var preferred=card.dataset.state==='ok'?'upper':'lower';
        var other=preferred==='upper'?'lower':'upper';
        var side=g[preferred].length<=g[other].length?preferred:other;
        card.classList.toggle('above',side==='upper');
        card.classList.toggle('below',side==='lower');
        g[side].push(card);
      });
      rail.replaceChildren();
      groups.forEach(function(items,y){
        var group=document.createElement('div');group.className='year-group';group.setAttribute('role','group');group.setAttribute('aria-label',y);
        var year=document.createElement('div');year.className='year';var label=document.createElement('span');label.textContent=y;year.appendChild(label);group.appendChild(year);
        ['upper','lower'].forEach(function(side){
          if(!items[side].length)return;
          var box=document.createElement('div');box.className='year-side '+side+(items[side].length>1?' compact':'');
          items[side].forEach(function(card){box.appendChild(card);});group.appendChild(box);
          var connector=document.createElement('div');connector.className='connector '+side;connector.setAttribute('aria-hidden','true');group.appendChild(connector);
        });
        rail.appendChild(group);
      });
      scroller.scrollLeft=0;
    }
    buttons.forEach(function(btn){btn.addEventListener('click',function(){apply(btn.dataset.filter);});});
    var next=root.querySelector('#hex-next'),prev=root.querySelector('#hex-prev');
    if(next)next.addEventListener('click',function(){scroller.scrollBy({left:Math.round(scroller.clientWidth*0.8),behavior:'smooth'});});
    if(prev)prev.addEventListener('click',function(){scroller.scrollBy({left:-Math.round(scroller.clientWidth*0.8),behavior:'smooth'});});
    var all=buttons.find(function(b){return b.dataset.filter==='all';});if(all)all.textContent='Todas ('+cards.length+')';
    apply('all');
  }
  if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',init,{once:true});else init();
})();
