// ===================== MODAL DE DIAGNÓSTICO DO SENSOR =====================
// Autocontido de propósito: injeta o próprio CSS e o próprio markup, e expõe
// só window.giraDiag.open(). Assim as duas interfaces (deck e clássica) usam a
// mesma implementação em vez de manter duas cópias que divergem com o tempo.
//
// Responde a uma pergunta específica: o ESP32 está mesmo lendo o encoder? A
// biblioteca MT6701 devolve 0.0 quando a leitura I2C falha, sem sinalizar erro,
// então "ângulo 0°" e "sensor mudo" eram indistinguíveis pela interface.
(function () {
  const CSS = `
    #diagOverlay { position: fixed; inset: 0; background: rgba(0,0,0,.75);
      display: flex; align-items: center; justify-content: center;
      padding: 16px; z-index: 1000; }
    #diagOverlay[hidden] { display: none !important; }
    #diagModal { background: #16161b; color: #f5f5f7; border-radius: 16px;
      width: 100%; max-width: 520px; max-height: 85vh; overflow-y: auto;
      padding: 20px; box-shadow: 0 20px 60px rgba(0,0,0,.7);
      border: 1px solid hsla(0,0%,100%,.10);
      font-family: 'Inter', system-ui, sans-serif; font-size: 14px; }
    .diag-head { display: flex; align-items: center; justify-content: space-between; margin-bottom: 14px; }
    .diag-head h3 { margin: 0; font-size: .8rem; letter-spacing: 1.5px; color: #a1a1a6; text-transform: uppercase; }
    #diagClose { background: none; border: none; color: #6e6e73; font-size: 1.8rem;
      line-height: 1; cursor: pointer; padding: 0 4px; }
    .diag-verdict { padding: 12px 14px; border-radius: 10px; font-weight: 600; margin-bottom: 14px; line-height: 1.45; }
    .diag-verdict.ok   { background: rgba(46,204,113,.14); color: #3ddc84; border: 1px solid rgba(61,220,132,.35); }
    .diag-verdict.warn { background: rgba(240,180,41,.14); color: #f0b429; border: 1px solid rgba(240,180,41,.35); }
    .diag-verdict.bad  { background: rgba(231,76,60,.14);  color: #e74c3c; border: 1px solid rgba(231,76,60,.35); }
    .diag-row { display: flex; justify-content: space-between; gap: 12px;
      padding: 7px 0; border-bottom: 1px solid hsla(0,0%,100%,.06); font-size: .86rem; }
    .diag-row:last-child { border-bottom: none; }
    .diag-row .k { color: #6e6e73; }
    .diag-row .v { font-family: ui-monospace, Menlo, monospace; text-align: right; word-break: break-all; }
    .diag-row .v.bad { color: #e74c3c; } .diag-row .v.ok { color: #3ddc84; } .diag-row .v.warn { color: #f0b429; }
    .diag-sec { margin-top: 14px; margin-bottom: 4px; font-size: .7rem; letter-spacing: 1.5px; color: #55555a; text-transform: uppercase; }
    .diag-foot { display: flex; align-items: center; justify-content: space-between;
      gap: 12px; margin-top: 18px; font-size: .82rem; color: #6e6e73; flex-wrap: wrap; }
    .diag-foot button { background: #ff6b1f; color: #fff; border: none;
      padding: 9px 20px; border-radius: 10px; font-weight: 600; cursor: pointer; font-family: inherit; }
    .diag-scan { background: #232329 !important; color: #a1a1a6 !important;
      border: 1px solid hsla(0,0%,100%,.12) !important; border-radius: 7px !important;
      padding: 3px 10px !important; font-size: .78rem !important; cursor: pointer; margin-right: 6px; }
  `;

  const MARKUP = `
    <div id="diagOverlay" hidden>
      <div id="diagModal">
        <div class="diag-head">
          <h3>SENSOR MT6701 DO BRAÇO</h3>
          <button id="diagClose" aria-label="Fechar">&times;</button>
        </div>
        <div id="diagVerdict" class="diag-verdict">…</div>
        <div id="diagRows"></div>
        <div class="diag-foot">
          <label><input type="checkbox" id="diagAuto" checked> Atualizar sozinho (1s)</label>
          <button id="diagRefresh">Atualizar</button>
        </div>
      </div>
    </div>`;

  let diagTimer = null;
  // ===================== DIAGNÓSTICO DO SENSOR MT6701 =====================
  // Existe para responder uma pergunta específica: o ESP32 está mesmo lendo o
  // encoder? A biblioteca MT6701 devolve 0.0 quando a leitura I2C falha, sem
  // sinalizar erro, então "ângulo 0°" e "sensor mudo" eram indistinguíveis pela
  // interface. O firmware agora expõe o código de erro do barramento em /diag.
  const WIRE_ERR = {
    0: 'OK',
    1: 'buffer cheio',
    2: 'NACK no endereço — nada respondeu',
    3: 'NACK no dado',
    4: 'erro no barramento',
    5: 'timeout',
    10: 'endereço respondeu mas não veio dado',
  };


  function diagRow(k, v, cls) {
    return '<div class="diag-row"><span class="k">' + k + '</span>' +
           '<span class="v ' + (cls || '') + '">' + v + '</span></div>';
  }

  function renderDiag(d) {
    const verdict = document.getElementById('diagVerdict');
    const rows = document.getElementById('diagRows');

    // O span é a variação do valor bruto nos últimos 2 s. Um sensor que responde
    // no I2C mas está sem ímã (ou longe demais) devolve um valor fixo — é o caso
    // que mais engana, porque a comunicação parece perfeita.
    let cls, msg;
    if (!d.ack) {
      cls = 'bad';
      msg = '✕ Nada responde no endereço 0x' + d.addr.toString(16).toUpperCase() +
            '. Verifique SDA/SCL, o 3V3/GND e os pull-ups.';
    } else if (!d.ok || d.consecErrors > 0) {
      cls = 'bad';
      msg = '✕ O chip responde, mas a leitura falha: ' +
            (WIRE_ERR[d.err] || ('erro ' + d.err));
    } else if (d.span === 0) {
      cls = 'warn';
      msg = '⚠ Comunicação OK, mas o valor não muda há 2 s. Se o braço se moveu ' +
            'nesse tempo, o ímã está ausente, torto ou longe demais do chip.';
    } else {
      cls = 'ok';
      msg = '✓ Sensor comunicando e o valor varia normalmente.';
    }
    verdict.className = 'diag-verdict ' + cls;
    verdict.textContent = msg;

    const errRate = d.reads ? (100 * d.errors / d.reads).toFixed(2) : '0.00';

    let h = '';
    h += '<div class="diag-sec">COMUNICAÇÃO</div>';
    h += diagRow('Endereço I2C', '0x' + d.addr.toString(16).toUpperCase(), '');
    h += diagRow('Responde (ACK)', d.ack ? 'sim' : 'não', d.ack ? 'ok' : 'bad');
    h += diagRow('initializeI2C()', d.initOk ? 'OK' : 'FALHOU', d.initOk ? 'ok' : 'bad');
    h += diagRow('Último erro', WIRE_ERR[d.err] || ('código ' + d.err), d.err ? 'bad' : 'ok');
    h += diagRow('Pinos SDA / SCL', 'GPIO ' + d.sda + ' / GPIO ' + d.scl, '');
    h += diagRow('Varredura do barramento',
                 '<button id="scanBtn" class="diag-scan">varrer</button> ' +
                 '<span id="scanOut">' + (lastScan || '—') + '</span>', '');

    h += '<div class="diag-sec">LEITURA</div>';
    h += diagRow('Valor bruto (0–16383)', d.raw, '');
    h += diagRow('Ângulo cru', d.angleRaw.toFixed(2) + '°', '');
    h += diagRow('Ângulo filtrado', d.angleFiltered.toFixed(2) + '°', '');
    h += diagRow('Variação em 2 s', d.span + ' contagens', d.span === 0 ? 'warn' : '');
    h += diagRow('Leituras / erros', d.reads + ' / ' + d.errors + ' (' + errRate + '%)',
                 d.errors ? 'bad' : 'ok');
    h += diagRow('Falhas seguidas', d.consecErrors, d.consecErrors ? 'bad' : 'ok');
    h += diagRow('Desde a última leitura boa',
                 d.sinceOkMs < 0 ? 'nunca leu' : d.sinceOkMs + ' ms',
                 d.sinceOkMs < 0 || d.sinceOkMs > 1000 ? 'bad' : 'ok');

    // O loop do firmware serve o servidor web, o WebSocket e o sensor. Quando o
    // pior tempo de volta dispara, é isso que aparece como interface travando.
    h += '<div class="diag-sec">SAÚDE DO FIRMWARE</div>';
    h += diagRow('Pior volta do loop', d.loopMaxMs.toFixed(1) + ' ms',
                 d.loopMaxMs > 100 ? 'bad' : (d.loopMaxMs > 30 ? 'warn' : 'ok'));
    h += diagRow('Iterações por segundo', d.loopHz,
                 d.loopHz < 100 ? 'bad' : (d.loopHz < 500 ? 'warn' : 'ok'));
    h += diagRow('Memória livre', (d.heap / 1024).toFixed(1) + ' KB (mínimo ' +
                 (d.heapMin / 1024).toFixed(1) + ' KB)',
                 d.heapMin < 20000 ? 'bad' : (d.heapMin < 40000 ? 'warn' : 'ok'));
    h += diagRow('Clientes WebSocket', d.wsClients + ' de 5',
                 d.wsClients >= 5 ? 'bad' : (d.wsClients >= 4 ? 'warn' : 'ok'));
    h += diagRow('Sinal WiFi', d.rssi + ' dBm',
                 d.rssi < -80 ? 'bad' : (d.rssi < -70 ? 'warn' : 'ok'));

    // Quando "pior volta do loop" dispara, é esta lista que diz qual chamada
    // está segurando. Foi assim que se descobriu que a leitura do sensor com o
    // barramento travado custava 1 segundo por tentativa.
    if (d.phaseMs) {
      const rotulos = { ws: 'WebSocket', http: 'Servidor HTTP', telnet: 'Telnet',
                        ota: 'OTA', broadcast: 'Envio de status',
                        thermal: 'Leitura térmica', sensor: 'Leitura do sensor' };
      h += '<div class="diag-sec">ONDE O LOOP GASTA TEMPO (pior caso)</div>';
      Object.keys(rotulos).forEach(k => {
        const v = d.phaseMs[k];
        if (v === undefined) return;
        h += diagRow(rotulos[k], v.toFixed(2) + ' ms',
                     v > 100 ? 'bad' : (v > 20 ? 'warn' : 'ok'));
      });
    }

    h += '<div class="diag-sec">LIMIARES E ESTADO</div>';
    h += diagRow('Faixa de tocada', d.tonearmMin.toFixed(1) + '° … ' + d.tonearmMax.toFixed(1) + '°', '');
    h += diagRow('Motor ligado', d.motorLigado ? 'sim' : 'não', '');
    h += diagRow('Modo', d.manualOp ? 'manual' : 'automático', '');
    h += diagRow('Fim de disco travado', d.finalDisco ? 'sim' : 'não', d.finalDisco ? 'warn' : '');
    h += diagRow('Uptime', d.uptimeS + ' s', '');

    rows.innerHTML = h;

    const btn = document.getElementById('scanBtn');
    if (btn) btn.addEventListener('click', runScan);
  }

  // A varredura são 126 transações I2C. Com o barramento sadio leva ~60 ms; com
  // ele travado, vários segundos — por isso saiu do /diag periódico e virou uma
  // ação explícita.
  let lastScan = '';
  function runScan() {
    const out = document.getElementById('scanOut');
    if (out) out.textContent = 'varrendo…';
    fetch('/i2cscan', { cache: 'no-store' }).then(r => r.json()).then(d => {
      const achados = d.i2cScan.length
        ? d.i2cScan.map(a => '0x' + a.toString(16).toUpperCase().padStart(2, '0')).join(', ')
        : 'nenhum dispositivo';
      // Varredura interrompida = barramento travado: cada endereço está custando
      // o timeout inteiro em vez de devolver NACK na hora.
      lastScan = achados + ' (' + d.scanMs + ' ms' +
                 (d.aborted ? ', ABORTADA em 0x' + d.scannedUpTo.toString(16).toUpperCase() +
                              ' — barramento travado' : '') + ')';
      const o = document.getElementById('scanOut');
      if (o) { o.textContent = lastScan; o.className = d.i2cScan.length ? '' : 'bad'; }
    }).catch(() => {
      const o = document.getElementById('scanOut');
      if (o) { o.textContent = 'falhou'; o.className = 'bad'; }
    });
  }

  async function fetchDiag() {
    try {
      const r = await fetch('/diag', { cache: 'no-store' });
      renderDiag(await r.json());
    } catch (e) {
      const verdict = document.getElementById('diagVerdict');
      verdict.className = 'diag-verdict bad';
      verdict.textContent = '✕ Sem resposta do toca-discos: ' + e.message;
    }
  }
  function openDiag() {
    document.getElementById('diagOverlay').hidden = false;
    fetchDiag();
    if (document.getElementById('diagAuto').checked) diagTimer = setInterval(fetchDiag, 1000);
  }

  function closeDiag() {
    document.getElementById('diagOverlay').hidden = true;
    clearInterval(diagTimer);
    diagTimer = null;
  }

  function montar() {
    const st = document.createElement('style');
    st.textContent = CSS;
    document.head.appendChild(st);
    document.body.insertAdjacentHTML('beforeend', MARKUP);

    document.getElementById('diagClose').addEventListener('click', closeDiag);
    document.getElementById('diagRefresh').addEventListener('click', fetchDiag);
    document.getElementById('diagOverlay').addEventListener('click', e => {
      if (e.target.id === 'diagOverlay') closeDiag();
    });
    document.addEventListener('keydown', e => {
      if (e.key === 'Escape' && !document.getElementById('diagOverlay').hidden) closeDiag();
    });
    document.getElementById('diagAuto').addEventListener('change', e => {
      clearInterval(diagTimer);
      diagTimer = e.target.checked ? setInterval(fetchDiag, 1000) : null;
    });
  }

  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', montar);
  else montar();

  window.giraDiag = { open: openDiag, close: closeDiag };
})();
