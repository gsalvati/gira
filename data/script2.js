let socket;
let reconnectTimer = null;
let heartbeatTimer = null;
const RECONNECT_INTERVAL = 1000;   // tenta reconectar a cada 1s
let isOnline = false;
let pendingCommands = [];          // buffer de comandos quando offline

function initWebSocket() {
    if (socket && (socket.readyState === WebSocket.CONNECTING || socket.readyState === WebSocket.OPEN)) {
        return;
    }

    clearTimeout(reconnectTimer);
    reconnectTimer = null;

    socket = new WebSocket(`ws://${window.location.hostname}:81/`);

    socket.onopen = function(e) {
        console.log("WebSocket conectado");
        // Só conta como online quando o primeiro status chegar de verdade.
        lastMessageAt = 0;
        setOnline(false, t('conn.connecting'));
        startHeartbeat();

        // Envia comandos pendentes que acumularam enquanto offline
        while (pendingCommands.length > 0) {
            const cmd = pendingCommands.shift();
            try { socket.send(JSON.stringify(cmd)); } catch (e) {}
        }
    };

    socket.onmessage = function(event) {
        lastMessageAt = Date.now();
        setOnline(true);
        const data = JSON.parse(event.data);
        updateUI(data);
    };

    socket.onclose = function(event) {
        console.log("WebSocket desconectado");
        setOnline(false);
        scheduleReconnect();
    };

    socket.onerror = function(error) {
        console.log("WebSocket erro: ", error);
        setOnline(false);
        socket.close();
    };
}

// Liveness de verdade: o firmware transmite status a cada 200 ms, então um
// silêncio de mais de LIVENESS_TIMEOUT já significa que ele parou de responder
// — mesmo com o socket ainda dizendo OPEN, que é o caso mais traiçoeiro: a
// página parecia conectada e os cliques sumiam no vazio.
const LIVENESS_TIMEOUT = 2500;
let lastMessageAt = 0;

// Controles que só fazem sentido com o toca-discos respondendo.
const LIVE_CONTROLS = ['motorToggle', 'rpm33', 'rpm45', 'modeManual',
                       'modeAuto', 'liftSlider', 'liftUp', 'liftDown'];

let onlineApplied = null;  // null = nunca aplicado, força a primeira passada
let reasonApplied = null;
// Janela curta em que "Conectando…" é honesto; depois disso é falta de conexão.
const firstAttemptUntil = Date.now() + 2000;

function setOnline(online, reason) {
    const msg = online ? '' : (reason || t('conn.offline'));
    if (onlineApplied === online && reasonApplied === msg) return;
    onlineApplied = online;
    reasonApplied = msg;
    isOnline = online;

    const disp = document.getElementById('angleDisplay');
    if (disp) disp.classList.toggle('offline', !online);

    LIVE_CONTROLS.forEach(id => {
        const el = document.getElementById(id);
        if (!el) return;
        el.classList.toggle('ctl-offline', !online);
        if ('disabled' in el) el.disabled = !online;
    });

    const banner = document.getElementById('connBanner');
    if (banner) banner.textContent = msg;

    if (!online) {
        const span = document.getElementById('tonearmAngleSpan');
        if (span) span.innerText = '--';
    }
}

function startHeartbeat() {
    if (heartbeatTimer) return;
    heartbeatTimer = setInterval(() => {
        const open = socket && socket.readyState === WebSocket.OPEN;
        const fresh = (Date.now() - lastMessageAt) < LIVENESS_TIMEOUT;
        setOnline(open && fresh,
                  Date.now() < firstAttemptUntil ? t('conn.connecting') : undefined);
        // Socket aberto mas mudo: o TCP está de pé e o firmware travou. Fechar
        // força o ciclo de reconexão em vez de ficar preso num socket zumbi.
        if (open && !fresh && (Date.now() - lastMessageAt) > LIVENESS_TIMEOUT * 3) {
            console.log('Socket aberto mas sem dados; reconectando.');
            socket.close();
        }
    }, 500);
}

function scheduleReconnect() {
    if (!reconnectTimer) {
        reconnectTimer = setTimeout(() => {
            reconnectTimer = null;
            initWebSocket();
        }, RECONNECT_INTERVAL);
    }
}

// Reconecta imediatamente ao voltar para a aba (mobile suspend/resume)
document.addEventListener('visibilitychange', () => {
    if (!document.hidden) {
        console.log('Aba voltou ao foco — verificando WebSocket...');
        if (!socket || socket.readyState !== WebSocket.OPEN) {
            initWebSocket();
        }
    }
});

// Também ao retomar conexão de rede (online/offline events)
window.addEventListener('online', () => {
    console.log('Rede online — reconectando...');
    initWebSocket();
});

window.addEventListener('offline', () => {
    console.log('Rede offline');
    if (socket) socket.close();
});

// Fecha limpo ao sair da página
window.addEventListener('beforeunload', () => {
    if (socket) socket.close();
});

function sendCmd(cmdObj) {
    if (socket && socket.readyState === WebSocket.OPEN) {
        socket.send(JSON.stringify(cmdObj));
        return true;
    } else {
        // Sem limite isso vira uma enxurrada de comandos velhos disparados de
        // uma vez quando a conexão voltar.
        if (pendingCommands.length >= 5) pendingCommands.shift();
        pendingCommands.push(cmdObj);
        // Tenta reconectar imediatamente
        initWebSocket();
        return false;
    }
}

function map(val, inMin, inMax, outMin, outMax) {
    return (val - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}

let isManual = false;
let isSpinning = false;
let currentSpeed = 33;

const modeManual = document.getElementById('modeManual');
const modeAuto = document.getElementById('modeAuto');
const motorToggle = document.getElementById('motorToggle');
const toggleKnob = document.getElementById('toggleKnob');
const motorText = document.getElementById('motorText');
const discGroup = document.getElementById('discGroup');
const tonearmGroup = document.getElementById('tonearmGroup');
const rpm33 = document.getElementById('rpm33');
const rpm45 = document.getElementById('rpm45');
const liftSlider = document.getElementById('liftSlider');    
const liftValue = document.getElementById('liftValue');
const liftUp = document.getElementById('liftUp');
const liftDown = document.getElementById('liftDown');
const advancedBtn = document.getElementById('advancedBtn');

function updateUI(data) {
    // Atualiza estado do modo Operação
    if (modeManual && modeAuto && data.manualOp !== undefined) {
        isManual = data.manualOp;
        updateModeVisualState();
    }

    // Atualizar botão de Power (somente se servidor confirmar estado diferente)
    if (motorToggle && toggleKnob && motorText && discGroup && data.motorLigado !== undefined) {
        if (isSpinning !== data.motorLigado) {
            isSpinning = data.motorLigado;
            updateMotorVisualState();
        }
    }

    // Atualizar botões de RPM (somente se servidor confirmar estado diferente)    
    if (rpm33 && rpm45 && data.rpm !== undefined) {
        const serverSpeed = (data.rpm < 40) ? 33 : 45;
        if (currentSpeed !== serverSpeed) {
            currentSpeed = serverSpeed;
            updateRPMVisualState();
        }
    }

    // Mover o tonearm
    if (tonearmGroup && data.tonearmAngle !== undefined) {
        const visualAngle = map(data.tonearmAngle, 173.8, 125.0, 0, 50.2);
        const clamped = Math.max(Math.min(visualAngle, 30), -70);
        tonearmGroup.style.transform = `rotate(${clamped}deg)`;
    }

    // Atualiza o elemento de exibição do ângulo em tempo real
    const tonearmAngleSpan = document.getElementById('tonearmAngleSpan');
    if (tonearmAngleSpan && data.tonearmAngle !== undefined) {
        tonearmAngleSpan.innerText = data.tonearmAngle.toFixed(1);
    }

    // Atualiza posição do servo (apenas se não estiver sendo modificado pelo usuário ativamente)
    if (liftSlider && liftValue && data.servoPos !== undefined && document.activeElement !== liftSlider) {
        liftValue.textContent = data.servoPos+'°';
        liftSlider.value = data.servoPos;
        if (data.liftMax !== undefined) liftSlider.min = Math.min(data.liftMax, data.liftMin);
        if (data.liftMin !== undefined) liftSlider.max = Math.max(data.liftMax, data.liftMin);
    }
}

function toggleMotor() {
    // Feedback visual imediato antes de confirmar do servidor
    isSpinning = !isSpinning;
    updateMotorVisualState();
    
    sendCmd({ cmd: "toggle" });
}

function setOperMode(manual) {
    isManual = manual;
    updateModeVisualState();
    sendCmd({ cmd: "oper", val: manual ? "manual" : "auto" });
}

function setRPM(val) {
    currentSpeed = (val < 40) ? 33 : 45;
    updateRPMVisualState();
    
    sendCmd({ cmd: "rpm", val: val });
}

// Arrastar o slider dispara um evento 'input' por pixel. Enviar todos eles
// entope o WebSocket e faz o ESP32 gastar tempo desserializando JSON em vez de
// tocar o servo. O alvo é enviado no máximo a cada LIFT_SEND_INTERVAL_MS, e o
// último valor sempre é enviado no fim do arrasto para não parar num ângulo
// diferente do que o usuário soltou.
const LIFT_SEND_INTERVAL_MS = 60;
let liftLastSent = 0;
let liftPending = null;
let liftFlushTimer = null;

function flushLift() {
    liftFlushTimer = null;
    if (liftPending === null) return;
    liftLastSent = Date.now();
    sendCmd({ cmd: "servo", val: liftPending });
    liftPending = null;
}

function setLift(val) {
    const angle = parseFloat(val);
    liftValue.textContent = angle + '°';
    liftPending = angle;

    const since = Date.now() - liftLastSent;
    if (since >= LIFT_SEND_INTERVAL_MS) {
        if (liftFlushTimer) { clearTimeout(liftFlushTimer); liftFlushTimer = null; }
        flushLift();
    } else if (!liftFlushTimer) {
        liftFlushTimer = setTimeout(flushLift, LIFT_SEND_INTERVAL_MS - since);
    }
}

function updateMotorVisualState() {
    if (!motorToggle || !toggleKnob || !motorText || !discGroup) return;
    if (isSpinning) {
        motorToggle.style.background = '#2ecc71';
        toggleKnob.style.transform = 'translateX(28px)';
        motorText.textContent = t('motor.turn_off');
        discGroup.classList.add('spinning');
        updateSpinSpeed();
    } else {
        motorToggle.style.background = '#333';
        toggleKnob.style.transform = 'translateX(0)';
        motorText.textContent = t('motor.turn_on');
        discGroup.classList.remove('spinning');
        updateSpinSpeed();
    }
}

function updateModeVisualState() {
    if (!modeManual || !modeAuto) return;
    if (isManual) {
        modeManual.classList.toggle('active', true);
        modeAuto.classList.toggle('active', false);
    } else {
        modeManual.classList.toggle('active', false);
        modeAuto.classList.toggle('active', true);
    }
}

function updateRPMVisualState() {
    if (!rpm33 || !rpm45) return;
    rpm33.classList.toggle('active', currentSpeed < 40);
    rpm45.classList.toggle('active', currentSpeed >= 40);
}

function updateSpinSpeed() {
// Girar o disco conforme RPM

  if (!isSpinning) return;
  const duration = 60 / currentSpeed;
  discGroup.style.animationDuration = `${duration}s`;
}

window.onload = function() {
    setOnline(false, t('conn.connecting'));
    startHeartbeat();
    initWebSocket();
    
    if ('serviceWorker' in navigator) {
        navigator.serviceWorker.register('/sw.js')
        .then(reg => console.log('SW registered'))
        .catch(err => console.log('SW registration failed'));
    }

    // modo de operação
    modeManual.addEventListener('click', () => {
        setOperMode(true);
    });
    modeAuto.addEventListener('click', () => {
        setOperMode(false);
    });

    // controle do motor
    motorToggle.addEventListener('click', () => {
        toggleMotor();
    });
    
    // controle de RPM

    rpm33.addEventListener('click', () => setRPM(33));
    rpm45.addEventListener('click', () => setRPM(45));
    liftSlider.addEventListener('input', () => {
        const angle = parseFloat(liftSlider.value);
        
        setLift(angle);
    });

    // controle do lift
    liftUp.addEventListener('click', () => {
        liftUp.classList.toggle('active', true);
        liftSlider.value = liftSlider.min;
        const angle = parseFloat(liftSlider.value);
        setLift(angle);
        liftUp.classList.toggle('active', false);
    });
    liftDown.addEventListener('click', () => {
        liftUp.classList.toggle('active', true);
        liftSlider.value = liftSlider.max;
        const angle = parseFloat(liftSlider.value);
        setLift(angle);
        liftUp.classList.toggle('active', false);
    });

    // configuração avançada
    advancedBtn.addEventListener('click', () => {
        window.location.href = '/config.html';
    });
}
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

let diagTimer = null;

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
  if (document.getElementById('diagAuto').checked) {
    diagTimer = setInterval(fetchDiag, 1000);
  }
}

function closeDiag() {
  document.getElementById('diagOverlay').hidden = true;
  clearInterval(diagTimer);
  diagTimer = null;
}

window.addEventListener('load', () => {
  const btn = document.getElementById('diagBtn');
  if (!btn) return;

  btn.addEventListener('click', openDiag);
  document.getElementById('diagClose').addEventListener('click', closeDiag);
  document.getElementById('diagRefresh').addEventListener('click', fetchDiag);
  document.getElementById('diagOverlay').addEventListener('click', (e) => {
    if (e.target.id === 'diagOverlay') closeDiag();
  });
  document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && !document.getElementById('diagOverlay').hidden) closeDiag();
  });
  document.getElementById('diagAuto').addEventListener('change', (e) => {
    clearInterval(diagTimer);
    diagTimer = e.target.checked ? setInterval(fetchDiag, 1000) : null;
  });
});
