import { showMenu } from './menu.js';
import { installTiles, selectTileSet, selectedTileSet, tile, tileName, tileSets } from './tiles.js';

await installTiles();
const $ = selector => document.querySelector(selector);
const winds = ['East', 'South', 'West', 'North'];
const sides = ['bottom', 'right', 'top', 'left'];
const score = number => number.toLocaleString('en-US');

function node(tag, className, text) {
    const element = document.createElement(tag);
    element.className = className;
    if (text !== undefined) element.textContent = text;
    return element;
}

function plaque(player) {
    const panel = node('div', 'plaque');
    const wind = winds[player.seat];
    const badge = node('b', 'wind', wind[0]);
    badge.title = wind;
    panel.append(badge, node('span', 'name', player.name), node('b', 'score', score(player.score)));
    if (player.riichi) {
        const stick = node('i', 'stick');
        stick.title = 'Riichi';
        stick.setAttribute('role', 'img');
        stick.setAttribute('aria-label', 'Riichi');
        panel.append(stick);
    }
    return panel;
}

function exposureGroup({tiles, called, added, flowers}) {
    const group = node('div', 'row exposure');
    if (flowers) {
        group.classList.add('flowers');
        group.title = 'Nuki · ' + tiles.map(tileName).join(', ');
        if (tiles.length <= 4) {
            for (const code of tiles) group.append(tile(code));
        } else {
            group.append(tile(tiles.at(-1)), node('b', '', '×' + tiles.length));
        }
        return group;
    }
    const base = added ? tiles.slice(0, -1) : tiles;
    base.forEach((code, i) => {
        const piece = tile(code, i === called);
        if (added && i === called) {
            const stack = node('div', 'stack');
            stack.append(tile(tiles.at(-1), true), piece);
            group.append(stack);
        } else {
            group.append(piece);
        }
    });
    return group;
}

function updateRack(rack, player, discards, winning = false) {
    // Preserve server hand indices through the visual sort, including duplicate tiles.
    const hand = player.hand.map((code, index) => {
        const drawn = player.drawn && index === player.hand.length - 1;
        const rank = code[0] === '0' ? 4.5 : Number(code[0]) || 0;
        const order = drawn ? Infinity : 'mpsz'.indexOf(code[1]) * 10 + rank;
        return {code, index, drawn, order};
    });
    hand.sort((a, b) => a.order - b.order);
    // Keep the SVG faces mounted across turns, even when a discard changes
    // the server indices of the remaining tiles.
    const old = [...rack.children];
    const pieces = hand.map(({code, index, drawn}) => {
        const i = old.findIndex(piece => piece.dataset.code === code);
        const piece = i < 0 ? tile(code, false, !!discards) : old.splice(i, 1)[0];
        piece.classList.toggle('drawn', drawn);
        if (discards) {
            piece.disabled = !discards.has(index);
            if (piece.disabled) delete piece.dataset.action;
            else piece.dataset.action = discards.get(index);
            piece.classList.toggle('unavailable', discards.size > 0 && piece.disabled);
        }
        return piece;
    });
    // Keep the centered rack and its exposures still between draws. After a
    // chow or pung the extra tile is already in the hand until the discard.
    if (!winning && player.hand.length % 3 === 1) {
        pieces.push(node('span', 'draw-slot'));
    }
    for (const exposure of player.exposures) {
        const key = exposure.tiles.join('') + ':' + exposure.called + (exposure.added ? '+' : '') +
            (exposure.flowers ? 'f' : '');
        const i = old.findIndex(group => group.dataset.exposure === key);
        const group = i < 0 ? exposureGroup(exposure) : old.splice(i, 1)[0];
        group.dataset.exposure = key;
        pieces.push(group);
    }
    for (const unused of old) unused.remove();
    pieces.forEach((piece, i) => {
        if (rack.children[i] !== piece) rack.insertBefore(piece, rack.children[i] ?? null);
    });
    if (winning || discards) {
        const wideKongs = player.exposures.reduce((n, e) =>
            n + (e.flowers ? 2 : Number(e.tiles.length === 4 && !e.added)), 0);
        if (winning) rack.style.setProperty('--width', 15 + .3 * player.exposures.length + wideKongs);
        else rack.style.setProperty('--kongs', wideKongs);
    }
    return rack;
}

function tileAt(row, index, code) {
    const old = row.children[index];
    if (old?.dataset.code === code) return old;
    const next = tile(code);
    if (old) old.replaceWith(next);
    else row.append(next);
    return next;
}

function updateRiver(river, discards, highlight) {
    // Only the first two rows wrap. All subsequent discards extend the third.
    const rowSize = 6;
    const maxRows = 3;
    const rows = Math.min(maxRows, Math.ceil(discards.length / rowSize));
    while (river.childElementCount > rows) river.lastChild.remove();
    while (river.childElementCount < rows) river.append(node('div', 'row'));
    discards.forEach((discard, i) => {
        const row = Math.min(maxRows - 1, Math.floor(i / rowSize));
        const piece = tileAt(river.children[row], i - row * rowSize, discard.tile);
        piece.classList.toggle('sideways', !!discard.sideways);
        piece.classList.toggle('claimed', !!discard.taken);
        piece.classList.toggle('latest', highlight && i === discards.length - 1);
    });
    if (rows) {
        const last = river.lastChild;
        const count = discards.length - rowSize * (rows - 1);
        while (last.childElementCount > count) last.lastChild.remove();
    }
}

function updateIndicators(row, codes) {
    for (let i = 0; i < 5; ++i) tileAt(row, i, codes[i] || '?');
}

const seats = sides.map(side => {
    const section = node('section', 'player ' + side);
    const rack = node('div', 'row rack');
    const river = node('div', 'river');
    section.append(rack, river);
    $('#players').append(section);
    return { section, rack, river };
});

function drawTable(view, self, discards) {
    for (const id of ['round', 'remaining', 'honba', 'sticks']) {
        $('#' + id).textContent = view[id];
    }
    updateIndicators($('#dora'), view.dora);
    updateIndicators($('#ura'), view.ura);

    view.players.forEach((player, id) => {
        const side = (player.seat - view.players[self].seat + 4) % 4;
        const { section, rack, river } = seats[side];
        section.setAttribute('aria-label', player.name + ' · ' + winds[player.seat]);
        section.classList.toggle('active', view.active === id);
        const last = view.status.startsWith(player.name + ' discarded ');
        updateRack(rack, player, side === 0 ? discards : null);
        updateRiver(river, player.river, last);
        section.querySelector('.plaque')?.remove();
        section.append(plaque(player));
    });
}

function yakuTable(win) {
    const table = node('table', 'yaku');
    const header = table.createTHead().insertRow();
    header.append(node('th', '', 'Yaku'), node('th', '', win.unit));
    if (win.yaku.length > 1) {
        table.classList.add('split');
        const repeat = header.cloneNode(true);
        repeat.setAttribute('aria-hidden', 'true');
        header.after(repeat);
    }
    const body = table.createTBody();
    for (const {name, value} of win.yaku) {
        const row = body.insertRow();
        row.insertCell().textContent = name;
        row.insertCell().textContent = value;
    }
    const total = table.createTFoot().insertRow();
    total.insertCell().textContent = win.fu ? `Total · ${win.fu} fu` : 'Total';
    total.insertCell().textContent = win.total;
    return table;
}

function winningHand(win, players) {
    const winner = players[win.player];
    const panel = node('section', 'winner');
    const from = win.from === -1 ? '' : ' · From ' + players[win.from].name;
    panel.append(node('h2', '', `${winds[winner.seat]} · ${winner.name}${from}`),
        updateRack(node('div', 'row win-hand'), winner, null, true));
    const bonuses = node('div', 'bonuses');
    for (const [label, codes] of [['Dora', win.dora], ['Ura dora', win.ura]]) {
        const group = node('div', '');
        const tiles = node('div', 'row indicators');
        updateIndicators(tiles, codes);
        group.append(node('h3', '', label), tiles);
        bonuses.append(group);
    }
    panel.append(bonuses);
    if (win.yaku) panel.append(yakuTable(win));
    return panel;
}

function showResult(view) {
    const result = view.result;
    $('#result').hidden = !result;
    if (!result) return;
    $('#result').classList.toggle('win', result.wins.length > 0);
    $('#result').scrollTop = 0;
    $('#result h1').textContent = result.title;
    $('#details').replaceChildren(...result.wins.map(win => winningHand(win, view.players)),
        ...result.lines.map(line => node('p', '', line)));
    $('#changes').replaceChildren(...result.changes.map((change, i) => {
        const row = node('div', '');
        const player = view.players[i];
        const delta = (change > 0 ? '+' : '') + score(change);
        row.append(node('span', '', player.name),
            node('b', change > 0 ? 'gain' : change < 0 ? 'loss' : '', delta),
            node('b', '', score(player.score)));
        return row;
    }));
    $('#changes').hidden = view.finished;
}

function choiceButton(action, index) {
    const button = node('button', action.kind === 'pass' ? '' : 'primary', action.label);
    button.dataset.action = index;
    if (action.tiles.length) {
        const icons = node('span', 'row');
        icons.append(...action.tiles.map(code => tile(code)));
        button.append(icons);
    }
    return button;
}

const autoWin = $('#autoWin');
const noExposure = $('#noExposure');
const playKey = 'majorca.playOptions';
let deal;
let offered = [];
function beginDeal(index) {
    if (deal === index) return;
    deal = index;
    autoWin.checked = noExposure.checked = false;
    // Only restore a refresh of this seat in this very deal, even on repeats.
    try {
        const saved = JSON.parse(sessionStorage.getItem(playKey));
        if (saved?.token === token && saved.deal === deal) {
            autoWin.checked = saved.autoWin;
            noExposure.checked = saved.noExposure;
        } else {
            sessionStorage.removeItem(playKey);
        }
    } catch { /* Optional storage. */ }
}

for (const option of [autoWin, noExposure]) {
    option.onchange = () => {
        try {
            sessionStorage.setItem(playKey, JSON.stringify({
                token, deal, autoWin: autoWin.checked, noExposure: noExposure.checked
            }));
        } catch { /* Keep this tab's choice. */ }
        if (!pending && offered.length) showCalls();
    };
}

function showCalls() {
    const bar = $('#actions');
    bar.replaceChildren();
    const win = offered.findIndex(a => a.kind === 'win');
    if (autoWin.checked && win >= 0) return act(win);

    // Keep the original server indices, including when Ron and Pung coexist.
    const skip = noExposure.checked && offered.some(a => a.kind === 'exposure');
    const pass = offered.findIndex(a => a.kind === 'pass');
    if (skip && pass >= 0 && offered.every(a => a.kind === 'pass' || a.kind === 'exposure'))
        return act(pass);
    offered.forEach((action, i) => {
        if (action.discard === undefined && !(skip && action.kind === 'exposure'))
            bar.append(choiceButton(action, i));
    });
}

function showActions(view, actions) {
    const bar = $('#actions');
    $('#resultChoices').replaceChildren();
    $('#playOptions').hidden = !!view.result;
    $('#status').hidden = true;
    offered = view.result ? [] : actions;
    if (view.result) {
        const details = node('button', '', 'Results');
        details.id = 'detailsButton';
        details.hidden = true;
        details.onclick = () => {
            $('#result').hidden = false;
            details.hidden = true;
        };
        bar.replaceChildren(details);
        actions.forEach((action, i) => $('#resultChoices').append(choiceButton(action, i)));
        if (view.finished) {
            const menu = node('button', 'primary', 'Main menu');
            menu.onclick = goHome;
            $('#resultChoices').append(menu);
        }
    } else {
        showCalls();
    }
    const text = view.status.replace(/\b[0-9][mpsz]\b/g, tileName);
    if ($('#log').firstChild?.textContent !== text) {
        $('#log').prepend(node('li', '', text));
        if ($('#log').childElementCount > 100) $('#log').lastChild.remove();
        $('#history').disabled = false;
    }
}

$('#review').onclick = () => {
    $('#result').hidden = true;
    $('#detailsButton').hidden = false;
};
$('#history').disabled = true;
for (const [set, label] of Object.entries(tileSets)) {
    const option = node('button', 'setOption');
    option.setAttribute('aria-label', label);
    const preview = node('span', 'row');
    preview.setAttribute('aria-hidden', 'true');
    for (const code of ['1s', '3m', '0p', '1z'])
        preview.append(tile(code, false, false, set));
    option.append(preview, node('span', '', label));
    option.setAttribute('aria-pressed', set === selectedTileSet());
    option.onclick = () => {
        selectTileSet(set);
        for (const item of $('#tileSets').children)
            item.setAttribute('aria-pressed', item === option);
        $('#popup').close();
    };
    $('#tileSets').append(option);
}
const panels = ['tiles', 'history', 'help'];
for (const name of panels) {
    $('#' + name).onclick = () => {
        for (const panel of panels) $('#' + panel + 'Panel').hidden = name !== panel;
        $('#popup').showModal();
        $('#popup').scrollTop = 0;
    };
}

const sessionKey = 'majorca.seat.v1';
const roomKey = 'majorca.room.v1';
let token = '', room = '', finished = false, solo = false;
try {
    token = sessionStorage.getItem(sessionKey) || '';
    room = sessionStorage.getItem(roomKey) || '';
} catch { /* Storage unavailable. */ }
// A disconnected native client can hand its seat to this browser.
const recovery = new URLSearchParams(location.hash.slice(1)).get('seat');
if (recovery) {
    token = recovery;
    room = '';
    history.replaceState(null, '', location.pathname);
}
function remember(value) {
    token = value;
    try {
        sessionStorage.setItem(sessionKey, value);
        sessionStorage.setItem(roomKey, room);
    } catch { /* Keep the in-memory token. */ }
}

let socket, self, turn, pending, retryTimer, discardTimer;
let retries = 0;
function goHome() {
    if (token && !finished && !$('#table').hidden &&
        !confirm('Leave this match? You will lose access to your seat.')) return;
    if (socket.readyState === WebSocket.OPEN && room)
        socket.send(JSON.stringify({type: 'leave'}));
    room = '';
    remember('');
    deal = undefined;
    finished = false;
    $('#log').replaceChildren();
    history.replaceState(null, '', location.pathname);
    connect();
}
$('#back').onclick = $('#home').onclick = goHome;
function connection(title, text, retry = false) {
    clearTimeout(discardTimer);
    offered = [];
    $('#connection').hidden = false;
    $('#connection h1').textContent = title;
    $('#connection p').textContent = text;
    $('#retry').hidden = !retry;
    $('#menu').hidden = $('#joinTable').hidden = $('#home').hidden = true;
    $('#back').hidden = !retry;
    $('#table').hidden = $('footer').hidden = $('#result').hidden = true;
}

function receive(message) {
    switch (message.type) {
    case 'menu':
        retries = 0;
        $('#menu').hidden = $('#joinTable').hidden = false;
        $('#connection').hidden = $('#history').hidden = true;
        $('#create').disabled = false;
        showMenu(message, packet => {
            $('#create').disabled = true;
            socket.send(JSON.stringify(packet));
        });
        break;
    case 'welcome':
        room = message.room || '';
        solo = !!room && message.humans === 1;
        $('#menu').hidden = $('#joinTable').hidden = true;
        $('#history').hidden = false;
        if (message.token !== token) deal = undefined;
        remember(message.token);
        self = message.player;
        retries = 0;
        break;
    case 'lobby':
        connection(room ? 'Table ' + room.toUpperCase() : 'Waiting for players',
            `${message.joined} of ${message.needed} players connected` +
            (room ? '. Share the table code to invite the others.' : ''));
        $('#back').hidden = false;
        break;
    case 'error':
        // A higher-priority call can supersede a choice in transit. Its
        // replacement state has already arrived, so leave that prompt alone.
        if (message.code === 'stale') break;
        if (!$('#menu').hidden) {
            $('#create').disabled = false;
            $('#menuError').textContent = message.message;
            break;
        }
        if (message.code === 'token') {
            remember('');
            connect();
        } else if (message.code === 'connected') {
            // On a quick reload the old socket may still be closing.
            socket.close();
        } else if (pending) {
            pending = false;
            $('#status').textContent = message.message;
            $('#status').hidden = false;
            document.querySelectorAll('[data-action]').forEach(button => button.disabled = false);
        } else {
            socket.onclose = null;
            socket.close();
            connection('Unable to join', message.message, true);
        }
        break;
    case 'state': {
        const { view, actions } = message;
        beginDeal(view.deal);
        clearTimeout(discardTimer);
        turn = message.turn;
        pending = false;
        $('#connection').hidden = true;
        // An unfinished multiplayer table needs the token to recover this seat.
        $('#home').hidden = !solo && !view.finished;
        $('#table').hidden = $('footer').hidden = false;
        const discards = new Map();
        actions.forEach((action, i) => {
            if (action.discard !== undefined) discards.set(action.discard, i);
        });
        // Only automate a forced draw-and-discard. Tsumo, kong and other
        // choices still need a decision, as does the declaration discard.
        const me = view.players[self];
        const autoDiscard = me.riichi && me.drawn && actions.length === 1 &&
            actions[0].discard === me.hand.length - 1;
        if (autoDiscard) discards.clear();
        drawTable(view, self, discards);
        showResult(view);
        showActions(view, actions);
        if (autoDiscard) discardTimer = setTimeout(() => act(0), 450);
        finished = view.finished;
        if (finished) {
            socket.onclose = null;
            remember('');
        }
        break;
    }
    }
}

function act(index) {
    if (pending || socket.readyState !== WebSocket.OPEN) return;
    pending = true;
    document.querySelectorAll('[data-action]').forEach(button => button.disabled = true);
    socket.send(JSON.stringify({type: 'act', turn, index}));
}

document.addEventListener('click', event => {
    const button = event.target.closest('[data-action]');
    if (button) act(Number(button.dataset.action));
});

function connect() {
    clearTimeout(retryTimer);
    if (socket) {
        socket.onclose = socket.onmessage = null;
        socket.close();
    }
    pending = false;
    connection('Connecting to table…', '');
    const protocol = location.protocol === 'https:' ? 'wss:' : 'ws:';
    socket = new WebSocket(protocol + '//' + location.host + '/play');
    socket.onopen = () => socket.send(JSON.stringify(token || location.hash === '#join'
        ? {type: 'join', version: 1, token, room} : {type: 'menu'}));
    socket.onmessage = event => receive(JSON.parse(event.data));
    socket.onclose = () => {
        const delay = Math.min(15, 2 ** retries++);
        connection('Connection lost', `Trying again in ${delay} s`, true);
        retryTimer = setTimeout(connect, delay * 1000);
    };
}
$('#retry').onclick = connect;
connect();
