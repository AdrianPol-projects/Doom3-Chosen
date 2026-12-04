// Doom 3 in the browser (d3wasm, the Chosen web launcher)
window.CHOSEN_GAME = {
    id: 'doom3',
    title: 'Doom 3',
    module: './d3wasm.js',
    root: '/usr/local/share/d3wasm',
    saves: '/home/web_user',
    dataFolders: ['base', 'd3xp'],
    folder: function (name) { return /\.pk4$/i.test(name) ? 'base/' : ''; },
    needed: [{ test: /^base\/pak00[0-4]\.pk4$/i }, { test: /^base\/demo00\.pk4$/i }],
    args: [],
    help: 'Needed: <code>pak000.pk4</code> ... <code>pak008.pk4</code> from the <code>base</code> folder of your ' +
          'Doom 3 (Steam, GOG), or the demo\'s <code>demo00.pk4</code>. About 1.5 GB: the first start takes a while.'
};
