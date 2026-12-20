# Wiki técnica — Laboratório & Museu

Site estático gerado por `build.py` (só biblioteca standard do Python).

- Texto dos artigos: `src/pages/<nome>.html` (cabeçalho com título e descrição, depois o conteúdo).
- Menus e barras laterais: listas `INFRA`, `SERV`, `CASOS`, `LAB`, `ELET` e `THEMES` no topo de `build.py`.
- Estilos: `src/css/` (base em `site-base.css`, temas em `themes/`, páginas em `extra/`).
- Data mostrada como "atualizado": `src/updated.txt` (AAAA-MM-DD).
- Depois de editar: `python3 build.py` regenera os `.html`, o CSS, o índice de pesquisa, `sitemap.xml`, `robots.txt` e `404.html`, e verifica as ligações.
- `python3 tools/purge_css.py <pasta-gerada> src/css/site-base.css src/css/extra/*.css src/css/themes/*.css --write` remove regras de classes que já não existem nas páginas (correr depois de apagar conteúdo).
- Histórico de versões: `docs/CHANGELOG.txt`.
