import { showMenu } from './menu.js';
import { installTiles, selectTileSet, selectedTileSet, suitIcon, tile, tileName, tileSets } from './tiles.js';

await installTiles();
const $ = selector => document.querySelector(selector);
// Suit IDs follow the engine. Both the rack and the declaration prompt use rackOrder.
const suitCodes = 'msp';
const rackOrder = 'mpsz';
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
    if (player.excluded >= 0)
        panel.append(suitIcon(suitCodes[player.excluded]));
    if (player.disqualified)
        panel.append(node('b', 'seat-state', 'Dead hand'));
    if (player.won)
        panel.append(node('b', 'seat-state', player.winType || 'Won'));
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
        const order = drawn ? Infinity : rackOrder.indexOf(code[1]) * 10 + rank;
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
        piece.classList.toggle('sideways', !winning && drawn && player.winType === 'Tsumo');
        if (discards) {
            const excluded = player.excluded >= 0 && code[1] === suitCodes[player.excluded];
            piece.classList.toggle('excluded', excluded);
            piece.dataset.handIndex = index;
            piece.onclick = null;
            piece.removeAttribute('aria-pressed');
            piece.setAttribute('aria-label', 'Discard ' + piece.title + (excluded ? ' (excluded suit)' : ''));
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
    for (const exposure of player.exposures) {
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

const callEntries = [];

function logEntry(text) {
    const entry = node('li', '', text);
    $('#log').prepend(entry);
    if ($('#log').childElementCount > 100) $('#log').lastChild.remove();
    $('#history').disabled = false;
    return entry;
}

function recordCalls(view) {
    // A losing proposal stays in History, but leaves the table as soon
    // as another claim wins. A confirmed call replaces its own proposal.
    for (const seat of seats) {
        if (seat.pendingCall !== undefined && (view.result || !view.calls[seat.pendingCall]?.pending)) {
            seat.notice.replaceChildren();
            seat.pendingCall = undefined;
        }
    }
    // Indices stay stable when an announced claim becomes an accepted call.
    // Keep both simultaneous Rons, even when they arrive with the result.
    for (const [i, call] of view.calls.entries()) {
        const player = view.players[call.player];
        const tiles = call.tiles?.map(tileName).join(', ');
        const label = call.label + (call.proposed ? '?' : '');
        const text = player.name + ' · ' + label + (tiles ? ' · ' + tiles : '');
        const previous = callEntries[i];
        if (previous?.textContent === text) continue;
        if (previous) previous.textContent = text;
        else callEntries.push(logEntry(text));

        if (view.result || (restoring && !call.pending)) continue;
        const side = (player.seat - view.players[self].seat + 4) % 4;
        const seat = seats[side];
        clearTimeout(seat.noticeTimer);
        seat.notice.textContent = call.short;
        seat.notice.classList.toggle('proposed', call.proposed);
        seat.pendingCall = call.pending ? i : undefined;
        if (!call.pending)
            seat.noticeTimer = setTimeout(() => seat.notice.replaceChildren(), 1800);
    }
    restoring = false;
}

function drawTable(view, self, discards) {
    for (const id of ['round', 'remaining', 'honba', 'sticks']) {
        $('#' + id).textContent = view[id];
    }
    $('#indicators').hidden = $('.counters').hidden = $('#riichiHelp').hidden = !!view.sichuan || !!view.zungjung || !!view.mcr;
    $('#zungjungHelp').hidden = !view.zungjung;
    $('#mcrHelp').hidden = !view.mcr;
    $('#sichuanHelp').hidden = !view.sichuan;
    updateIndicators($('#dora'), view.dora);
    updateIndicators($('#ura'), view.ura);

    view.players.forEach((player, id) => {
        const side = (player.seat - view.players[self].seat + 4) % 4;
        const { section, rack, river } = seats[side];
        section.setAttribute('aria-label', player.name + ' · ' + winds[player.seat]);
        section.classList.toggle('active', view.active === id);
        section.classList.toggle('won', !!player.winType);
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
    header.append(node('th', '', win.sichuan || win.zungjung || win.mcr ? 'Pattern' : 'Yaku'), node('th', '', win.unit));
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
    if (win.zungjung && win.yaku.reduce((sum, item) => sum + item.value, 0) > win.total)
        total.cells[0].textContent = 'Total (capped)';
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
    if (win.mcr) {
        panel.append(node('p', '', (win.from === -1 ? 'Tsumo' : 'Ron') + ' \u00b7 ' + win.points + ' points'));
    } else if (win.zungjung) {
        const excess = win.responsible >= 0 && win.points > win.threshold;
        const payment = excess ? 'Excess paid by ' + players[win.responsible].name
            : win.points + (win.points === 1 ? ' point each' : ' points each');
        panel.append(node('p', '', payment + ' · Winner collects ' + (3 * win.points)));
    } else if (win.sichuan) {
        const payment = win.from === -1 ? ' per active opponent' : '';
        panel.append(node('p', '', (win.from === -1 ? 'Tsumo' : 'Ron') +
            ' · ' + win.points + (win.points === 1 ? ' point' : ' points') + payment));
    } else panel.append(bonuses);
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
const autoFlower = $('#autoFlower');
const noExposure = $('#noExposure');
const autoExcluded = $('#autoExcluded');
const playOptions = [autoWin, autoFlower, noExposure, autoExcluded];
const playKey = 'majorca.playOptions';
let deal;
let offered = [];
function beginDeal(index) {
    if (deal === index) return;
    deal = index;
    callEntries.length = 0;
    for (const seat of seats) {
        clearTimeout(seat.noticeTimer);
        seat.pendingCall = undefined;
        seat.notice.replaceChildren();
    }
    for (const option of playOptions) option.checked = false;
    // Only restore a refresh of this seat in this very deal, even on repeats.
    try {
        const saved = JSON.parse(sessionStorage.getItem(playKey));
        if (saved?.token === token && saved.deal === deal) {
            for (const option of playOptions) option.checked = !!saved[option.id];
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
    bar.append(node('span', '', 'Pick ' + count + (sameSuit ? ' of one suit' : ' tiles')), confirm);
    function refresh() {
        const first = selected.values().next().value;
        for (const piece of hand) {
            const picked = selected.has(piece);
            const eligible = !sameSuit || (first ? suit(piece) === suit(first) : totals.get(suit(piece)) >= count);
            piece.setAttribute('aria-label', 'Exchange ' + piece.title);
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
        confirm.textContent = 'Exchange ' + selected.size + '/' + count;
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
        button.setAttribute('aria-label', action.label + ', ' + count + (count === 1 ? ' tile' : ' tiles') +
            (count === fewest ? ', fewest' : ''));
        button.prepend(suitIcon(suit));
        button.append(node('b', 'suit-count', count));
        bar.append(button);
    }
}

const patternDialog = $('#patternDialog');
const patternSearch = $('#findPattern');
$('#reviewPatterns').onclick = () => patternDialog.close();

function declarePatterns(action, me, bar) {
    const concede = $('#acceptChonbo');
    concede.hidden = !action.allowChonbo;
    concede.onclick = () => {
        if (!pending && action.allowChonbo && confirm('Accept Chonbo? You will pay the table penalty and cannot win this deal.'))
            act(0, undefined, []);
    };
    const reopen = node('button', 'primary', 'Declare patterns');
    reopen.onclick = () => patternDialog.showModal();
    bar.replaceChildren(reopen);
    const hand = action.ron ? [...me.hand, action.ron] : me.hand;
    $('#patternTitle').textContent = (action.ron ? 'Ron' : 'Tsumo') + ' · Declare patterns';
    $('#patternHand').replaceChildren(updateRack(node('div', 'row win-hand'),
        {...me, hand, drawn: true}, null, true));

    const selected = new Map();
    const buttons = new Map();
    const flowerCount = me.exposures.filter(e => e.flowers).reduce((n, e) => n + e.tiles.length, 0);
    const submit = $('#submitPatterns');
    const clear = $('#clearPatterns');
    const list = $('#selectedPatterns');
    const groups = $('#patternGroups');
    groups.replaceChildren();
    patternSearch.value = '';

    function setCount(fan, count) {
        if (pending) return;
        if (count > 0) selected.set(fan, count);
        else selected.delete(fan);
        renderSelection();
    }

    function renderSelection() {
        $('#patternError').textContent = '';
        list.replaceChildren();
        let points = 0, flowers = 0;
        for (const [fan, {choice, button, counter, remove}] of buttons) {
            const count = selected.get(fan) || 0;
            choice.classList.toggle('chosen', !!count);
            remove.hidden = !count;
            if (counter) {
                counter.textContent = count ? '×' + count : '+';
                button.disabled = count >= fan.maxCount;
            } else {
                button.setAttribute('aria-pressed', String(!!count));
            }
            if (!count) continue;
            if (fan.flowers) flowers = flowerCount;
            else points += count * fan.points;
            const name = fan.name + (count > 1 ? ' ×' + count : '');
            const chip = node('button', '', name + '  ×');
            chip.setAttribute('aria-label', remove.getAttribute('aria-label'));
            chip.onclick = remove.onclick;
            list.append(chip);
        }
        clear.disabled = !selected.size;
        if (!selected.size) list.textContent = 'Your selections appear here. Tap one to remove a copy.';
        submit.disabled = points < action.minimum;
        $('#patternTotal').textContent = points + ' / ' + action.minimum + ' minimum' +
            (flowers ? '  + ' + flowers + (flowers === 1 ? ' flower' : ' flowers') : '');
    }

    let value, group;
    for (const fan of action.patterns) {
        if (value !== fan.points) {
            value = fan.points;
            group = node('section', 'patternGroup');
            group.append(node('b', '', value + (value === 1 ? ' pt' : ' pts')));
            groups.append(group);
        }
        const choice = node('div', 'patternChoice');
        const button = node('button', '', fan.name + (fan.flowers ? ' (all)' : ''));
        const counter = fan.maxCount > 1 ? node('span', 'patternCount') : null;
        if (counter) button.append(counter);
        button.onclick = () => {
            const count = selected.get(fan) || 0;
            setCount(fan, fan.maxCount === 1 && count ? 0 : count + 1);
        };
        const remove = node('button', 'patternRemove', '×');
        remove.setAttribute('aria-label', (counter ? 'Remove one ' : 'Remove ') + fan.name);
        remove.onclick = () => setCount(fan, selected.get(fan) - 1);
        buttons.set(fan, {choice, button, counter, remove});
        choice.append(button, remove);
        group.append(choice);
    }
    patternSearch.oninput = () => {
        const query = patternSearch.value.toLowerCase().trim();
        for (const [fan, {choice}] of buttons)
            choice.hidden = !fan.name.toLowerCase().includes(query) && String(fan.points) !== query;
        for (const section of groups.children)
            section.hidden = !section.querySelector('.patternChoice:not([hidden])');
        groups.scrollTop = 0;
    };
    clear.onclick = () => {
        if (pending) return;
        selected.clear();
        renderSelection();
    };
    submit.onclick = () => {
        if (pending) return;
        const patterns = [...selected].flatMap(([fan, n]) => Array(n).fill(fan.id));
        if (!patterns.length && (action.minimum > 0 || !confirm('Submit a zero-point win?'))) return;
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
            const first = seats[0].rack.querySelector('button.excluded[data-action]');
            if (first) {
                const index = Number(first.dataset.action);
                discardTimer = setTimeout(() => act(index), 450);
            }
        }
    }
    const win = offered.findIndex(a => a.kind === 'win');
    if (autoWin.checked && win >= 0) return act(win);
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
        if (action.discard === undefined && !(skip && action.kind === 'exposure'))
            bar.append(choiceButton(action, i));
    });
}

function showActions(view, actions) {
    const bar = $('#actions');
    $('#resultChoices').replaceChildren();
    autoFlower.parentElement.hidden = !view.mcr;
    autoExcluded.parentElement.hidden = !view.sichuan || !(view.players[self].excluded >= 0);
    $('#playOptions').hidden = !!view.result || ['suit', 'exchange'].includes(actions[0]?.kind);
    $('#status').hidden = true;
    offered = view.result ? [] : actions;
    if (actions[0]?.kind === 'patterns') {
        $('#playOptions').hidden = true;
        return declarePatterns(actions[0], view.players[self], bar);
    }
    patternDialog.close();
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
    if (text && $('#log').firstChild?.textContent !== text) logEntry(text);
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
let retries = 0, restoring = false;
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
    patternDialog.close();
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
        restoring = message.token === token;
        if (!restoring) deal = undefined;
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
        if (message.code === 'patterns') {
            pending = false;
            $('#submitPatterns').disabled = false;
            $('#patternError').textContent = message.message;
            if (!patternDialog.open) patternDialog.showModal();
            break;
        }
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
        recordCalls(view);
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

function act(index, indices, patterns) {
    clearTimeout(discardTimer);
    if (pending || socket.readyState !== WebSocket.OPEN) return;
    pending = true;
    document.querySelectorAll('[data-action]').forEach(button => button.disabled = true);
    socket.send(JSON.stringify({type: 'act', turn, index, indices, patterns}));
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
