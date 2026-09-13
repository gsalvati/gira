const translations = {
  en: {
    // index.html
    'motor.section':       'MOTOR & ROTATION',
    'motor.turn_on':       'TURN ON MOTOR',
    'motor.turn_off':      'TURN OFF MOTOR',
    'motor.turn_off_hint': 'TURN OFF MOTOR',
    'mode.label':          'OPERATION MODE',
    'mode.manual':         'MANUAL',
    'mode.auto':           'AUTOMATIC',
    'lift.section':        'LIFT CONTROL',
    'lift.position':       'Current position:',
    'btn.advanced':        '⚙️ ADVANCED SETTINGS',
    // config.html - redesign
    'config.subtitle':      'Settings',
    'lift.hint2':           'The two positions the servo moves the arm lift between.',
    'lift.raised2':         'Arm raised',
    'lift.raised_desc':     'Resting position, stylus off the record.',
    'lift.lowered2':        'Arm lowered',
    'lift.lowered_desc':    'Playing position, stylus in the groove.',
    'tonearm.hint2':        'Angles read from the MT6701 sensor that start and stop the platter automatically.',
    'tonearm.max2':         'Rest / lifted',
    'tonearm.max_desc':     'Above this angle the arm counts as parked and the motor stops.',
    'tonearm.min2':         'End of record',
    'tonearm.min_desc':     'Below this angle the record is over: the arm lifts and the motor stops.',
    'timing.hint2':         'How long each automatic movement takes.',
    'timing.debounce2':     'Start delay',
    'timing.debounce_desc': 'How long the arm must stay over the record before the platter starts. Avoids starting while you are still positioning it.',
    'timing.fall2':         'Lowering time',
    'timing.fall_desc':     'How long the stylus takes to reach the record. Slower is gentler on the tip.',
    'timing.rise2':         'Lifting time',
    'timing.rise_desc':     'How long the arm takes to lift at the end. The platter only stops after this.',
    'files.hint':           "Files served by the turntable's web interface.",
    'net.title':            'Network',
    'net.hint':             'Changing the network restarts the turntable.',
    'warn.lift':            '"Arm raised" must be a smaller angle than "Arm lowered".',
    'warn.arm':             '"End of record" must be a smaller angle than "Rest / lifted".',
    'scale.lift':           'Lift travel: {a}° → {b}°, a {d}° sweep.',
    'scale.arm':            'The platter runs while the arm reads between {a}° and {b}°.',
    'scale.now':            'Now: {v}°',
    'status.invalid':       'Fix the highlighted values before saving.',
    'status.unsaved':       'Unsaved changes',
    'status.saving':        'Saving…',
    'status.offline':       'No response from the turntable.',

    'btn.diag':            '🔍 SENSOR DIAGNOSTICS',
    'conn.offline':        'Not connected to the turntable — controls disabled',
    'conn.connecting':     'Connecting…',
    'btn.deck':            '💿 DECK VIEW',
    'wifi.setup_hint':     'Initial setup',
    'deck.lift':           'Cue',
    'deck.playing':        'Playing',
    'deck.stopped':        'Stopped',
    'deck.classic':        'Classic view',
    'deck.settings':       'Settings',
    'diag.title':          'MT6701 TONEARM SENSOR',
    'diag.auto':           'Auto-refresh (1s)',
    'diag.refresh':        'Refresh',

    // config.html - tabs
    'tab.lift':     'Lift',
    'tab.tonearm':  'Tonearm',
    'tab.timing':   'Timing',
    'tab.files':    'Files',
    'tab.showall':  'Show All',

    // config.html - lift section
    'lift.title':   'Lift (Servo)',
    'lift.hint':    'Use the slider to adjust visually; fine-tune with the number field.',
    'lift.raised':  'Raised (liftMax):',
    'lift.lowered': 'Lowered (liftMin):',

    // config.html - tonearm section
    'tonearm.title': 'Tonearm',
    'tonearm.hint':  'Set the angle limits that control motor on/off.',
    'tonearm.max':   'Max angle (vertical):',
    'tonearm.min':   'Min angle (center):',

    // config.html - timing section
    'timing.title':    'Timing & Debounce',
    'timing.hint':     'Timing controls that affect automatic behavior.',
    'timing.debounce': 'Debounce (s):',
    'timing.rise':     'Rise time (ms):',
    'timing.fall':     'Fall time (ms):',

    // config.html - files section
    'files.title':        'File Manager (LittleFS)',
    'files.loading':      'Loading files...',
    'files.upload_btn':   'UPLOAD FILE',
    'files.none':         'No files found.',
    'files.error':        'Error loading files.',
    'files.uploading':    'Uploading...',
    'files.uploaded':     'Uploaded successfully!',
    'files.upload_error': 'Upload error.',

    // config.html - buttons & heading
    'config.heading': 'Settings - GIRA',
    'btn.save':  'SAVE SETTINGS',
    'btn.back':  'BACK',
    'btn.wifi':  '⚙️ CHANGE WIFI NETWORK',

    // language switcher
    'lang.label': 'Language',

    // wifi.html - scan
    'wifi.networks':      'Available Networks',
    'wifi.scan_refresh':  '↻ Refresh',
    'wifi.scan_loading':  'Scanning networks...',
    'wifi.scan_error':    'Scan failed. Try again.',
    'wifi.scan_none':     'No networks found.',
    'wifi.select_first':  '⚠️ Please select a network.',

    // wifi.html
    'wifi.heading':     'WiFi Configuration',
    'wifi.subtitle':    'Connect the Record Player to your home network.<br>After saving, the device will restart.',
    'wifi.ssid_label':  'Network Name (SSID)',
    'wifi.ssid_ph':     'E.g.: MyNetwork',
    'wifi.pass_label':  'Network Password',
    'wifi.pass_ph':     'WiFi Password',
    'wifi.btn_connect': 'CONNECT AND SAVE',
    'wifi.btn_saving':  'Saving...',
    'wifi.no_ssid':     '⚠️ Please enter the network name (SSID).',
    'wifi.info':        '⏳ Saving credentials and restarting...',
    'wifi.saved':       '✅ Saved! The Record Player is restarting.<br>Reconnect to your WiFi and access <strong>http://gira.local</strong>',
    'wifi.footer':      'After saving, the device will try to connect to the given network.<br>Reconnect your device to your regular WiFi and access<br><strong>http://gira.local</strong>',
  },

  pt: {
    'motor.section':       'MOTOR & ROTAÇÃO',
    'motor.turn_on':       'LIGAR MOTOR',
    'motor.turn_off':      'DESLIGAR MOTOR',
    'motor.turn_off_hint': 'DESLIGAR MOTOR',
    'mode.label':          'MODO DE FUNCIONAMENTO',
    'mode.manual':         'MANUAL',
    'mode.auto':           'AUTOMÁTICO',
    'lift.section':        'CONTROLE DO LIFT',
    'lift.position':       'Posição atual:',
    'btn.advanced':        '⚙️ CONFIGURAÇÕES AVANÇADAS',
    // config.html - redesign
    'config.subtitle':      'Configurações',
    'lift.hint2':           'As duas posições entre as quais o servo move o lift do braço.',
    'lift.raised2':         'Braço levantado',
    'lift.raised_desc':     'Posição de descanso, agulha fora do disco.',
    'lift.lowered2':        'Braço abaixado',
    'lift.lowered_desc':    'Posição de tocada, agulha no sulco.',
    'tonearm.hint2':        'Ângulos lidos pelo sensor MT6701 que ligam e desligam o prato automaticamente.',
    'tonearm.max2':         'Descanso / levantado',
    'tonearm.max_desc':     'Acima deste ângulo o braço conta como guardado e o motor para.',
    'tonearm.min2':         'Fim do disco',
    'tonearm.min_desc':     'Abaixo deste ângulo o disco acabou: o braço sobe e o motor para.',
    'timing.hint2':         'Quanto tempo leva cada movimento automático.',
    'timing.debounce2':     'Atraso para iniciar',
    'timing.debounce_desc': 'Quanto tempo o braço precisa ficar sobre o disco antes do prato girar. Evita ligar enquanto você ainda está posicionando.',
    'timing.fall2':         'Tempo de descida',
    'timing.fall_desc':     'Quanto tempo a agulha leva até encostar no disco. Mais devagar é mais gentil com a ponta.',
    'timing.rise2':         'Tempo de subida',
    'timing.rise_desc':     'Quanto tempo o braço leva para subir no fim. O prato só para depois disso.',
    'files.hint':           'Arquivos servidos pela interface web do toca-discos.',
    'net.title':            'Rede',
    'net.hint':             'Trocar de rede reinicia o toca-discos.',
    'warn.lift':            '"Braço levantado" precisa ser um ângulo menor que "Braço abaixado".',
    'warn.arm':             '"Fim do disco" precisa ser um ângulo menor que "Descanso / levantado".',
    'scale.lift':           'Curso do lift: {a}° → {b}°, um percurso de {d}°.',
    'scale.arm':            'O prato gira enquanto o braço estiver entre {a}° e {b}°.',
    'scale.now':            'Agora: {v}°',
    'status.invalid':       'Corrija os valores destacados antes de salvar.',
    'status.unsaved':       'Alterações não salvas',
    'status.saving':        'Salvando…',
    'status.offline':       'Sem resposta do toca-discos.',

    'btn.diag':            '🔍 DIAGNÓSTICO DO SENSOR',
    'conn.offline':        'Sem conexão com o toca-discos — comandos desabilitados',
    'conn.connecting':     'Conectando…',
    'btn.deck':            '💿 VISUAL DECK',
    'wifi.setup_hint':     'Primeira configuração',
    'deck.lift':           'Cue',
    'deck.playing':        'Tocando',
    'deck.stopped':        'Parado',
    'deck.classic':        'Visual clássico',
    'deck.settings':       'Configurações',
    'diag.title':          'SENSOR MT6701 DO BRAÇO',
    'diag.auto':           'Atualizar sozinho (1s)',
    'diag.refresh':        'Atualizar',
    'tab.lift':    'Lift',
    'tab.tonearm': 'Braço',
    'tab.timing':  'Tempos',
    'tab.files':   'Arquivos',
    'tab.showall': 'Mostrar Tudo',
    'lift.title':   'Lift (Servo)',
    'lift.hint':    'Use o slider para ajustar visualmente; ajuste fino com o campo numérico.',
    'lift.raised':  'Levantado (liftMax):',
    'lift.lowered': 'Baixado (liftMin):',
    'tonearm.title': 'Braço (Tonearm)',
    'tonearm.hint':  'Defina os limites de ângulo que controlam ligar/desligar o motor.',
    'tonearm.max':   'Ângulo Máx (vertical):',
    'tonearm.min':   'Ângulo Mín (centro):',
    'timing.title':    'Tempos & Debounce',
    'timing.hint':     'Controles de temporização que afetam o comportamento automático.',
    'timing.debounce': 'Debounce (s):',
    'timing.rise':     'Tempo de subida (ms):',
    'timing.fall':     'Tempo de descida (ms):',
    'files.title':        'Gerenciador de Arquivos (LittleFS)',
    'files.loading':      'Carregando arquivos...',
    'files.upload_btn':   'ENVIAR ARQUIVO',
    'files.none':         'Nenhum arquivo encontrado.',
    'files.error':        'Erro ao carregar arquivos.',
    'files.uploading':    'Enviando...',
    'files.uploaded':     'Enviado com sucesso!',
    'files.upload_error': 'Erro ao enviar.',
    'config.heading': 'Configurações - GIRA',
    'btn.save': 'SALVAR CONFIGURAÇÕES',
    'btn.back': 'VOLTAR',
    'btn.wifi': '⚙️ ALTERAR REDE WIFI',
    'lang.label': 'Idioma',

    'wifi.networks':      'Redes Disponíveis',
    'wifi.scan_refresh':  '↻ Atualizar',
    'wifi.scan_loading':  'Buscando redes...',
    'wifi.scan_error':    'Falha no scan. Tente novamente.',
    'wifi.scan_none':     'Nenhuma rede encontrada.',
    'wifi.select_first':  '⚠️ Por favor selecione uma rede.',
    'wifi.heading':     'Configuração WiFi',
    'wifi.subtitle':    'Conecte o Toca-Discos à sua rede doméstica.<br>Após salvar, o dispositivo irá reiniciar.',
    'wifi.ssid_label':  'Nome da Rede (SSID)',
    'wifi.ssid_ph':     'Ex: MinhaRede',
    'wifi.pass_label':  'Senha da Rede',
    'wifi.pass_ph':     'Senha do WiFi',
    'wifi.btn_connect': 'CONECTAR E SALVAR',
    'wifi.btn_saving':  'Salvando...',
    'wifi.no_ssid':     '⚠️ Por favor informe o nome da rede (SSID).',
    'wifi.info':        '⏳ Salvando credenciais e reiniciando...',
    'wifi.saved':       '✅ Salvo! O Toca-Discos está reiniciando.<br>Reconecte à sua rede WiFi e acesse <strong>http://gira.local</strong>',
    'wifi.footer':      'Após salvar, o aparelho tentará conectar à rede informada.<br>Reconecte seu dispositivo à sua rede WiFi normal e acesse<br><strong>http://gira.local</strong>',
  },

  es: {
    'motor.section':       'MOTOR & ROTACIÓN',
    'motor.turn_on':       'ENCENDER MOTOR',
    'motor.turn_off':      'APAGAR MOTOR',
    'motor.turn_off_hint': 'APAGAR MOTOR',
    'mode.label':          'MODO DE OPERACIÓN',
    'mode.manual':         'MANUAL',
    'mode.auto':           'AUTOMÁTICO',
    'lift.section':        'CONTROL DEL LIFT',
    'lift.position':       'Posición actual:',
    'btn.advanced':        '⚙️ AJUSTES AVANZADOS',
    // config.html - redesign
    'config.subtitle':      'Ajustes',
    'lift.hint2':           'Las dos posiciones entre las que el servo mueve el lift del brazo.',
    'lift.raised2':         'Brazo levantado',
    'lift.raised_desc':     'Posición de reposo, aguja fuera del disco.',
    'lift.lowered2':        'Brazo bajado',
    'lift.lowered_desc':    'Posición de reproducción, aguja en el surco.',
    'tonearm.hint2':        'Ángulos leídos por el sensor MT6701 que arrancan y detienen el plato automáticamente.',
    'tonearm.max2':         'Reposo / levantado',
    'tonearm.max_desc':     'Por encima de este ángulo el brazo cuenta como guardado y el motor se detiene.',
    'tonearm.min2':         'Fin del disco',
    'tonearm.min_desc':     'Por debajo de este ángulo el disco terminó: el brazo sube y el motor se detiene.',
    'timing.hint2':         'Cuánto tarda cada movimiento automático.',
    'timing.debounce2':     'Retardo de arranque',
    'timing.debounce_desc': 'Cuánto debe permanecer el brazo sobre el disco antes de que arranque el plato. Evita arrancar mientras aún lo estás colocando.',
    'timing.fall2':         'Tiempo de bajada',
    'timing.fall_desc':     'Cuánto tarda la aguja en llegar al disco. Más lento es más suave para la punta.',
    'timing.rise2':         'Tiempo de subida',
    'timing.rise_desc':     'Cuánto tarda el brazo en subir al final. El plato solo se detiene después de esto.',
    'files.hint':           'Archivos servidos por la interfaz web del tocadiscos.',
    'net.title':            'Red',
    'net.hint':             'Cambiar de red reinicia el tocadiscos.',
    'warn.lift':            '"Brazo levantado" debe ser un ángulo menor que "Brazo bajado".',
    'warn.arm':             '"Fin del disco" debe ser un ángulo menor que "Reposo / levantado".',
    'scale.lift':           'Recorrido del lift: {a}° → {b}°, un trayecto de {d}°.',
    'scale.arm':            'El plato gira mientras el brazo esté entre {a}° y {b}°.',
    'scale.now':            'Ahora: {v}°',
    'status.invalid':       'Corrige los valores marcados antes de guardar.',
    'status.unsaved':       'Cambios sin guardar',
    'status.saving':        'Guardando…',
    'status.offline':       'Sin respuesta del tocadiscos.',

    'btn.diag':            '🔍 DIAGNÓSTICO DEL SENSOR',
    'conn.offline':        'Sin conexión con el tocadiscos — controles deshabilitados',
    'conn.connecting':     'Conectando…',
    'btn.deck':            '💿 VISTA DECK',
    'wifi.setup_hint':     'Configuración inicial',
    'deck.lift':           'Cue',
    'deck.playing':        'Reproduciendo',
    'deck.stopped':        'Detenido',
    'deck.classic':        'Vista clásica',
    'deck.settings':       'Ajustes',
    'diag.title':          'SENSOR MT6701 DEL BRAZO',
    'diag.auto':           'Actualizar solo (1s)',
    'diag.refresh':        'Actualizar',
    'tab.lift':    'Lift',
    'tab.tonearm': 'Brazo',
    'tab.timing':  'Tiempos',
    'tab.files':   'Archivos',
    'tab.showall': 'Mostrar Todo',
    'lift.title':   'Lift (Servo)',
    'lift.hint':    'Use el control deslizante para ajustar visualmente; ajuste fino con el campo numérico.',
    'lift.raised':  'Levantado (liftMax):',
    'lift.lowered': 'Bajado (liftMin):',
    'tonearm.title': 'Brazo (Tonearm)',
    'tonearm.hint':  'Defina los límites de ángulo que controlan encender/apagar el motor.',
    'tonearm.max':   'Ángulo Máx (vertical):',
    'tonearm.min':   'Ángulo Mín (centro):',
    'timing.title':    'Tiempos & Debounce',
    'timing.hint':     'Controles de temporización que afectan el comportamiento automático.',
    'timing.debounce': 'Debounce (s):',
    'timing.rise':     'Tiempo de subida (ms):',
    'timing.fall':     'Tiempo de bajada (ms):',
    'files.title':        'Gestor de Archivos (LittleFS)',
    'files.loading':      'Cargando archivos...',
    'files.upload_btn':   'SUBIR ARCHIVO',
    'files.none':         'No se encontraron archivos.',
    'files.error':        'Error al cargar archivos.',
    'files.uploading':    'Subiendo...',
    'files.uploaded':     '¡Subido con éxito!',
    'files.upload_error': 'Error al subir.',
    'config.heading': 'Configuración - GIRA',
    'btn.save': 'GUARDAR AJUSTES',
    'btn.back': 'VOLVER',
    'btn.wifi': '⚙️ CAMBIAR RED WIFI',
    'lang.label': 'Idioma',
    'wifi.networks':      'Redes Disponibles',
    'wifi.scan_refresh':  '↻ Actualizar',
    'wifi.scan_loading':  'Buscando redes...',
    'wifi.scan_error':    'Error en el scan. Intente de nuevo.',
    'wifi.scan_none':     'No se encontraron redes.',
    'wifi.select_first':  '⚠️ Por favor seleccione una red.',
    'wifi.heading':     'Configuración WiFi',
    'wifi.subtitle':    'Conecte el Toca-Discos a su red doméstica.<br>Tras guardar, el dispositivo se reiniciará.',
    'wifi.ssid_label':  'Nombre de Red (SSID)',
    'wifi.ssid_ph':     'Ej: MiRed',
    'wifi.pass_label':  'Contraseña de Red',
    'wifi.pass_ph':     'Contraseña WiFi',
    'wifi.btn_connect': 'CONECTAR Y GUARDAR',
    'wifi.btn_saving':  'Guardando...',
    'wifi.no_ssid':     '⚠️ Por favor ingrese el nombre de la red (SSID).',
    'wifi.info':        '⏳ Guardando credenciales y reiniciando...',
    'wifi.saved':       '✅ ¡Guardado! El Toca-Discos está reiniciando.<br>Reconéctese a su WiFi y acceda a <strong>http://gira.local</strong>',
    'wifi.footer':      'Tras guardar, el dispositivo intentará conectarse a la red indicada.<br>Reconecte su dispositivo a su WiFi habitual y acceda a<br><strong>http://gira.local</strong>',
  },
};

function getLang() {
  return localStorage.getItem('gira_lang') || 'en';
}

function setLang(lang) {
  localStorage.setItem('gira_lang', lang);
  applyTranslations(lang);
  updateLangButtons(lang);
}

function t(key, params) {
  const lang = getLang();
  let s = (translations[lang] && translations[lang][key] !== undefined)
    ? translations[lang][key]
    : (translations['en'][key] !== undefined ? translations['en'][key] : key);
  if (params) s = s.replace(/\{(\w+)\}/g, (m, k) => params[k] !== undefined ? params[k] : m);
  return s;
}

function applyTranslations(lang) {
  const tr = translations[lang] || translations['en'];
  document.querySelectorAll('[data-i18n]').forEach(el => {
    const key = el.dataset.i18n;
    if (tr[key] !== undefined) el.textContent = tr[key];
  });
  document.querySelectorAll('[data-i18n-html]').forEach(el => {
    const key = el.dataset.i18nHtml;
    if (tr[key] !== undefined) el.innerHTML = tr[key];
  });
  document.querySelectorAll('[data-i18n-placeholder]').forEach(el => {
    const key = el.dataset.i18nPlaceholder;
    if (tr[key] !== undefined) el.placeholder = tr[key];
  });
  const titleEl = document.querySelector('title[data-i18n]');
  if (titleEl && tr[titleEl.dataset.i18n]) document.title = tr[titleEl.dataset.i18n];
  if (document.documentElement) document.documentElement.lang = lang;
}

function updateLangButtons(lang) {
  document.querySelectorAll('.lang-btn').forEach(btn => {
    const active = btn.dataset.lang === lang;
    btn.style.opacity     = active ? '1' : '0.4';
    btn.style.fontWeight  = active ? '700' : '400';
    btn.style.borderColor = active ? '#ff6b1f' : '#333';
    btn.style.color       = active ? '#ff6b1f' : '#aaa';
  });
}

document.addEventListener('DOMContentLoaded', function () {
  const lang = getLang();
  applyTranslations(lang);
  updateLangButtons(lang);
});
