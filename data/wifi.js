// ===================== MODAL DE CONFIGURAÇÃO DE WIFI =====================
// Mesmo padrão do diag.js: autocontido, injeta o próprio CSS e o próprio
// markup, e expõe só window.giraWifi.
//
// Dois pontos de entrada, uma implementação:
//   • giraWifi.open()               — dentro das Configurações, como modal
//   • giraWifi.open({setup: true})  — página /wifi.html na primeira ligada,
//                                     quando o aparelho ainda está em modo AP
//
// No modo setup a modal não fecha: não há botão de fechar, clique no fundo nem
// Escape. O aparelho ainda não tem rede, então não existe "para onde voltar" —
// deixar fechar só daria uma tela vazia sem saída.
(function () {
  const CSS = `
    #wifiOverlay { position: fixed; inset: 0; background: rgba(0,0,0,.78);
      display: flex; align-items: center; justify-content: center;
      padding: 16px; z-index: 1100; }
    #wifiOverlay[hidden] { display: none !important; }
    #wifiModal { background: #16161b; color: #f5f5f7; border-radius: 16px;
      width: 100%; max-width: 440px; max-height: 88vh; overflow-y: auto;
      padding: 22px; box-shadow: 0 20px 60px rgba(0,0,0,.7);
      border: 1px solid hsla(0,0%,100%,.10);
      font-family: 'Inter', system-ui, sans-serif; font-size: 14px; }
    /* Só aparece na primeira configuração, onde a modal É a página inteira e
       não há mais nada na tela para identificar o aparelho. */
    .wf-brand { display: none; font-size: 1.05rem; font-weight: 600;
      letter-spacing: 3px; margin-bottom: 16px; }
    .wf-brand i { color: #ff6b1f; font-style: normal; }
    #wifiModal.setup .wf-brand { display: block; }
    .wf-head { display: flex; align-items: flex-start; justify-content: space-between; gap: 12px; }
    .wf-head h3 { margin: 0 0 4px; font-size: .8rem; letter-spacing: 1.5px;
      color: #a1a1a6; text-transform: uppercase; font-weight: 600; }
    .wf-head p { margin: 0; font-size: .82rem; color: #6e6e73; line-height: 1.5; }
    #wifiClose { background: none; border: none; color: #6e6e73; font-size: 1.8rem;
      line-height: 1; cursor: pointer; padding: 0 2px; flex-shrink: 0; }

    .wf-now { display: flex; align-items: center; gap: 8px; margin: 14px 0 0;
      padding: 10px 12px; border-radius: 10px; background: rgba(61,220,132,.10);
      border: 1px solid rgba(61,220,132,.28); font-size: .84rem; color: #3ddc84; }
    .wf-now b { color: #f5f5f7; font-weight: 600; }

    .wf-bar { display: flex; justify-content: space-between; align-items: center;
      margin: 18px 0 8px; }
    .wf-bar span { font-size: .68rem; letter-spacing: 1.8px; color: #6e6e73; text-transform: uppercase; }
    .wf-refresh { background: none; border: 1px solid hsla(0,0%,100%,.12);
      border-radius: 7px; color: #a1a1a6; font-size: .76rem; padding: 4px 10px;
      cursor: pointer; font-family: inherit; transition: .15s; }
    .wf-refresh:hover:not(:disabled) { border-color: #ff6b1f; color: #ff6b1f; }
    .wf-refresh:disabled { opacity: .45; cursor: default; }

    .wf-list { border: 1px solid hsla(0,0%,100%,.09); border-radius: 12px;
      overflow: hidden; max-height: 226px; overflow-y: auto; }
    .wf-item { display: flex; align-items: center; justify-content: space-between;
      gap: 10px; padding: 11px 13px; background: #101014; cursor: pointer;
      border-bottom: 1px solid hsla(0,0%,100%,.05);
      border-left: 3px solid transparent; transition: background .15s, border-color .15s; }
    .wf-item:last-child { border-bottom: none; }
    .wf-item:hover { background: #1a1a20; }
    .wf-item.sel { background: rgba(255,107,31,.10); border-left-color: #ff6b1f; }
    .wf-name { font-size: .88rem; overflow: hidden; text-overflow: ellipsis;
      white-space: nowrap; flex: 1; }
    .wf-meta { display: flex; align-items: center; gap: 8px; flex-shrink: 0; }
    .wf-lock { font-size: .7rem; color: #6e6e73; }
    .wf-bars { display: flex; gap: 2px; align-items: flex-end; height: 14px; }
    .wf-bars span { width: 4px; border-radius: 1px; display: block; }
    .wf-empty { font-size: .82rem; color: #6e6e73; text-align: center; padding: 18px 14px; }

    .wf-pass { margin-top: 16px; }
    .wf-pass label { display: block; font-size: .68rem; letter-spacing: 1.8px;
      color: #6e6e73; text-transform: uppercase; margin-bottom: 7px; }
    .wf-pass input { width: 100%; background: #101014; border: 1px solid hsla(0,0%,100%,.12);
      border-radius: 10px; color: #f5f5f7; font-size: .95rem; padding: 12px 13px;
      outline: none; font-family: inherit; transition: border-color .2s; }
    .wf-pass input:focus { border-color: #ff6b1f; }
    .wf-pass input:disabled { opacity: .4; }
    .wf-pass.hidden { display: none; }

    .wf-go { width: 100%; margin-top: 16px; background: #ff6b1f; border: none;
      border-radius: 12px; color: #fff; font-size: .9rem; font-weight: 600;
      padding: 14px; cursor: pointer; font-family: inherit; letter-spacing: .4px;
      transition: .15s; }
    .wf-go:hover:not(:disabled) { background: #ff8a3f; }
    .wf-go:disabled { background: #3a2413; color: #7a5636; cursor: not-allowed; }

    #wifiStatus { margin-top: 14px; font-size: .84rem; text-align: center;
      border-radius: 10px; padding: 11px; display: none; line-height: 1.5; }
    #wifiStatus.ok   { display: block; background: rgba(61,220,132,.12); color: #3ddc84; border: 1px solid rgba(61,220,132,.3); }
    #wifiStatus.bad  { display: block; background: rgba(231,76,60,.12);  color: #e74c3c; border: 1px solid rgba(231,76,60,.3); }
    #wifiStatus.info { display: block; background: rgba(255,107,31,.10);  color: #ff8a3f; border: 1px solid rgba(255,107,31,.3); }

    .wf-foot { margin-top: 18px; padding-top: 16px; border-top: 1px solid hsla(0,0%,100%,.07);
      font-size: .76rem; color: #55555a; text-align: center; line-height: 1.6; }
    .wf-foot strong { color: #a1a1a6; font-weight: 600; }

    .wf-spin { display: inline-block; width: 13px; height: 13px;
      border: 2px solid rgba(255,255,255,.3); border-top-color: #fff;
      border-radius: 50%; animation: wfspin .8s linear infinite;
      margin-right: 8px; vertical-align: -2px; }
    @keyframes wfspin { to { transform: rotate(360deg); } }
  `;

  let ssidSel = null;      // rede escolhida
  let abertaSel = false;   // rede sem senha
  let setup = false;       // primeira configuração, em modo AP
  let montado = false;

  const $ = id => document.getElementById(id);

  // Barras de sinal a partir do RSSI, com cor por faixa.
  function barras(rssi) {
    const nivel = rssi >= -50 ? 4 : rssi >= -65 ? 3 : rssi >= -75 ? 2 : 1;
    const cor = nivel >= 3 ? '#3ddc84' : nivel >= 2 ? '#f0b429' : '#e74c3c';
    return '<div class="wf-bars">' + [4, 7, 11, 14].map((h, i) =>
      `<span style="height:${h}px;background:${i < nivel ? cor : '#33333a'}"></span>`).join('') + '</div>';
  }

  function selecionar(el, ssid, aberta) {
    ssidSel = ssid;
    abertaSel = aberta;
    document.querySelectorAll('.wf-item').forEach(i => i.classList.toggle('sel', i === el));
    // Rede aberta não tem senha para digitar — esconder o campo evita a dúvida
    // de "deixo em branco?".
    $('wifiPassWrap').classList.toggle('hidden', aberta);
    if (!aberta) $('wifiPass').focus();
    const st = $('wifiStatus');
    if (st.classList.contains('bad')) st.className = '';
  }

  function desenhar(redes) {
    const lista = $('wifiList');
    if (!redes || !redes.length) {
      lista.innerHTML = `<p class="wf-empty">${t('wifi.scan_none')}</p>`;
      return;
    }
    // Um mesmo SSID aparece várias vezes quando há repetidor; fica o mais forte.
    const melhores = {};
    redes.forEach(n => { if (!melhores[n.ssid] || n.rssi > melhores[n.ssid].rssi) melhores[n.ssid] = n; });

    lista.innerHTML = '';
    Object.values(melhores).sort((a, b) => b.rssi - a.rssi).forEach(net => {
      const item = document.createElement('div');
      item.className = 'wf-item';
      item.innerHTML = `<div class="wf-name"></div><div class="wf-meta">`
        + (net.enc ? '<span class="wf-lock">🔒</span>' : '') + barras(net.rssi) + '</div>';
      item.querySelector('.wf-name').textContent = net.ssid; // nunca via innerHTML
      item.addEventListener('click', () => selecionar(item, net.ssid, !net.enc));
      lista.appendChild(item);
    });
  }

  function varrer() {
    ssidSel = null;
    $('wifiList').innerHTML = `<p class="wf-empty">${t('wifi.scan_loading')}</p>`;
    $('wifiRefresh').disabled = true;
    fetch('/scan_wifi', { cache: 'no-store' })
      .then(r => r.json())
      .then(desenhar)
      .catch(() => {
        $('wifiList').innerHTML =
          `<p class="wf-empty" style="color:#e74c3c">${t('wifi.scan_error')}</p>`;
      })
      .finally(() => { $('wifiRefresh').disabled = false; });
  }

  function salvar() {
    const st = $('wifiStatus'), btn = $('wifiGo');
    if (!ssidSel) {
      st.className = 'bad';
      st.textContent = t('wifi.select_first');
      return;
    }
    const senha = abertaSel ? '' : $('wifiPass').value;

    btn.disabled = true;
    btn.innerHTML = '<span class="wf-spin"></span>' + t('wifi.btn_saving');
    st.className = 'info';
    st.textContent = t('wifi.info');

    const url = '/save_wifi?ssid=' + encodeURIComponent(ssidSel) +
                '&pass=' + encodeURIComponent(senha);
    // O firmware responde e reinicia em seguida, então a conexão cai no meio.
    // Falha de rede aqui é o comportamento esperado, não erro.
    fetch(url).catch(() => {}).finally(() => {
      st.className = 'ok';
      st.innerHTML = t('wifi.saved');
      btn.disabled = false;
      btn.textContent = t('wifi.btn_connect');
    });
  }

  // Mostra a rede atual quando o firmware informa (campo "ssid" do /diag).
  // Se não vier, a linha some — assim a interface funciona com firmware antigo.
  function redeAtual() {
    fetch('/diag', { cache: 'no-store' }).then(r => r.json()).then(d => {
      if (!d.ssid) return;
      const el = $('wifiNow');
      el.innerHTML = '';
      el.append(document.createTextNode('✓ '), Object.assign(document.createElement('b'), { textContent: d.ssid }));
      if (d.rssi !== undefined) el.append(document.createTextNode(`  ·  ${d.rssi} dBm`));
      el.style.display = 'flex';
    }).catch(() => {});
  }

  function aoTeclar(e) {
    if ($('wifiOverlay').hidden) return;
    if (e.key === 'Enter') salvar();
    if (e.key === 'Escape' && !setup) fechar();
  }

  function montar() {
    const st = document.createElement('style');
    st.textContent = CSS;
    document.head.appendChild(st);

    const div = document.createElement('div');
    div.id = 'wifiOverlay';
    div.hidden = true;
    div.innerHTML = `
      <div id="wifiModal">
        <div class="wf-brand">G<i>·</i>I<i>·</i>R<i>·</i>A</div>
        <div class="wf-head">
          <div>
            <h3>${t('wifi.heading')}</h3>
            <p>${t('wifi.subtitle')}</p>
          </div>
          <button id="wifiClose" aria-label="Fechar">&times;</button>
        </div>

        <div class="wf-now" id="wifiNow" style="display:none"></div>

        <div class="wf-bar">
          <span>${t('wifi.networks')}</span>
          <button class="wf-refresh" id="wifiRefresh">${t('wifi.scan_refresh')}</button>
        </div>
        <div class="wf-list" id="wifiList"></div>

        <div class="wf-pass" id="wifiPassWrap">
          <label for="wifiPass">${t('wifi.pass_label')}</label>
          <input type="password" id="wifiPass" placeholder="${t('wifi.pass_ph')}">
        </div>

        <button class="wf-go" id="wifiGo">${t('wifi.btn_connect')}</button>
        <div id="wifiStatus"></div>
        <div class="wf-foot">${t('wifi.footer')}</div>
      </div>`;
    document.body.appendChild(div);

    $('wifiClose').addEventListener('click', fechar);
    $('wifiRefresh').addEventListener('click', varrer);
    $('wifiGo').addEventListener('click', salvar);
    div.addEventListener('click', e => { if (e.target.id === 'wifiOverlay' && !setup) fechar(); });
    document.addEventListener('keydown', aoTeclar);
    montado = true;
  }

  function abrir(opts) {
    setup = !!(opts && opts.setup);
    if (!montado) montar();
    $('wifiClose').style.display = setup ? 'none' : '';
    $('wifiModal').classList.toggle('setup', setup);
    $('wifiOverlay').hidden = false;
    $('wifiStatus').className = '';
    $('wifiPass').value = '';
    $('wifiPassWrap').classList.remove('hidden');
    varrer();
    if (!setup) redeAtual();
  }

  function fechar() {
    if (setup) return;
    $('wifiOverlay').hidden = true;
  }

  window.giraWifi = { open: abrir, close: fechar };
})();
