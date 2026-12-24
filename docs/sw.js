// Service Worker: App startet auch ohne Netz und laesst sich installieren.
// Erst aus dem Netz laden (damit Updates sofort ankommen), sonst aus dem Zwischenspeicher.
const SPEICHER = "zockenlampe-v16";
const DATEIEN = ["./", "index.html", "app.css", "app.js", "mqtt.min.js", "manifest.webmanifest", "icon.svg", "icon-192.png", "icon-512.png", "hd-blutmond.png", "hd-gasse.png",
  "szenen/jagdnacht.svg", "szenen/ruinenfeuer.svg",
  ...["sterne", "stadt", "sonne", "aquarium", "regen", "feuer", "drachenburg", "neonbucht", "atom"].map((n) => `szenen/${n}.png`)];

self.addEventListener("install", (e) => {
  e.waitUntil(caches.open(SPEICHER).then((c) => c.addAll(DATEIEN)).then(() => self.skipWaiting()));
});

self.addEventListener("activate", (e) => {
  e.waitUntil(
    caches.keys()
      .then((namen) => Promise.all(namen.filter((n) => n !== SPEICHER).map((n) => caches.delete(n))))
      .then(() => self.clients.claim()),
  );
});

self.addEventListener("fetch", (e) => {
  const url = new URL(e.request.url);
  if (e.request.method !== "GET" || url.origin !== location.origin) return;  // GitHub-Daten, Server: nicht anfassen
  e.respondWith(
    fetch(e.request)
      .then((antwort) => {
        if (antwort.ok) {
          const kopie = antwort.clone();
          caches.open(SPEICHER).then((c) => c.put(e.request, kopie));
        }
        return antwort;
      })
      .catch(() => caches.match(e.request, { ignoreSearch: true })),
  );
});

// Tippen auf eine Systemmeldung oeffnet die App
self.addEventListener("notificationclick", (e) => {
  e.notification.close();
  e.waitUntil(
    self.clients.matchAll({ type: "window" }).then((fenster) =>
      fenster.length ? fenster[0].focus() : self.clients.openWindow("./")),
  );
});
