import { createTwoHandRack, selectedHand } from './two-hand.js';
import { callZh, initLanguage, patternZh, setAttr, setText, tr, winZh, zh } from './i18n.js';
import { renderScoreSheet } from './scoresheet.js';
import { showMenu } from './menu.js';
import { installTiles, selectTileSet, selectedTileSet, suitIcon, tile, tileName, tileSets, tileZh } from './tiles.js';

initLanguage();
await installTiles();
const $ = selector => document.querySelector(selector);
// Suit IDs follow the engine. Both the rack and the declaration prompt use rackOrder.
const suitCodes = 'msp';
const rackOrder = 'mpsz';
const winds = ['East', 'South', 'West', 'North'];
const sides = ['bottom', 'right', 'top', 'left'];
const score = number => number.toLocaleString('en-US');

function node(tag, className, text, cn) {
    const element = document.createElement(tag);
    element.className = className;
    if (text !== undefined) setText(element, text, cn);
    return element;
}

let offline = [];
function showPresence(panel, player, id) {
    const away = offline.find(seat => seat.player === id);
    const name = panel.querySelector('.name');
    panel.classList.toggle('offline', !!away);
    if (away) {
        const status = away.bot ? 'Bot playing' : 'Offline';
        setText(name, status);
        setAttr(panel, 'title', player.name + ' · ' + status, zh(player.name) + ' · ' + zh(status));
    } else {
        setText(name, player.name);
        setAttr(panel, 'title', player.name);
    }
}

function plaque(player, view, id) {
    const panel = node('div', 'plaque');
    const wind = winds[player.seat];
    const badge = node('b', 'wind', wind[0], zh(wind));
    setAttr(badge, 'title', wind);
    panel.append(badge, node('span', 'name', player.name), node('b', 'score', score(player.score)));
    showPresence(panel, player, id);
    if (player.excluded >= 0)
        panel.append(suitIcon(suitCodes[player.excluded]));
    if (player.disqualified)
        panel.append(node('b', 'seat-state', 'Dead hand'));
    if (player.won)
        panel.append(node('b', 'seat-state', player.winType || 'Won', winZh(player.winType || 'Won', view)));
    if (player.riichi) {
        const stick = node('i', 'stick');
        setAttr(stick, 'title', 'Riichi');
        stick.setAttribute('role', 'img');
        setAttr(stick, 'aria-label', 'Riichi');
        panel.append(stick);
    }
    return panel;
}

function exposureGroup({tiles, called, added, flowers}) {
    const group = node('div', 'row exposure');
    if (flowers) {
        group.classList.add('flowers');
        setAttr(group, 'title', 'Nuki · ' + tiles.map(tileName).join(', '),
            (tiles[0]?.endsWith('f') ? '花牌' : '拔牌') + ' · ' + tiles.map(tileZh).join('、'));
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

const autoArrange = $('#autoArrange');
function tileOrder(code) {
    const rank = code[0] === '0' ? 4.5 : Number(code[0]) || 0;
    return rackOrder.indexOf(code[1]) * 10 + rank;
}

function updateRack(rack, player, discards, winning = false) {
    // Preserve server hand indices through the visual sort, including duplicate tiles.
    const hand = player.hand.map((code, index) => {
        const drawn = player.drawn && index === player.hand.length - 1;
        return {code, index, drawn, order: drawn ? Infinity : tileOrder(code)};
    });
    hand.sort((a, b) => a.order - b.order);
    if (discards) arrangeHand(hand);
    // Keep the SVG faces mounted across turns, even when a discard changes
    // the server indices of the remaining tiles.
    const old = [...rack.children];
    const pieces = hand.map(({code, index, drawn}) => {
        const i = old.findIndex(piece => piece.dataset.code === code);
        const piece = i < 0 ? tile(code, false, !!discards) : old.splice(i, 1)[0];
        piece.classList.toggle('drawn', drawn);
        piece.classList.toggle('sideways', !winning && drawn && player.winType === 'Tsumo');
        if (discards) {
            const excluded = player.excluded >= 0 && code[1] === suitCodes[player.excluded];
            piece.classList.toggle('excluded', excluded);
            piece.dataset.handIndex = index;
            piece.onclick = null;
            piece.removeAttribute('aria-pressed');
            setAttr(piece, 'aria-label', 'Discard ' + tileName(code) + (excluded ? ' (excluded suit)' : ''),
                '打出' + tileZh(code) + (excluded ? '（定缺）' : ''));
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
    // Reserve the gap before the draw and the smaller gaps between tiles.
    let held = pieces.length + .24 + (pieces.length - 1) * .035;
    let sets = 0;
    for (const exposure of [...player.exposures].reverse()) {
        const key = exposure.tiles.join('') + ':' + exposure.called + (exposure.added ? '+' : '') +
            (exposure.flowers ? 'f' : '');
        const i = old.findIndex(group => group.dataset.exposure === key);
        const group = i < 0 ? exposureGroup(exposure) : old.splice(i, 1)[0];
        group.dataset.exposure = key;
        pieces.push(group);
        // Nuki sits in its own row. An added kong stacks its fourth tile.
        if (!exposure.flowers) {
            sets += (exposure.added ? 3 : exposure.tiles.length) + .9;
            held += .035;
        }
    }
    for (const unused of old) unused.remove();
    pieces.forEach((piece, i) => {
        if (rack.children[i] !== piece) rack.insertBefore(piece, rack.children[i] ?? null);
    });
    if (winning || discards) {
        if (winning) rack.style.setProperty('--width', held + .85 * sets + .3);
        else if (sets) {
            rack.style.setProperty('--held', held + (player.winType === 'Tsumo' ? .36 : 0));
            rack.style.setProperty('--sets', sets);
        }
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

function updateRiver(river, discards, highlight, count) {
    // Two-hand tables have longer rivers. Keep the same three-row depth.
    const rowSize = count === 2 ? 18 : count === 3 ? 9 : 6;
    const maxRows = 3;
    const rows = Math.min(maxRows, Math.ceil(discards.length / rowSize));
    while (river.childElementCount > rows) river.lastChild.remove();
    while (river.childElementCount < rows) river.append(node('div', 'row'));
    discards.forEach((discard, i) => {
        const row = Math.min(maxRows - 1, Math.floor(i / rowSize));
        const piece = tileAt(river.children[row], i - row * rowSize, discard.tile);
        piece.classList.toggle('sideways', !!discard.sideways);
        piece.classList.toggle('claimed', !!discard.taken);
        piece.classList.toggle('latest', highlight && !discard.taken && i === discards.length - 1);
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
    const notice = node('div', 'call-notice');
    notice.setAttribute('role', 'status');
    section.append(rack, river, notice);
    $('#players').append(section);
    return { section, rack, river, notice };
});

const ownRack = seats[0].rack;
const heldTiles = () => [...ownRack.querySelectorAll(':scope > button.tile:not(.drawn)')];
let discardedIndex, drag, suppressClick = false;

// Track the physical button so tapping a different copy of the same tile
// selects that copy. A touch selection lasts until confirmed or cancelled.
let raisedTile;
function clearDiscard() {
    raisedTile?.removeAttribute('aria-pressed');
    raisedTile = undefined;
}

document.addEventListener('pointerdown', event => {
    const touch = event.pointerType === 'touch';
    ownRack.classList.toggle('touch-input', touch);
    if (!touch || event.target !== raisedTile) clearDiscard();
}, true);
ownRack.addEventListener('pointerover', event => {
    if (event.pointerType === 'mouse') ownRack.classList.remove('touch-input');
});
ownRack.addEventListener('pointercancel', clearDiscard);
ownRack.addEventListener('gotpointercapture', event => {
    // Both hand layouts transfer capture to the rack when a drag starts.
    if (event.target === ownRack) clearDiscard();
});
window.addEventListener('blur', clearDiscard);

function arrangeHand(hand) {
    const discarded = discardedIndex;
    discardedIndex = undefined;
    if (!ownRack.classList.contains('manual')) {
        stopDrag();
        return;
    }
    // Reuse the visual order across server updates. Match by face because
    // calls and discards renumber the hand. A retained draw joins at the end.
    const kept = [];
    for (const piece of heldTiles()) {
        if (Number(piece.dataset.handIndex) === discarded) continue;
        const i = hand.findIndex(t => !t.drawn && t.code === piece.dataset.code);
        if (i >= 0) kept.push(hand.splice(i, 1)[0]);
    }
    if (drag && (kept.length !== drag.pieces.length || hand.some(t => !t.drawn)))
        stopDrag();
    hand.unshift(...kept);
}

autoArrange.onchange = () => {
    if (ownRack.classList.contains('dual')) return twoHand.sort();
    stopDrag();
    ownRack.classList.toggle('manual', !autoArrange.checked);
    if (autoArrange.checked) {
        const pieces = heldTiles();
        const end = pieces.at(-1)?.nextSibling || null;
        pieces.sort((a, b) => tileOrder(a.dataset.code) - tileOrder(b.dataset.code));
        for (const piece of pieces) ownRack.insertBefore(piece, end);
    }
};

ownRack.addEventListener('pointerdown', event => {
    if (!event.isPrimary || event.button !== 0 || drag) return;
    suppressClick = false;
    if (!ownRack.classList.contains('manual') || event.target.closest('.exposure')) return;
    const pieces = heldTiles();
    if (pieces.length < 2) return;
    // Disabled discard buttons can still be arranged between turns.
    const {clientX: x, clientY: y} = event;
    const boxes = pieces.map(piece => piece.getBoundingClientRect());
    const from = boxes.findIndex(box => x >= box.left && x <= box.right && y >= box.top && y <= box.bottom);
    if (from < 0) return;
    drag = {id: event.pointerId, pieces, from, to: from, x, y,
            step: boxes[1].left - boxes[0].left};
});

window.addEventListener('pointermove', event => {
    if (!drag || event.pointerId !== drag.id) return;
    const {pieces, from, x, y, step} = drag;
    const dx = event.clientX - x;
    if (!drag.moving) {
        if (Math.hypot(dx, event.clientY - y) < 6) return;
        drag.moving = true;
        suppressClick = true;
        ownRack.setPointerCapture(event.pointerId);
        pieces[from].classList.add('dragging');
    }
    const offset = Math.max(-from * step, Math.min(dx, (pieces.length - 1 - from) * step));
    const to = from + Math.round(offset / step);
    drag.to = to;
    pieces.forEach((piece, i) => {
        const shift = i === from ? offset : i > from && i <= to ? -step : i < from && i >= to ? step : 0;
        piece.style.transform = 'translateX(' + shift + 'px)';
    });
});

function stopDrag(commit = false) {
    if (!drag) return;
    const {pieces, from, to, id, moving} = drag;
    drag = null;
    if (!commit) suppressClick = true;
    if (!moving) return;
    if (ownRack.hasPointerCapture(id)) ownRack.releasePointerCapture(id);
    pieces[from].classList.remove('dragging');
    for (const piece of pieces) piece.style.transform = '';
    if (commit && from !== to)
        ownRack.insertBefore(pieces[from], from < to ? pieces[to].nextSibling : pieces[to]);
}

window.addEventListener('pointerup', event => {
    if (event.pointerId === drag?.id) stopDrag(true);
});
for (const type of ['pointercancel', 'lostpointercapture']) {
    ownRack.addEventListener(type, event => {
        if (event.pointerId === drag?.id && (type === 'pointercancel' || event.target === ownRack))
            stopDrag();
    });
}
window.addEventListener('blur', () => stopDrag());
window.addEventListener('resize', () => stopDrag());
ownRack.addEventListener('click', event => {
    // A drag must never become a discard or an exchange selection.
    if (suppressClick && event.detail) {
        event.preventDefault();
        event.stopImmediatePropagation();
    }
}, true);

let previousCalls = [];
let currentView;
const twoHand = createTwoHandRack({
    node, order: tileOrder, exposure: exposureGroup, auto: autoArrange, act,
    send(packet) {
        if (!pending && socket?.readyState === WebSocket.OPEN) socket.send(JSON.stringify(packet));
    },
    details: showHand
});

function showHand(win) {
    $('#handDetails').replaceChildren(winningHand(win, currentView.players));
    $('#handPopup').showModal();
}

function showPenalty(view) {
    const attempt = view.twoHand?.findLast(win => !win.number);
    const penalty = $('#penalty');
    penalty.hidden = !attempt || !!view.result;
    if (!penalty.hidden) {
        setText(penalty, 'Chonbo ' + attempt.award, '错和 ' + attempt.award);
        penalty.onclick = () => showHand(attempt);
    }
}

function sideOf(player, view) {
    const n = view.players.length;
    const distance = (player.seat - view.players[self].seat + n) % n;
    if (n === 2 && distance === 1) return 2;
    if (n === 3 && distance === 2) return 3;
    return distance;
}

function showCallsOnTable(view) {
    for (const seat of seats) {
        if (seat.pendingCall !== undefined && (view.result || !view.calls[seat.pendingCall]?.pending)) {
            seat.notice.replaceChildren();
            seat.pendingCall = undefined;
        }
    }
    // Indices stay stable when an announced claim becomes an accepted call.
    for (const [i, call] of view.calls.entries()) {
        const previous = previousCalls[i];
        if (previous && previous.proposed === call.proposed) continue;
        if (view.result || (restoring && !call.pending)) continue;
        const seat = seats[sideOf(view.players[call.player], view)];
        clearTimeout(seat.noticeTimer);
        setText(seat.notice, call.short, callZh(call.label === 'Nuki' ? 'Nuki' : call.short, view));
        if (call.proposed && call.tiles)
            seat.notice.append(...call.tiles.map(code => tile(code)));
        seat.notice.classList.toggle('proposed', call.proposed);
        seat.pendingCall = call.pending ? i : undefined;
        if (!call.pending)
            seat.noticeTimer = setTimeout(() => seat.notice.replaceChildren(), 1800);
    }
    previousCalls = view.calls;
    restoring = false;
}

function drawTable(view, self, discards, actions = []) {
    currentView = view;
    $('#table').dataset.seats = view.players.length;
    $('#twoHandHelp').hidden = !view.twoHand;
    $('#family').hidden = !view.family;
    $('#gauntletHelp').hidden = !view.family;
    if (view.family) {
        setText($('#family'), view.family);
        const riichi = view.family === 'Riichi';
        const unit = riichi ? '100 Riichi points' : '1 ' + view.family + ' point';
        setText($('#cycleRate'), unit + ' = ' + view.rate + ' global ' + (view.rate === 1 ? 'point' : 'points'),
            zh(view.family) + (riichi ? ' 100 点' : ' 1 分') + ' = ' + view.rate + ' 总积分');
        $('#stickReturn').hidden = !riichi;
    }
    showPenalty(view);
    for (const seat of seats) {
        seat.section.hidden = true;
        if (seat.rack.classList.contains('dual') !== !!view.twoHand) seat.rack.replaceChildren();
        seat.rack.classList.toggle('dual', !!view.twoHand);
    }
    for (const id of ['round', 'remaining', 'honba', 'sticks']) {
        setText($('#' + id), view[id]);
    }
    $('#indicators').hidden = $('.counters').hidden = $('#riichiHelp').hidden = !!view.sichuan || !!view.zungjung || !!view.mcr;
    $('#zungjungHelp').hidden = !view.zungjung;
    $('#mcrHelp').hidden = !view.mcr;
    $('#sichuanHelp').hidden = !view.sichuan;
    updateIndicators($('#dora'), view.dora);
    const ura = $('#ura');
    ura.hidden = !view.result;
    if (view.result) updateIndicators(ura, view.ura);

    view.players.forEach((player, id) => {
        const side = sideOf(player, view);
        const { section, rack, river } = seats[side];
        section.hidden = false;
        setAttr(section, 'aria-label', player.name + ' · ' + winds[player.seat],
            zh(player.name) + ' · ' + zh(winds[player.seat]));
        section.classList.toggle('active', view.active === id);
        section.classList.toggle('won', !!player.winType);
        const last = view.status.startsWith(player.name + ' discarded ');
        if (side === 0) {
            rack.classList.toggle('manual', !view.twoHand && !autoArrange.checked && !player.won && !view.result);
            autoArrange.parentElement.hidden = !!player.won;
        }
        if (view.twoHand) {
            const settled = view.twoHand.filter(win => win.number && win.player === id);
            twoHand.render(rack, player, settled, side === 0 ? {
                actions, turn, discards, storage: token + '/' + view.deal,
                ended: !!view.result, discarded: discardedIndex
            } : null);
            if (side === 0) discardedIndex = undefined;
        } else updateRack(rack, player, side === 0 ? discards : null);
        updateRiver(river, player.river, last, view.players.length);
        section.querySelector('.plaque')?.remove();
        section.append(plaque(player, view, id));
    });
}

function yakuTable(win) {
    const table = node('table', 'yaku');
    const head = table.createTHead();
    const split = win.yaku.length > 1;
    table.classList.toggle('split', split);
    for (let i = 0; i < (split ? 2 : 1); ++i) {
        const header = head.insertRow();
        if (i) header.setAttribute('aria-hidden', 'true');
        header.append(node('th', '', win.sichuan || win.zungjung || win.mcr ? 'Pattern' : 'Yaku'),
            node('th', '', win.unit, win.mcr ? '番' : undefined));
    }
    const body = table.createTBody();
    for (const {name, value} of win.yaku) {
        const row = body.insertRow();
        setText(row.insertCell(), name, patternZh(name, win));
        row.insertCell().textContent = value;
    }
    const total = table.createTFoot().insertRow();
    setText(total.insertCell(), win.fu ? 'Total · ' + win.fu + ' fu' : 'Total',
        win.fu ? '合计 · ' + win.fu + ' 符' : '合计');
    if (win.zungjung && win.yaku.reduce((sum, item) => sum + item.value, 0) > win.total)
        setText(total.cells[0], 'Total (capped)');
    total.insertCell().textContent = win.total;
    return table;
}

function winningHand(win, players) {
    const winner = win.hand ? {...players[win.player], ...win} : players[win.player];
    const panel = node('section', 'winner');
    const from = win.from === -1 || win.number === 0 ? '' : ' · From ' + players[win.from].name;
    const fromZh = win.from === -1 || win.number === 0 ? '' : ' · ' + zh(players[win.from].name) + ' 放铳';
    panel.append(node('h2', '', winds[winner.seat] + ' · ' + winner.name + from,
        zh(winds[winner.seat]) + ' · ' + zh(winner.name) + fromZh),
        updateRack(node('div', 'row win-hand'), winner, null, true));
    const bonuses = node('div', 'bonuses');
    for (const [label, codes] of [['Dora', win.dora], ['Ura dora', win.ura]]) {
        const group = node('div', '');
        const tiles = node('div', 'row indicators');
        updateIndicators(tiles, codes);
        group.append(node('h3', '', label), tiles);
        bonuses.append(group);
    }
    const method = win.from === -1 ? 'Tsumo' : 'Ron';
    if (win.each !== undefined) {
        const amount = score(win.each);
        panel.append(node('p', '', method + ' · ' + amount + (win.each === 1 ? ' point each' : ' points each'),
            winZh(method, win) + ' · 每家 ' + amount + ' 分'));
    } else if (win.global !== undefined) {
        panel.append(node('p', '', method + ' · Collected ' + score(win.global),
            winZh(method, win) + ' · 收入 ' + score(win.global)));
        if (!win.mcr && !win.zungjung && !win.sichuan) panel.append(bonuses);
    } else if (win.award !== undefined) {
        const label = win.number ? 'Hand ' + win.number + ' · ' + method : 'Chonbo';
        const cn = win.number ? '第' + win.number + '手 · ' + winZh(method, win) : '错和';
        const amount = (win.award > 0 ? '+' : '') + win.award;
        panel.append(node('p', '', label + ' · ' + amount + ' points', cn + ' · ' + amount + ' 分'));
    } else if (win.mcr) {
        panel.append(node('p', '', method + ' · ' + win.points + ' points',
            winZh(method, win) + ' · ' + win.points + ' 番'));
    } else if (win.zungjung) {
        const excess = win.responsible >= 0 && win.points > win.threshold;
        const payment = excess ? 'Excess paid by ' + players[win.responsible].name
            : win.points + (win.points === 1 ? ' point each' : ' points each');
        const paymentZh = excess ? '超出部分由' + zh(players[win.responsible].name) + '支付' :
            '每家支付 ' + win.points + ' 分';
        panel.append(node('p', '', payment + ' · Winner collects ' + (3 * win.points),
            paymentZh + ' · 和牌者获得 ' + (3 * win.points) + ' 分'));
    } else if (win.sichuan) {
        panel.append(node('p', '', method + ' · ' + win.points + (win.points === 1 ? ' point' : ' points'),
            winZh(method, win) + ' · ' + win.points + ' 分'));
    } else panel.append(bonuses);
    if (win.yaku) panel.append(yakuTable(win));
    return panel;
}

let completedDeals = [], startScores = [];
const scoreSheet = $('#scoreSheet');
function openScores() {
    scoreSheet.showModal();
    renderScoreSheet(scoreSheet, completedDeals, startScores, currentView, winningHand);
}
$('#scores').onclick = $('#reviewScores').onclick = openScores;

function showResult(view) {
    const result = view.result;
    $('#result').hidden = !result;
    if (!result) return;
    $('#result').classList.toggle('win', result.wins.length > 0);
    $('#result').scrollTop = 0;
    setText($('#result h1'), result.title, winZh(result.title, view));
    $('#details').replaceChildren(...result.wins.map(win => winningHand(win, view.players)),
        ...result.lines.map(line => node('p', '', line)));
    $('#changes').classList.toggle('teams', view.players[0].partner !== undefined);
    $('#changes').replaceChildren(...result.changes.flatMap((change, i) => {
        const player = view.players[i];
        if (player.partner !== undefined && player.partner < i) return [];
        const row = node('div', '');
        const name = player.partner === undefined ? player.name :
            player.name + ' & ' + view.players[player.partner].name;
        const delta = (change > 0 ? '+' : '') + score(change);
        row.append(node('span', '', name),
            node('b', change > 0 ? 'gain' : change < 0 ? 'loss' : '', delta),
            node('b', '', score(player.score)));
        return row;
    }));
    $('#changes').hidden = view.finished;
}

function choiceButton(action, index) {
    const button = node('button', action.kind === 'pass' ? '' : 'primary', action.label,
        action.labelZh);
    button.dataset.action = index;
    if (action.tiles.length) {
        const icons = node('span', 'row');
        icons.append(...action.tiles.map(code => tile(code)));
        button.append(icons);
    }
    return button;
}

const autoWin = $('#autoWin');
const autoFlower = $('#autoFlower');
const noExposure = $('#noExposure');
const autoExcluded = $('#autoExcluded');
const playOptions = [autoWin, autoFlower, noExposure, autoExcluded];
const playKey = 'majorca.playOptions';
let deal;
let offered = [];
function beginDeal({deal: index, mcr}) {
    if (deal === index) return;
    const firstView = deal === undefined;
    deal = index;
    twoHand.reset();
    $('#handPopup').close();
    stopDrag();
    discardedIndex = undefined;
    ownRack.replaceChildren();
    previousCalls = [];
    for (const seat of seats) {
        clearTimeout(seat.noticeTimer);
        seat.pendingCall = undefined;
        seat.notice.replaceChildren();
    }
    // Auto flower is a match preference. All other choices last one deal.
    for (const option of playOptions) {
        if (firstView || !mcr || option !== autoFlower) option.checked = false;
    }
    if (!firstView) return;

    // A refresh can reconnect this seat after the table has advanced.
    try {
        const saved = JSON.parse(sessionStorage.getItem(playKey));
        if (saved?.token === token) {
            for (const option of playOptions) {
                if (option === autoFlower ? mcr : saved.deal === deal)
                    option.checked = !!saved[option.id];
            }
        } else {
            sessionStorage.removeItem(playKey);
        }
    } catch { /* Optional storage. */ }
}

for (const option of playOptions) {
    option.onchange = () => {
        try {
            sessionStorage.setItem(playKey, JSON.stringify({
                token, deal, ...Object.fromEntries(playOptions.map(input => [input.id, input.checked]))
            }));
        } catch { /* Keep this tab's choice. */ }
        if (!pending && offered.length) showCalls();
    };
}

// Select physical copies. The visual sort is independent of the server's hand order.
function showExchange(bar) {
    const {count, sameSuit} = offered[0];
    const hand = [...seats[0].rack.querySelectorAll('button.tile')];
    const selected = new Set();
    const confirm = node('button', 'primary');
    const suit = piece => piece.dataset.code[1];
    const totals = new Map();
    for (const piece of hand)
        totals.set(suit(piece), (totals.get(suit(piece)) || 0) + 1);
    bar.append(node('span', '', 'Pick ' + count + (sameSuit ? ' of one suit' : ' tiles'),
        '选择 ' + count + ' 张' + (sameSuit ? '同花色的牌' : '牌')), confirm);
    function refresh() {
        const first = selected.values().next().value;
        for (const piece of hand) {
            const picked = selected.has(piece);
            const eligible = !sameSuit || (first ? suit(piece) === suit(first) : totals.get(suit(piece)) >= count);
            setAttr(piece, 'aria-label', 'Exchange ' + tileName(piece.dataset.code), '换出' + tileZh(piece.dataset.code));
            piece.setAttribute('aria-pressed', String(picked));
            piece.disabled = !picked && (!eligible || selected.size === count);
            piece.classList.toggle('unavailable', piece.disabled);
            piece.onclick = () => {
                if (pending) return;
                if (picked) selected.delete(piece);
                else selected.add(piece);
                refresh();
            };
        }
        setText(confirm, 'Exchange ' + selected.size + '/' + count, '换牌 ' + selected.size + '/' + count);
        confirm.disabled = selected.size !== count;
    }
    confirm.onclick = () => act(0, [...selected].map(piece => Number(piece.dataset.handIndex)));
    refresh();
}

function showSuits(bar) {
    const hand = [...seats[0].rack.querySelectorAll('button.tile')];
    const choices = offered.map((action, index) => {
        const suit = suitCodes[action.suit];
        const count = hand.filter(piece => piece.dataset.code[1] === suit).length;
        return {action, index, suit, count};
    });
    const fewest = Math.min(...choices.map(choice => choice.count));
    choices.sort((a, b) => rackOrder.indexOf(a.suit) - rackOrder.indexOf(b.suit));
    bar.append(node('span', '', 'Declare missing suit'));
    for (const {action, index, suit, count} of choices) {
        const button = choiceButton(action, index);
        button.classList.add('suit-choice');
        button.classList.toggle('primary', count === fewest);
        setAttr(button, 'aria-label', action.label + ', ' + count + (count === 1 ? ' tile' : ' tiles') +
            (count === fewest ? ', fewest' : ''), zh(action.label) + '，' + count + ' 张' +
            (count === fewest ? '，最少' : ''));
        button.prepend(suitIcon(suit));
        button.append(node('b', 'suit-count', count));
        bar.append(button);
    }
}

let reportPatternError;
const patternDialog = $('#patternDialog');
const patternSearch = $('#findPattern');
$('#reviewPatterns').onclick = () => patternDialog.close();

let declarationTurn;
function declarePatterns(action, me, bar) {
    if (action.selected) me = selectedHand(me, action);
    const concede = $('#acceptChonbo');
    concede.hidden = !action.allowChonbo;
    concede.onclick = () => {
        if (!pending && action.allowChonbo && confirm(tr(action.selected ?
            'Accept the point penalty and continue playing?' :
            'Accept Chonbo? You will pay the table penalty and cannot win this deal.')))
            act(0, undefined, []);
    };
    const reopen = node('button', 'primary', 'Declare patterns');
    reopen.onclick = () => patternDialog.showModal();
    bar.replaceChildren(reopen);
    const hand = action.ron ? [...me.hand, action.ron] : me.hand;
    const method = action.ron ? 'Ron' : 'Tsumo';
    setText($('#patternTitle'), method + ' · Declare patterns', winZh(method, {mcr: true}) + ' · 申报番种');
    $('#patternHand').replaceChildren(updateRack(node('div', 'row win-hand'),
        {...me, hand, drawn: !action.selected || !!action.ron || action.usedDraw}, null, true));

    // Wire order is selection order. A repeated pattern can have just one
    // rejected occurrence, even if other patterns were picked in between.
    const selected = [];
    const buttons = new Map();
    const flowerCount = me.exposures.filter(e => e.flowers).reduce((n, e) => n + e.tiles.length, 0);
    const submit = $('#submitPatterns');
    const clear = $('#clearPatterns');
    const list = $('#selectedPatterns');
    const groups = $('#patternGroups');
    groups.replaceChildren();
    patternSearch.value = '';

    function removeAt(index) {
        if (pending || index < 0) return;
        const [removed] = selected.splice(index, 1);
        // Removing an accepted pattern can change which later claims conflict.
        if (!removed.rejected)
            for (const item of selected.slice(index)) item.rejected = false;
        renderSelection();
    }

    function renderSelection() {
        if (!selected.some(item => item.rejected)) $('#patternError').textContent = '';
        list.replaceChildren();
        let points = 0, flowers = 0;
        for (const [fan, {choice, button, counter, remove}] of buttons) {
            const copies = selected.filter(item => item.fan === fan);
            const count = copies.length;
            choice.classList.toggle('chosen', !!count);
            choice.classList.toggle('rejected', copies.some(item => item.rejected));
            remove.hidden = !count;
            if (counter) {
                counter.textContent = count ? '×' + count : '';
                button.disabled = count >= fan.maxCount;
            } else {
                button.setAttribute('aria-pressed', String(!!count));
            }
        }
        selected.forEach(({fan, rejected}, index) => {
            if (fan.flowers) flowers = flowerCount;
            else points += fan.points;
            const name = patternZh(fan.name, {mcr: true});
            const chip = node('button', rejected ? 'rejected' : '', fan.name + '  ×', name + '  ×');
            setAttr(chip, 'aria-label', (rejected ? 'Rejected. ' : '') + 'Remove ' + fan.name,
                (rejected ? '申报无效。' : '') + '移除' + name);
            chip.onclick = () => removeAt(index);
            list.append(chip);
        });
        clear.disabled = !selected.length;
        if (!selected.length) setText(list, 'Your selections appear here. Tap one to remove a copy.');
        submit.disabled = points < action.minimum;
        setText($('#patternTotal'), points + ' / ' + action.minimum + ' minimum' +
            (flowers ? '  + ' + flowers + (flowers === 1 ? ' flower' : ' flowers') : ''),
            points + ' 番 / ' + action.minimum + ' 番起和' + (flowers ? '  + ' + flowers + ' 花' : ''));
    }

    reportPatternError = message => {
        selected.forEach((item, index) => item.rejected = message.rejected?.includes(index));
        renderSelection();
        setText($('#patternError'), message.message);
        list.querySelector('.rejected')?.scrollIntoView({block: 'nearest'});
    };

    let value, group;
    for (const fan of action.patterns) {
        if (value !== fan.points) {
            value = fan.points;
            group = node('section', 'patternGroup');
            group.append(node('b', '', value + (value === 1 ? ' pt' : ' pts'), value + ' 番'));
            groups.append(group);
        }
        const choice = node('div', 'patternChoice');
        const name = patternZh(fan.name, {mcr: true});
        const button = node('button', '', fan.name + (fan.flowers ? ' (all)' : ''),
            name + (fan.flowers ? '（全部）' : ''));
        const counter = fan.maxCount > 1 ? node('span', 'patternCount') : null;
        if (counter) button.append(counter);
        button.onclick = () => {
            if (pending) return;
            const index = selected.findIndex(item => item.fan === fan);
            if (!counter && index >= 0) return removeAt(index);
            selected.push({fan, rejected: false});
            renderSelection();
        };
        const remove = node('button', 'patternRemove', '×');
        setAttr(remove, 'aria-label', (counter ? 'Remove one ' : 'Remove ') + fan.name,
            (counter ? '移除一次' : '移除') + name);
        remove.onclick = () => removeAt(selected.findLastIndex(item => item.fan === fan));
        buttons.set(fan, {choice, button, counter, remove});
        choice.append(button, remove);
        group.append(choice);
    }
    patternSearch.oninput = () => {
        // The WMO prints 单调将. Accept the common spelling 单钓将 too.
        const query = patternSearch.value.toLowerCase().trim().replace('钓', '调');
        for (const [fan, {choice}] of buttons)
            choice.hidden = !fan.name.toLowerCase().includes(query) &&
                !patternZh(fan.name, {mcr: true}).includes(query) && String(fan.points) !== query;
        for (const section of groups.children)
            section.hidden = !section.querySelector('.patternChoice:not([hidden])');
        groups.scrollTop = 0;
    };
    clear.onclick = () => {
        if (pending) return;
        selected.length = 0;
        renderSelection();
    };
    submit.onclick = () => {
        if (pending) return;
        const patterns = selected.map(item => item.fan.id);
        if (!patterns.length && (action.minimum > 0 || !confirm(tr('Submit a zero-point win?')))) return;
        submit.disabled = true;
        act(0, undefined, patterns);
    };
    renderSelection();
    if (!patternDialog.open) patternDialog.showModal();
    groups.scrollTop = 0;
}

function showCalls() {
    const bar = $('#actions');
    bar.replaceChildren();
    if (offered[0]?.kind === 'exchange') return showExchange(bar);
    if (offered[0]?.kind === 'suit') return showSuits(bar);
    if (!autoExcluded.parentElement.hidden) {
        clearTimeout(discardTimer);
        // The DOM is in rack order, with the draw on the right. Never skip
        // a win, Kong or other choice to make an automatic discard.
        if (autoExcluded.checked && offered.every(a => a.kind === 'discard')) {
            function discardExcluded() {
                if (drag) {
                    discardTimer = setTimeout(discardExcluded, 150);
                    return;
                }
                const first = ownRack.querySelector('button.excluded[data-action]');
                if (first) act(Number(first.dataset.action));
            }
            discardTimer = setTimeout(discardExcluded, 450);
        }
    }
    const win = offered.findIndex(a => a.kind === 'win');
    if (win >= 0 && currentView?.twoHand) {
        if (autoWin.checked && !autoWin.parentElement.hidden) {
            const me = currentView.players[self];
            const mask = me.exposures.reduce((m, a, i) => a.flowers ? m : m | (1 << i), 0);
            return act(win, [(1 << me.hand.length) - 1, mask]);
        }
    } else if (autoWin.checked && win >= 0) return act(win);
    // A complete subset of the two-hand pool can coexist with a drawn flower.
    // Only an actual Auto Win above takes priority over replacing it.
    if (autoFlower.checked && !autoFlower.parentElement.hidden) {
        const flower = offered.findIndex(a => a.kind === 'flower');
        if (flower >= 0) return act(flower);
    }

    // Keep the original server indices, including when Ron and Pung coexist.
    const skip = noExposure.checked && offered.some(a => a.kind === 'exposure');
    const pass = offered.findIndex(a => a.kind === 'pass');
    if (skip && pass >= 0 && offered.every(a => a.kind === 'pass' || a.kind === 'exposure'))
        return act(pass);
    offered.forEach((action, i) => {
        if (currentView?.twoHand && action.kind === 'win') return;
        if (action.discard === undefined && !(skip && action.kind === 'exposure'))
            bar.append(choiceButton(action, i));
    });
}

function showActions(view, actions) {
    const bar = $('#actions');
    $('#resultChoices').replaceChildren();
    autoFlower.parentElement.hidden = !view.mcr;
    autoWin.parentElement.hidden = !!view.twoHand && !view.autoSingle;
    if (view.twoHand && view.result) $('#handPopup').close();
    autoExcluded.parentElement.hidden = !view.sichuan || !(view.players[self].excluded >= 0);
    $('#playOptions').hidden = !!view.result;
    $('#playOptions').classList.toggle('choosing', ['suit', 'exchange'].includes(actions[0]?.kind));
    $('#status').hidden = true;
    for (const action of actions) action.labelZh = callZh(action.label, view);
    offered = view.result ? [] : actions;
    if (actions[0]?.kind === 'patterns') {
        $('#playOptions').hidden = true;
        // Another seat can respond while the claimant is picking patterns.
        if (declarationTurn === turn && reportPatternError) return;
        declarationTurn = turn;
        return declarePatterns(actions[0], view.players[self], bar);
    }
    patternDialog.close();
    reportPatternError = undefined;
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
}

$('#review').onclick = () => {
    $('#result').hidden = true;
    $('#detailsButton').hidden = false;
};
for (const [set, label] of Object.entries(tileSets)) {
    const option = node('button', 'setOption');
    setAttr(option, 'aria-label', label);
    const preview = node('span', 'row');
    preview.setAttribute('aria-hidden', 'true');
    for (const code of ['1s', '3m', '0p', '1z', '1f'])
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
const panels = ['tiles', 'help'];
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

let socket, self, turn, pending, retryTimer, discardTimer, heartbeat;
let retries = 0, restoring = false, joining, botAfter;
function request(packet) {
    if (packet.type === 'join') joining = packet;
    socket.send(JSON.stringify(packet));
}
$('#takeover').onclick = () => {
    $('#takeover').hidden = true;
    request({...joining, takeover: true});
};
$('#seatInfo').onclick = () => {
    setText($('#myTable'), (room || 'Default table') + ' · Player ' + (self + 1),
        (room || '默认牌桌') + ' · 玩家 ' + (self + 1));
    if (botAfter)
        setText($('#myPolicy'), 'A bot steps in after ' + botAfter + ' seconds offline, until you return.',
            '断线 ' + botAfter + ' 秒后由电脑代打，直到你回来。');
    else
        setText($('#myPolicy'), 'The table waits when you need to act.');
    $('#mySecret').value = (room || 'default') + '.' + token;
    setText($('#copySecret'), 'Copy code');
    $('#seatDialog').showModal();
};
$('#seatDialog').onclose = () => { $('#mySecret').value = ''; };
$('#copySecret').onclick = async () => {
    const input = $('#mySecret');
    input.select();
    try {
        await navigator.clipboard.writeText(input.value);
        setText($('#copySecret'), 'Copied');
    } catch {
        input.focus();
        input.select();
        setText($('#copySecret'), 'Select and copy the code');
    }
};
function goHome() {
    if (token && !finished && !$('#table').hidden &&
        !confirm(tr('Leave this match? You will lose access to your seat.'))) return;
    if (socket.readyState === WebSocket.OPEN && token && !joining)
        socket.send(JSON.stringify({type: 'leave'}));
    room = '';
    remember('');
    deal = undefined;
    finished = false;
    $('#penalty').hidden = true;
    history.replaceState(null, '', location.pathname);
    connect();
}
$('#back').onclick = $('#home').onclick = goHome;
function connection(title, text, retry = false) {
    clearDiscard();
    scoreSheet.close();
    $('#gauntletHelp').hidden = true;
    $('#scores').hidden = true;
    $('#seatDialog').close();
    $('#seatInfo').hidden = $('#takeover').hidden = true;
    $('#joinDialog').close();
    $('#popup').close();
    patternDialog.close();
    declarationTurn = undefined;
    $('#handPopup').close();
    $('#penalty').hidden = true;
    stopDrag();
    clearTimeout(discardTimer);
    offered = [];
    $('#connection').hidden = false;
    setText($('#connection h1'), title);
    setText($('#connection p'), text);
    $('#retry').hidden = !retry;
    $('#menu').hidden = $('#joinTable').hidden = $('#home').hidden = true;
    $('#back').hidden = !retry;
    $('#table').hidden = $('footer').hidden = $('#result').hidden = true;
}

function receive(message) {
    switch (message.type) {
    case 'pong':
        break;
    case 'replaced':
        socket.onclose = socket.onmessage = null;
        socket.close();
        remember('');
        connection('Seat transferred', 'Another browser took over your seat.');
        $('#back').hidden = false;
        break;
    case 'presence':
        offline = message.offline;
        if (!$('#table').hidden) {
            currentView.players.forEach((player, id) => {
                const { section } = seats[sideOf(player, currentView)];
                showPresence(section.querySelector('.plaque'), player, id);
            });
        }
        break;
    case 'handCheck':
        twoHand.checked(message);
        break;
    case 'menu':
        retries = 0;
        $('#menu').hidden = $('#joinTable').hidden = false;
        $('#connection').hidden = true;
        $('#create').disabled = false;
        showMenu(message, packet => {
            $('#create').disabled = true;
            request(packet);
        });
        break;
    case 'welcome':
        joining = undefined;
        offline = [];
        botAfter = message.botAfter;
        completedDeals = [];
        startScores = message.startScores;
        room = message.room || '';
        solo = !!room && message.humans === 1;
        $('#menu').hidden = $('#joinTable').hidden = true;
        restoring = message.token === token;
        if (!restoring) deal = undefined;
        remember(message.token);
        self = message.player;
        retries = 0;
        break;
    case 'lobby':
        connection(room ? 'Table ' + room : 'Waiting for players',
            `${message.joined} of ${message.needed} players connected` +
            (room ? '. Share the table code to invite the others.' : ''));
        $('#back').hidden = $('#seatInfo').hidden = false;
        break;
    case 'error':
        // A higher-priority call can supersede a choice in transit. Its
        // replacement state has already arrived, so leave that prompt alone.
        if (message.code === 'stale') break;
        if (message.code === 'patterns') {
            pending = false;
            if (!patternDialog.open) patternDialog.showModal();
            reportPatternError(message);
            break;
        }
        if (message.code === 'connected' && joining) {
            connection('Seat already connected', 'Taking over will disconnect the other browser.');
            $('#takeover').hidden = $('#back').hidden = false;
            break;
        }
        if (!$('#menu').hidden) {
            $('#create').disabled = false;
            setText($('#menuError'), message.message);
            break;
        }
        if (pending) {
            pending = false;
            discardedIndex = undefined;
            setText($('#status'), message.message);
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
        // A final Riichi refund revises the last row after acknowledgements.
        for (const entry of message.deals || []) completedDeals[entry.deal - 1] = entry;
        $('#scores').hidden = $('#reviewScores').hidden = !completedDeals.length;
        if (scoreSheet.open && (message.deals || view.finished))
            renderScoreSheet(scoreSheet, completedDeals, startScores, view, winningHand);
        clearDiscard();
        beginDeal(view);
        clearTimeout(discardTimer);
        turn = message.turn;
        pending = false;
        $('#connection').hidden = true;
        $('#seatInfo').hidden = view.finished;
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
        drawTable(view, self, discards, actions);
        showCallsOnTable(view);
        showResult(view);
        showActions(view, actions);
        if (autoDiscard) discardTimer = setTimeout(() => act(0), 450);
        finished = view.finished;
        if (finished) {
            socket.onclose = null;
            $('#seatDialog').close();
            remember('');
        }
        break;
    }
    }
}

function act(index, indices, patterns) {
    clearDiscard();
    clearTimeout(discardTimer);
    if (pending || socket.readyState !== WebSocket.OPEN) return;
    pending = true;
    discardedIndex = offered[index]?.discard;
    document.querySelectorAll('[data-action]').forEach(button => button.disabled = true);
    socket.send(JSON.stringify({type: 'act', turn, index, indices, patterns}));
}

document.addEventListener('click', event => {
    const button = event.target.closest('[data-action]');
    if (!button || button.disabled || pending) return;
    const index = Number(button.dataset.action);
    // Some touch browsers send a MouseEvent for click. Keyboard activation
    // has no pointer type and a click count of zero.
    const touch = event.pointerType === 'touch' ||
        (!event.pointerType && event.detail && ownRack.classList.contains('touch-input'));
    if (touch && offered[index]?.kind === 'discard' && button !== raisedTile) {
        clearDiscard();
        raisedTile = button;
        button.setAttribute('aria-pressed', 'true');
        return;
    }
    act(index);
});

// A silent network drop may leave an apparently open socket in the browser.
// Give the server time to answer before replacing a quiet connection.
function watchConnection() {
    clearTimeout(heartbeat);
    heartbeat = setTimeout(() => {
        if (socket.readyState !== WebSocket.OPEN) return;
        request({type: 'ping'});
        heartbeat = setTimeout(connect, 15000);
    }, 15000);
}

function connect() {
    clearTimeout(heartbeat);
    clearTimeout(retryTimer);
    if (socket) {
        socket.onopen = socket.onclose = socket.onmessage = null;
        socket.close();
    }
    joining = undefined;
    pending = false;
    connection('Connecting to table…', '');
    const protocol = location.protocol === 'https:' ? 'wss:' : 'ws:';
    socket = new WebSocket(protocol + '//' + location.host + '/play');
    heartbeat = setTimeout(connect, 15000);
    socket.onopen = () => {
        request(token || location.hash === '#join'
            ? {type: 'join', version: 1, token, room} : {type: 'menu'});
    };
    socket.onmessage = event => {
        clearTimeout(heartbeat);
        receive(JSON.parse(event.data));
        if (socket.onclose) watchConnection();
    };
    socket.onclose = () => {
        clearTimeout(heartbeat);
        const delay = Math.min(15, 2 ** retries++);
        connection('Connection lost', `Trying again in ${delay} s`, true);
        retryTimer = setTimeout(connect, delay * 1000);
    };
}
$('#retry').onclick = connect;
connect();
