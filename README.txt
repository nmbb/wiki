V100b — Base v100. Referência à Tang Nano 9K pedida como prenda de Natal no artigo FPGA e na página Sobre. Sem alterações aos temas ou ao layout.

V84 — WebRadio: artigo de 2020 revisitado em Dezembro de 2026, duas fotografias originais e ficheiro Python histórico para download. Nova montagem ESP32-WROVER ainda em preparação. Integração na Electrónica, Biblioteca, menus e pesquisa. Base v83; temas preservados.

V68 — Cronograma indicativo de montagem e testes, Dezembro de 2026 a Abril de 2027, separado da cronologia histórica.

V67 — Cronologia: estado das montagens físicas em secção própria, separado dos ensaios em emulação.

V64 — Novo layout de arquivo: menu global à esquerda, conteúdo central e índice local à direita. Base v63, incluindo integralmente os ficheiros da v62 e os recursos ADAU1701. Oito temas preservados; Default mantém-se. Verificação visual no navegador bloqueada.

V63 — ADAU1701: fotografias originais, fotogramas do vídeo, cinco sketches para download e explicação de bancada.

V62 — Novo artigo ADAU1701, com cronologia dos ensaios e código recuperado de Julho de 2026. Fotografias originais ainda por recuperar.

V61 — Design editorial simplificado em todas as páginas, com a cronologia e os oito temas preservados. Default é o nome apresentado para o tema inicial (identificador interno arquivo).

WIKI TÉCNICA — versão 60 (10-12-2026)

NOVO NA VERSÃO 60
- Índices locais automáticos nos artigos e catálogos com barra lateral e secções.
- Novo artigo Z80-MBC2, ligado ao catálogo, com fotografias e documentação.
- Conteúdo anterior e oito temas preservados; página inicial e timeline mantêm a estrutura própria.

WIKI TÉCNICA — versão 59 (10-12-2026)

NOVO NA VERSÃO 59
- Microcomputadores: uTerm nos projectos futuros, PCB encomendada, terminal VGA/PS/2 para o Z80-MBC2.
- Referência cruzada no cartão Z80-MBC2; documentação e ligação à versão McJohn.
- Base: wiki-v58.zip; grelha e temas preservados.

WIKI TÉCNICA — versão 58 (10-12-2026)

NOVO NA VERSÃO 58
- Microcomputadores: grelha de três colunas com os mesmos intervalos e pontos de quebra de Electrónica e Colecção; cartão único em largura total.
- Base: wiki-v57.zip; conteúdos preservados.

WIKI TÉCNICA — versão 57 (09-12-2026)

NOVO NA VERSÃO 57
- Microcomputadores: contexto pessoal e didáctico das experiências para as aulas.
- Base: wiki-v56.zip; restantes conteúdos preservados.

WIKI TÉCNICA — versão 56 (09-12-2026)

NOVO NA VERSÃO 56
- Microcomputadores: Z80-MBC2, 68k-MBC e V20-MBC por ordem de montagem.
- 8031 / AT89S52 em preparação; Apple I em espera; TMS9995 e CPU de 1 bit como projectos futuros.
- Referência à futura colecção física do museu; pesquisa actualizada.
- Base: wiki-v55.zip; restantes artigos, temas e timeline preservados.

WIKI TÉCNICA — versão 54 (07-12-2026)

NOVO NA VERSÃO 54
- Artigo Part-DB na Eletrónica e Biblioteca, com cinco capturas reais.
- Menus, navegação e pesquisa actualizados.
- Base: arquivo wiki-v53.zip. Temas preservados.

WIKI TÉCNICA — versão 52 (06-12-2026)

NOVO NA VERSÃO 52
- Retro Audio Scope V5.1: áudio real estéreo, cronologia, seis fotografias em simulação e seis com áudio real, tabela e monitor série.
- Fotografia Dual Trace retirada da galeria de simulação; modo mantido no firmware.
- Sem vídeo.

WIKI TÉCNICA — versão 51 (06-12-2026)

NOVO NA VERSÃO 51
- Cronologia do projecto Retro Audio Scope, de Setembro a Dezembro de 2026.
- Mantidos os sete modos fotografados; aquisição de áudio real ainda pendente.

WIKI TÉCNICA — versão 50 (05-12-2026)

NOVO NA VERSÃO 50
- Osciloscópio de áudio retro: sete modos fotografados, simulação funcional e áudio real pendente.
- Artigo integrado em Eletrónica, Biblioteca, menus e pesquisa.
- Extrair o conteúdo na raiz do repositório, preservando a estrutura de pastas.

WIKI TÉCNICA — versão com gerador, temas CRT e pesquisa (17-11-2026)

COMO INSTALAR
1. Extrair o CONTEÚDO deste ZIP na raiz do repositório nmbb/wiki (sem criar pasta wiki/wiki). Substitui todos os .html.
2. Apagar os ficheiros listados em LIMPEZA.txt (CSS e PNG antigos que já não são usados).
3. Fazer commit e push. O site continua em https://nmbb.github.io/wiki/ sem mudar nada nas definições.

COMO EDITAR A PARTIR DE AGORA
- O texto dos artigos está em src/pages/<nome>.html (cabeçalho com título e descrição, depois o conteúdo).
- O menu e a barra lateral estão num só sítio: listas INFRA, SERV e LAB no topo de build.py.
  Para acrescentar um artigo: criar src/pages/novo.html, juntar uma linha à lista certa e correr:
      python3 build.py
  Isto regenera todos os .html, o CSS único (assets/css/site.css), o índice de pesquisa e verifica as ligações.
- Estilos: src/css/. Os temas e componentes novos estão em src/css/theme.css.
- Imagens novas: usar WebP (ou PNG pequeno).

O QUE HÁ DE NOVO
- Temas: Arquivo (o original) e Verde (CRT de fósforo). Botão no menu; a escolha fica guardada no browser.
- Pesquisa em todas as páginas: tecla / ou Ctrl+K. Funciona também offline (abrir index.html).
- "Nesta página" na barra lateral, anterior/seguinte no fim dos artigos, filtro por resultado na timeline.
- Retro-SIMH com o mesmo aspeto dos outros artigos e presente no menu e na barra lateral.
- Imagens de 10,1 MB (PNG) para 1,7 MB (WebP); favicon e pré-visualização ao partilhar.

PUBLICAÇÃO AUTOMÁTICA (opcional)
.github/workflows/pages.yml publica a pasta gerada. Para a usar: Settings > Pages > Source = GitHub Actions
e acrescentar o gatilho push no ficheiro. Enquanto isso não for feito, corre só manualmente.

V65 - Rotacao da segunda fotografia do artigo ADAU1701 para orientacao horizontal.

V66 - Removidas duas fotografias redundantes do artigo ADAU1701.


Versão 68a: demonstração visual do planeamento da bancada com estilo de caderno/apontamentos manuscritos na página da timeline.

V69 — Caderno de bancada com datas indicativas e ideia de experiências autónomas com 8051.

V68c (base: V69, variante experimental V68b): menu superior recuperado; índice local e caderno de bancada mantidos; série SIMPLE acrescentada às ideias futuras. Sem contador de visitas.

V69 (base V68c, 12/12/2026): actualização do estado das montagens, segundo Z80 para oferta e secção de descobertas «Se o dia tivesse 72 horas...». Sem alterações ao menu ou aos temas.

V70 (12/12/2026): dois ATmega32A já disponíveis, terceiro encomendado para reserva e uma SRAM AS6C4008-55PCN a caminho para o 68k-MBC.

V71 — espaçamentos comuns dos artigos e contador opcional GoatCounter.
Para activar: criar conta em https://www.goatcounter.com/, indicar https://nmbb.github.io/wiki/ como site, activar Allow adding visitor counts on your website e preencher const code em assets/js/visit-counter.js com o código público da conta. O contador fica oculto até receber dados reais; não funciona offline. TOTAL é o total do site, não visitantes únicos vitalícios.

V72 — GoatCounter configurado com nmbb-wiki. Activar a opção de contador público nas definições do serviço.

V74 — identidade Laboratório & Museu; contador com legenda Visitas à Wiki. Mantidos identificadores internos dos temas e integração GoatCounter.

V75: rodapé comum nas 46 páginas, incluindo Sobre e Timeline. Contador centrado em grelha de três colunas nos oito temas; disposição vertical até 720 px.

Versão 76: chegada de componentes para duas montagens Z80-MBC2; fotografia original e versão ilustrativa reorganizada com IA.

V77 — 2026-12-13: contraste da coleção no tema Arquivo, domínio personalizado, metadados canónicos e GoatCounter (mesmo código nmbb-wiki; ambos os hosts autorizados no script).

V85 — Ordem dos artigos de eletrónica segundo a sequência de registo na Wiki: Osciloscópio, Part-DB, ADAU1701 e WebRadio. Datas históricas preservadas no conteúdo; registo de dezembro identificado nos artigos recuperados.
