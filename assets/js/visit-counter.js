/* V71: set the public GoatCounter site code here; no API keys needed. */
(() => {
  const code = 'nmbb-wiki'; // Public GoatCounter site code
  if (!/^[a-z0-9][a-z0-9-]*$/.test(code) || location.protocol !== 'https:' || !['wiki.ct1jqj.eu', 'nmbb.github.io'].includes(location.hostname)) return;
  const base = `https://${code}.goatcounter.com`;
  const script = document.createElement('script');
  script.async = true;
  script.dataset.goatcounter = base + '/count';
  script.src = 'https://gc.zgo.at/count.js';
  document.head.appendChild(script);
  fetch(base + '/counter/TOTAL.json', {credentials:'omit'})
    .then(r => {if (!r.ok) throw Error('counter unavailable'); return r.json();})
    .then(data => {
      const digits = String(data.count ?? '').replace(/[^0-9]/g, '');
      if (!digits) return;
      document.querySelectorAll('.wiki-visit-counter').forEach(el => {
        el.querySelector('output').textContent = digits.padStart(6,'0');
        el.hidden = false;
      });
    }).catch(() => {});
})();
