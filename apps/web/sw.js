// Nestalis's service worker: the program keeps working without the internet, opens at once the
// second time, and the page is "cross-origin isolated" (the nesting can use every core) also on
// servers that do not send those two headers themselves. Version: @BUILD@
'use strict';
const CACHE = 'nestalis-@BUILD@';
const SHELL = ['./', 'index.html', 'manifest.webmanifest', 'assets/icon-192.png', 'assets/icon-512.png', 'assets/icon-maskable-512.png'];

self.addEventListener ('install', (e) => {
  e.waitUntil (caches.open (CACHE).then ((c) => c.addAll (SHELL)).then (() => self.skipWaiting ()));
});

// The page says which build it uses (with threads or without): those files are kept too.
self.addEventListener ('message', (e) => {
  if (e.data && Array.isArray (e.data.keep))
    e.waitUntil (caches.open (CACHE).then (async (c) => {
      for (const url of e.data.keep) if (!(await c.match (url))) await c.add (url).catch (() => {});
    }));
});

self.addEventListener ('activate', (e) => {
  e.waitUntil (caches.keys ()
    .then ((keys) => Promise.all (keys.filter ((k) => k.startsWith ('nestalis-') && k != CACHE).map ((k) => caches.delete (k))))
    .then (() => self.clients.claim ()));
});

// The two headers that make the page isolated (they are added to what this worker gives back).
function isolated (response) {
  if (!response || response.status == 0 || response.type == 'opaque') return response;
  const headers = new Headers (response.headers);
  headers.set ('Cross-Origin-Opener-Policy', 'same-origin');
  headers.set ('Cross-Origin-Embedder-Policy', 'require-corp');
  headers.set ('Cross-Origin-Resource-Policy', 'same-origin');
  return new Response (response.body, { status: response.status, statusText: response.statusText, headers });
}

self.addEventListener ('fetch', (e) => {
  const req = e.request;
  if (req.method != 'GET' || new URL (req.url).origin != self.location.origin) return;
  if (req.cache == 'only-if-cached' && req.mode != 'same-origin') return;
  if (req.mode == 'navigate') {
    // The page itself: the newest from the server, or the one kept when there is no connection.
    e.respondWith (fetch (req).then ((r) => {
      if (r.ok) { const copy = r.clone (); caches.open (CACHE).then ((c) => c.put ('index.html', copy)); }
      return isolated (r);
    }).catch (() => caches.match ('index.html').then ((r) => isolated (r) || Response.error ())));
    return;
  }
  // The program's files carry their version in the address (?v=…): kept once, used ever after.
  e.respondWith (caches.match (req).then ((hit) => hit ? isolated (hit) : fetch (req).then ((r) => {
    if (r.ok && r.type == 'basic') { const copy = r.clone (); caches.open (CACHE).then ((c) => c.put (req, copy)); }
    return isolated (r);
  })));
});
