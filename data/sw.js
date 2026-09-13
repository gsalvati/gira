// Service worker do GIRA.
//
// A versão anterior era cache-first com nome de cache fixo: `caches.match()`
// devolvia a cópia guardada e NUNCA revalidava. Na prática o navegador ficava
// preso na interface antiga para sempre, mesmo depois de subir um filesystem
// novo — firmware novo rodando contra JS velho, que é a pior combinação
// possível para diagnosticar. Agora é rede-primeiro: o toca-discos está na
// mesma rede local e responde em milissegundos, então não há por que preferir
// o cache. O cache virou plano B, para quando o aparelho está fora do ar.
//
// Ao mexer nos arquivos de /data, suba o número do CACHE_NAME.
const CACHE_NAME = 'gira-v11';

const SHELL = [
  '/',
  '/index.html',
  '/classic.html',
  '/config.html',
  '/wifi.html',
  '/style2.css',
  '/script2.js',
  '/i18n.js',
  '/diag.js',
  '/wifi.js',
  '/manifest.json',
  '/icon-192.png',
  '/icon-512.png',
  '/icon-maskable-512.png',
  '/apple-touch-icon.png'
];

// Estado vivo do aparelho: nunca pode sair do cache.
const NEVER_CACHE = [
  '/get_config', '/salvar', '/diag', '/i2cscan',
  '/list', '/upload', '/scan_wifi', '/save_wifi'
];

const NETWORK_TIMEOUT_MS = 3000;

self.addEventListener('install', event => {
  // Não espera todas as abas fecharem para valer.
  self.skipWaiting();
  event.waitUntil(
    caches.open(CACHE_NAME)
      .then(cache => cache.addAll(SHELL))
      .catch(() => {}) // um arquivo ausente não pode impedir a instalação
  );
});

self.addEventListener('activate', event => {
  event.waitUntil(
    caches.keys()
      .then(names => Promise.all(
        names.filter(n => n !== CACHE_NAME).map(n => caches.delete(n))
      ))
      .then(() => self.clients.claim())
  );
});

// Rede primeiro, cache como reserva, com teto de tempo para o caso do
// toca-discos estar desligado (aí um fetch pendurado seguraria a página).
function networkFirst(request) {
  return new Promise(resolve => {
    let settled = false;
    const finish = res => { if (!settled) { settled = true; resolve(res); } };

    const timer = setTimeout(() => {
      caches.match(request).then(cached => { if (cached) finish(cached); });
    }, NETWORK_TIMEOUT_MS);

    fetch(request).then(res => {
      clearTimeout(timer);
      if (res && res.ok) {
        const copy = res.clone();
        caches.open(CACHE_NAME).then(c => c.put(request, copy)).catch(() => {});
      }
      finish(res);
    }).catch(() => {
      clearTimeout(timer);
      caches.match(request).then(cached => finish(cached || Response.error()));
    });
  });
}

self.addEventListener('fetch', event => {
  const request = event.request;
  if (request.method !== 'GET') return;

  const url = new URL(request.url);
  if (url.origin !== self.location.origin) return;
  if (NEVER_CACHE.some(p => url.pathname.startsWith(p))) return;

  event.respondWith(networkFirst(request));
});
