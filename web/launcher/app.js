// Chosen web launcher (MIT license, see ../LICENSE): the game in the browser for Doom, Quake, Quake II,
// Quake III and Doom 3 Chosen (Duke3D, SW and NotBlood Chosen have their own).
//
// The player picks their own game files once; they stay in this browser (IndexedDB, nothing is
// uploaded) and are written into the game's file system before it starts. Settings and saves live in
// a folder of the game's file system that is kept in IndexedDB too (IDBFS). The empty online server
// is the relay the page came from (Module.notbloodServer, read by netrelay.cpp).
//
// game.js sets window.CHOSEN_GAME:
//   title          "Quake III Arena"
//   module         "./ioquake3.js" - an Emscripten ES6 module (EXPORT_ES6) whose main runs on its own
//   root           "/quake3" - where the player's files go, keeping their folders (baseq3/pak0.pk3)
//   saves          "/quake3/home" - kept in the browser (IDBFS)
//   needed         [{ test: /(^|\/)pak0\.pk3$/i, name: "baseq3/pak0.pk3" }] - at least one must be there
//   folder(path)   optional: the folder a picked file belongs in (for files picked without folders)
//   extra          [{ url: "zz-chosen.pk3", path: "/quake3/baseq3/zz-chosen.pk3" }] - from the server
//   args           ["+set", "fs_basepath", "/quake3", ...], or argsFor(files): from the player's files
//   joinArgs(name) optional: the options that join an online lobby (default "+online_join name"); the
//                  server's page links a lobby as play/?join=<lobby name>
//   keyArgs(key)   optional: the options that set the server key (default "+online_key key")
//   help           HTML: which files to pick

'use strict';

var G = window.CHOSEN_GAME;

// play/?join=<lobby>: straight into that online lobby (the server's page links lobbies this way)
function joinArgs() {
    var name = new URLSearchParams(location.search).get('join');
    if (!name) return [];
    name = name.replace(/[^A-Za-z0-9 _.\-]/g, '').slice(0, 24);
    if (!name) return [];
    return G.joinArgs ? G.joinArgs(name) : ['+online_join', name];
}
// the server key the server's page remembers (its Key button): lobbies hosted with it are priority lobbies
function pageKey() {
    var k = null;
    try { k = JSON.parse(localStorage.getItem('nbl-key')); } catch (e) { /* none */ }
    try { k = k || sessionStorage.getItem('nbl-key'); } catch (e) { /* none */ }
    return typeof k === 'string' ? k.replace(/[^\x21-\x7e]/g, '').slice(0, 47) : '';
}
function keyArgs() {
    var k = pageKey();
    return !k ? [] : G.keyArgs ? G.keyArgs(k) : ['+online_key', k];
}
var DB_NAME = 'chosen-' + G.id;

function $(id) { return document.getElementById(id); }

document.title = G.title + ' Chosen';
$('title').textContent = G.title;
$('help').innerHTML = G.help;

if ('serviceWorker' in navigator && location.protocol === 'https:')
    navigator.serviceWorker.register('sw.js').catch(function (e) { console.warn('service worker:', e); });

// ---- the player's files in IndexedDB (path -> Blob) ----

function db() {
    return new Promise(function (ok, fail) {
        var r = indexedDB.open(DB_NAME, 1);
        r.onupgradeneeded = function () { r.result.createObjectStore('files'); };
        r.onsuccess = function () { ok(r.result); };
        r.onerror = function () { fail(r.error); };
    });
}

function store(mode, fn) {
    return db().then(function (d) {
        return new Promise(function (ok, fail) {
            var t = d.transaction('files', mode);
            var res = fn(t.objectStore('files'));
            t.oncomplete = function () { ok(res && res.result !== undefined ? res.result : res); };
            t.onerror = function () { fail(t.error); };
        });
    });
}

function listStored() {
    return store('readonly', function (s) { return s.getAllKeys(); });
}

function setStatus(text) { $('status').textContent = text; }

async function refresh() {
    var keys = await listStored();
    var ok = G.needed.some(function (n) { return keys.some(function (k) { return n.test.test(k); }); });
    $('files').textContent = keys.length ? keys.length + ' files: ' + keys.slice(0, 12).join(', ') + (keys.length > 12 ? ', ...' : '') : 'none yet';
    $('play').disabled = !ok;
    $('need').hidden = ok;
    return ok;
}

// a picked file's path inside the game folder: its folders from the game folder on, or G.folder()
function gamePath(rel) {
    rel = rel.replace(/\\/g, '/');
    var parts = rel.split('/');
    // drop the folders above the game's own (e.g. "Quake 3/baseq3/pak0.pk3" -> "baseq3/pak0.pk3")
    for (var i = 0; i < parts.length - 1; i++)
        if (G.dataFolders && G.dataFolders.indexOf(parts[i].toLowerCase()) >= 0)
            return parts.slice(i).join('/').replace(parts[i], parts[i].toLowerCase());
    var name = parts[parts.length - 1];
    return (G.folder ? G.folder(name) : '') + name;
}

async function importFiles(list) {
    var n = 0;
    for (var i = 0; i < list.length; i++) {
        var f = list[i];
        if (/\.(exe|dll|iso|cue|bin|msi)$/i.test(f.name)) continue;
        var path = gamePath(f.webkitRelativePath || f.name);
        setStatus('Copying ' + path + ' ...');
        await store('readwrite', function (s) { s.put(f, path); });
        n++;
    }
    setStatus(n + ' files copied into this browser.');
    refresh();
}

$('pickFiles').onchange = function () { importFiles(this.files); this.value = ''; };
$('pickFolder').onchange = function () { importFiles(this.files); this.value = ''; };
$('removeAll').onclick = async function () {
    if (!confirm('Remove all ' + G.title + ' files from this browser? (Saves stay.)')) return;
    await store('readwrite', function (s) { s.clear(); });
    refresh();
};

// ---- starting the game ----

function mkdirs(FS, path) {
    var cur = '';
    path.split('/').filter(Boolean).forEach(function (p) {
        cur += '/' + p;
        try { FS.mkdir(cur); } catch (e) { /* there */ }
    });
}

var game = null;
function syncSaves(done) {
    if (!game) return done && done();
    game.FS.syncfs(false, function (err) { if (err) console.warn('saves:', err); if (done) done(); });
}
setInterval(function () { if (game) syncSaves(); }, 15000);
document.addEventListener('visibilitychange', function () { if (document.hidden) syncSaves(); });

$('play').onclick = async function () {
    $('play').disabled = true;
    setStatus('Loading the game ...');
    var keys = await listStored();
    var factory = (await import(G.module + '?v=__BUILD__')).default;
    document.body.classList.add('playing');
    var canvas = $('canvas');
    canvas.focus();
    if (document.documentElement.requestFullscreen)
        document.documentElement.requestFullscreen().catch(function () {});
    factory({
        canvas: canvas,
        arguments: (G.argsFor ? G.argsFor(keys) : (G.args || [])).concat(keyArgs(), joinArgs()),
        notbloodServer: (location.protocol === 'https:' ? 'wss://' : 'ws://') + location.host + '/ws',
        locateFile: function (file) { return file + '?v=__BUILD__'; },
        print: function (s) { console.log(s); },
        printErr: function (s) { console.warn(s); },
        preRun: [function (mod) {
            game = mod;
            mod.addRunDependency('chosen-files');
            (async function () {
                var FS = mod.FS;
                mkdirs(FS, G.saves);
                FS.mount(mod.IDBFS, {}, G.saves);
                await new Promise(function (ok) { FS.syncfs(true, function () { ok(); }); });
                for (var i = 0; i < keys.length; i++) {
                    var blob = await store('readonly', function (s) { return s.get(keys[i]); });
                    var path = G.root + '/' + keys[i];
                    mkdirs(FS, path.substring(0, path.lastIndexOf('/')));
                    FS.writeFile(path, new Uint8Array(await blob.arrayBuffer()));
                    setStatus('Starting ... ' + (i + 1) + ' / ' + keys.length);
                }
                for (var e of (G.extra || [])) {
                    var r = await fetch(e.url + '?v=__BUILD__');
                    if (!r.ok) continue;
                    mkdirs(FS, e.path.substring(0, e.path.lastIndexOf('/')));
                    FS.writeFile(e.path, new Uint8Array(await r.arrayBuffer()));
                }
                mod.removeRunDependency('chosen-files');
            })().catch(function (err) { setStatus('Could not start: ' + err); });
        }],
        onExit: function () { syncSaves(function () { location.reload(); }); },
        onAbort: function (what) { syncSaves(function () { alert(G.title + ' stopped: ' + what); location.reload(); }); }
    }).catch(function (err) { setStatus('The game could not start in this browser: ' + err); });
};

refresh();
