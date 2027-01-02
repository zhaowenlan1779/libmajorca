import { tr, winZh, zh } from './i18n.js';

const winds = ['East', 'South', 'West', 'North'];
const points = n => n.toLocaleString('en-US');
const signed = n => (n > 0 ? '+' : '') + points(n);

function element(tag, text, style = '') {
    const item = document.createElement(tag);
    item.textContent = text;
    item.className = style;
    return item;
}

function roundName(entry, includeFamily = true) {
    const label = (includeFamily && entry.family ? tr(entry.family) + ' · ' : '') + tr(entry.round);
    return entry.honba ? label + ' · ' + tr(entry.honba + ' honba', entry.honba + ' 本场') : label;
}

// Columns stay in opening wind order, even when players rotate or the dealer repeats.
function columns(players, seats) {
    const order = players.map((_, id) => id).sort((a, b) => seats[a] - seats[b]);
    const result = [];
    for (const id of order) {
        const partner = players[id].partner;
        if (partner !== undefined && seats[partner] < seats[id]) continue;
        const ids = partner === undefined ? [id] : [id, partner];
        result.push({
            id,
            name: ids.map(i => tr(players[i].name)).join(' & '),
            wind: ids.map(i => tr(winds[seats[i]])).join(' / ')
        });
    }
    return result;
}

function outcomeLabel(entry, view) {
    const rules = entry.family ? {mcr: entry.family === 'MCR', zungjung: entry.family === 'Zung Jung',
        sichuan: entry.family === 'Sichuan'} : view;
    return tr(entry.title, winZh(entry.title, rules));
}

function preview(panel, entry, view, winningHand) {
    const players = view.players.map((p, i) => ({name: p.name, seat: entry.seats[i]}));
    panel.replaceChildren(element('h3', roundName(entry) + ' · ' + outcomeLabel(entry, view)));
    for (const win of entry.wins)
        panel.append(winningHand(win, players));
    for (const line of entry.lines)
        panel.append(element('p', tr(line)));
    if (!entry.wins.length) {
        const list = element('div', '', 'sheetSeats');
        for (const player of players.sort((a, b) => a.seat - b.seat))
            list.append(element('span', tr(winds[player.seat]) + ' · ' + tr(player.name)));
        panel.append(list);
    }
    panel.scrollTop = 0;
}

export function renderScoreSheet(dialog, deals, opening, view, winningHand) {
    const table = dialog.querySelector('table');
    const panel = dialog.querySelector('#dealPreview');
    const groups = columns(view.players, deals[0].seats);
    dialog.querySelector('#sheetTitle').textContent = view.family ?
        tr('Gauntlet') + ' · ' + tr('Global points') : tr('Score sheet');
    table.replaceChildren();
    const head = table.createTHead().insertRow();
    head.append(element('th', tr('Deal')));
    for (const group of groups) {
        const cell = element('th', group.name);
        cell.append(element('small', group.wind));
        head.append(cell);
    }
    head.append(element('th', tr('Outcome')));

    const body = table.createTBody();
    let selected;
    // Subtract settled balances so deposits, kong payments and penalties are
    // included exactly once, even if the result dialog only shows settlement.
    let previous = opening;
    for (const entry of deals) {
        const row = body.insertRow();
        const button = element('button', roundName(entry, false));
        if (entry.family) button.append(element('small', tr(entry.family)));
        button.type = 'button';
        button.setAttribute('aria-controls', panel.id);
        row.insertCell().append(button);
        for (const {id} of groups) {
            const total = entry.scores[id];
            const delta = total - previous[id];
            const cell = row.insertCell();
            cell.append(element('b', signed(delta), delta > 0 ? 'gain' : delta < 0 ? 'loss' : 'even'),
                element('small', points(total)));
        }
        previous = entry.scores;
        const outcome = row.insertCell();
        outcome.textContent = outcomeLabel(entry, view);
        const winners = new Set(entry.wins.filter(win => win.number !== 0).map(win => win.player));
        if (winners.size)
            outcome.append(element('small', [...winners].map(id => tr(view.players[id].name)).join(', ')));

        function select() {
            if (selected === row) return;
            selected?.removeAttribute('aria-current');
            selected = row;
            row.setAttribute('aria-current', 'true');
            preview(panel, entry, view, winningHand);
        }
        row.onclick = button.onfocus = select;
        row.onpointerenter = event => { if (event.pointerType === 'mouse') select(); };
        button.onkeydown = event => {
            if (!['ArrowDown', 'ArrowUp'].includes(event.key)) return;
            event.preventDefault();
            const next = event.key === 'ArrowDown' ? row.nextElementSibling : row.previousElementSibling;
            next?.querySelector('button').focus();
        };
        if (entry === deals.at(-1)) select();
    }
    // Match-end Riichi deposits can be awarded after the last deal.
    if (view.finished) {
        const final = view.players.map(p => p.score);
        const deposits = final.map((score, id) => score - previous[id]);
        if (deposits.some(Boolean)) {
            const row = body.insertRow();
            row.append(element('th', tr('Final deposits')));
            for (const {id} of groups) row.insertCell().textContent = signed(deposits[id]);
            row.insertCell();
        }
        previous = final;
    }
    const totals = table.createTFoot().insertRow();
    totals.append(element('th', tr('Total')));
    for (const {id} of groups)
        totals.insertCell().textContent = points(previous[id]);
    totals.insertCell();
    table.parentElement.scrollTop = table.parentElement.scrollHeight;
}
