// Chosen web launcher: works offline once loaded (the game files themselves are in IndexedDB).
var CACHE = 'chosen-__BUILD__';
self.addEventListener('install', function (e) { self.skipWaiting(); });
self.addEventListener('activate', function (e) {
    e.waitUntil(caches.keys().then(function (keys) {
        return Promise.all(keys.filter(function (k) { return k !== CACHE; }).map(function (k) { return caches.delete(k); }));
    }));
});
self.addEventListener('fetch', function (e) {
    if (e.request.method !== 'GET' || new URL(e.request.url).pathname.indexOf('/play/') < 0) return;
    e.respondWith(fetch(e.request).then(function (r) {
        var copy = r.clone();
        caches.open(CACHE).then(function (c) { c.put(e.request, copy); });
        return r;
    }).catch(function () { return caches.match(e.request); }));
});
