// Nestalis's service worker: the page opens without the internet once it has been opened, and it
// is "cross-origin isolated" (the nesting uses every core) also on servers that cannot send those
// two headers themselves, such as GitHub Pages.
'use strict';
const CACHE = 'nestalis-ui-1';

self.addEventListener('install', (e) => {
  e.waitUntil(caches.open(CACHE).then((c) => c.addAll(['./', 'manifest.webmanifest'])).then(() => self.skipWaiting()));
});

self.addEventListener('activate', (e) => {
  e.waitUntil(
    caches
      .keys()
      .then((keys) => Promise.all(keys.filter((k) => k.startsWith('nestalis-ui-') && k !== CACHE).map((k) => caches.delete(k))))
      .then(() => self.clients.claim()),
  );
});

function isolated(response) {
  if (!response || response.status === 0 || response.type === 'opaque') return response;
  const headers = new Headers(response.headers);
  headers.set('Cross-Origin-Opener-Policy', 'same-origin');
  headers.set('Cross-Origin-Embedder-Policy', 'require-corp');
  headers.set('Cross-Origin-Resource-Policy', 'same-origin');
  return new Response(response.body, { status: response.status, statusText: response.statusText, headers });
}

self.addEventListener('fetch', (e) => {
  const req = e.request;
  const url = new URL(req.url);
  if (req.method !== 'GET' || url.origin !== self.location.origin) return;
  if (req.cache === 'only-if-cached' && req.mode !== 'same-origin') return;
  // The classic version has its own service worker.
  if (url.pathname.includes('/clasico/')) return;
  if (req.mode === 'navigate') {
    // The page: the newest from the server, or the one kept when there is no connection.
    e.respondWith(
      fetch(req)
        .then((r) => {
          if (r.ok) {
            const copy = r.clone();
            caches.open(CACHE).then((c) => c.put('./', copy));
          }
          return isolated(r);
        })
        .catch(() => caches.match('./').then((r) => isolated(r) || Response.error())),
    );
    return;
  }
  // Everything else carries its version in its name or address: kept once, used ever after.
  e.respondWith(
    caches.match(req).then((hit) =>
      hit
        ? isolated(hit)
        : fetch(req).then((r) => {
            if (r.ok && r.type === 'basic') {
              const copy = r.clone();
              caches.open(CACHE).then((c) => c.put(req, copy));
            }
            return isolated(r);
          }),
    ),
  );
});
