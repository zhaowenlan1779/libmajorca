import { tile } from './tiles.js';
import { callZh, setAttr, setText } from './i18n.js';

const key = 'majorca.twoHand';
const weight = item => item.set ? 3 : 1;
const size = row => row.reduce((n, item) => n + weight(item), 0);

function items(player) {
    const pool = player.hand.map((code, index) => ({
        index, code, drawn: player.drawn && index === player.hand.length - 1
    }));
    player.exposures.forEach((set, index) => {
        if (!set.flowers) pool.push({index, set, code: set.tiles.slice(0, 3).join('') + ':' + set.called});
    });
    return pool;
}

// Place a new exposure before matching the remaining loose tiles. Otherwise
// a duplicate in the other row can be mistaken for a tile used in the call.
function placeExposure(rows, item) {
    const {tiles, called} = item.set;
    // The sideways tile came from the river. A concealed kong may have
    // two backs in the web view, but all four faces are the same.
    const held = tiles.filter((_, i) => i !== called)
        .map(code => code === '?' ? tiles[1] : code);
    function take(row, needed) {
        return row.filter(tile => {
            if (tile.set) return true;
            const i = needed.indexOf(tile.code);
            if (i < 0) return true;
            needed.splice(i, 1);
            return false;
        });
    }
    const [top, bottom] = rows.map(row => row.length - take(row, held.slice()).length);
    const preferTop = top === bottom ? size(rows[0]) < size(rows[1]) : top > bottom;
    const source = preferTop ? 0 : 1;
    rows[source] = take(rows[source], held);
    if (held.length) rows[1 - source] = take(rows[1 - source], held);
    rows[source].push(item);
}

// Match occurrences across calls and discards, which renumber the pool.
// Store only an arrangement of the player's own tiles in this browser tab.
function reconcile(pool, previous, single, discarded, order) {
    const rows = [[], []];
    const restoring = previous.some(row => row.length);
    if (restoring && !single) {
        // New sets append in call order. Upgrading a Pung keeps its slot.
        const oldCount = previous.flat().filter(item => item.set).length;
        const added = pool.filter(item => item.set).slice(oldCount);
        if (added.length) {
            previous = previous.map(row => row.slice());
            for (const item of added) placeExposure(previous, item);
        }
    }
    for (const [r, row] of previous.entries()) {
        for (const old of row) {
            if (!old.set && old.index === discarded) continue;
            // A held copy of the same face must not displace the actual
            // draw when restoring rows or refreshing a pending decision.
            // Two identical Chows can belong to different rows. Their
            // exposure indices stay stable until a hand is scored.
            let i = old.set && !single
                ? pool.findIndex(item => item.set && item.index === old.index)
                : pool.findIndex(item => item.code === old.code && !!item.drawn === !!old.drawn);
            if (i < 0 && old.drawn)
                i = pool.findIndex(item => item.code === old.code && !item.drawn);
            if (i >= 0) rows[single ? 0 : r].push(pool.splice(i, 1)[0]);
        }
    }
    pool.sort((a, b) => !!a.drawn - !!b.drawn || !!b.set - !!a.set ||
        (!a.set && !b.set ? order(a.code) - order(b.code) : 0));
    for (const item of pool) {
        const first = single || (restoring ?
            size(rows[0]) < size(rows[1]) : size(rows[0]) + weight(item) <= 14);
        rows[first ? 0 : 1].push(item);
    }
    return single ? rows.slice(0, 1) : rows;
}

function selection(row) {
    const masks = [0, 0];
    for (const item of row) masks[item.set ? 1 : 0] |= 1 << item.index;
    return masks;
}

export function selectedHand(me, action) {
    const [loose, sets] = action.selected;
    return {
        ...me,
        hand: me.hand.filter((_, i) => loose & (1 << i)),
        exposures: me.exposures.filter((set, i) => set.flowers || (sets & (1 << i))),
        drawn: action.usedDraw
    };
}

export function createTwoHandRack({node, order, exposure, auto, send, act, details}) {
    let layout = [], context, drag, revision = 0;
    const checks = new Map();

    function finishDrag() {
        if (!drag) return;
        if (drag.sweep)
            for (const {piece} of drag.sweep) piece.classList.remove('swept');
        drag.element.classList.remove('moving');
        drag.element.style.transform = '';
        if (drag.scrollLeft) {
            const line = drag.lines[drag.from];
            line.style.translate = '';
            line.parentElement.scrollLeft = drag.scrollLeft;
        }
        drag.rack.querySelector('.target')?.classList.remove('target');
        const {sweep, update} = drag;
        drag = undefined;
        if (update) updateOwn(update);
        else if (sweep) drawOwn();
    }

    function drawRow(row, playable) {
        const line = node('div', 'row handLine');
        const loose = row.filter(item => !item.set && !item.drawn);
        if (!playable || auto.checked) loose.sort((a, b) => order(a.code) - order(b.code));
        const sets = row.filter(item => item.set).sort((a, b) => b.index - a.index);
        const drawn = row.find(item => item.drawn);
        row.splice(0, row.length, ...loose, ...drawn ? [drawn] : [], ...sets);
        for (const item of row) {
            const element = item.set ? exposure(item.set) : tile(item.code, false,
                playable && context.discards.has(item.index));
            if (item.drawn) element.classList.add('drawn');
            if (playable) {
                element.dataset.item = row.indexOf(item);
                if (!item.set && context.discards.has(item.index))
                    element.dataset.action = context.discards.get(item.index);
            }
            line.append(element);
        }
        return line;
    }

    function completed(win) {
        const line = drawRow(items(win), false);
        line.classList.add('scored');
        const award = node('button', 'handAward', '+' + win.award);
        setAttr(award, 'title', 'Scored hands');
        line.onclick = () => details(win);
        line.append(award);
        return line;
    }

    function drawOwn() {
        const {rack, me, settled, actions, turn, storage, ended} = context;
        checks.clear();
        const offsets = [...rack.querySelectorAll('.handTrack')].map(track => track.scrollLeft);
        rack.replaceChildren();
        function appendRow(line) {
            const track = node('div', 'handTrack');
            track.append(line);
            rack.append(track);
            const offset = offsets.shift();
            if (offset) track.scrollLeft = offset;
        }
        if (settled.length) appendRow(completed(settled[0]));
        if (settled.length === 2) {
            appendRow(completed(settled[1]));
            return;
        }
        const index = actions.findIndex(action => action.kind === 'win');
        const win = actions[index];
        for (const row of layout) {
            const line = drawRow(row, !ended);
            line.classList.add('activeHand');
            const count = size(row);
            const badge = node('span', 'handCount', count);
            line.append(badge);
            appendRow(line);
            if (win && count === (win.ron ? 13 : 14)) {
                const masks = selection(row);
                checks.set(++revision, () => {
                    const button = node('button', 'handWin primary', win.label, callZh(win.label, {mcr:true}));
                    button.onclick = () => act(index, masks);
                    badge.replaceWith(button);
                });
                send({type:'checkHand', turn, index, revision, selection:masks});
            }
        }
        for (const flowers of me.exposures.filter(set => set.flowers)) rack.append(exposure(flowers));
        try {
            sessionStorage.setItem(key, JSON.stringify({storage, layout}));
        } catch { /* Optional storage. */ }
    }

    // Highlight in place until release. Intersect each pointer segment
    // with the original tiles so fast sweeps also pick up skipped faces.
    function sweep(event) {
        const {clientX: x, clientY: y} = event;
        for (const {piece, box} of drag.sweep) {
            const dy = y - drag.y;
            let start = drag.x, end = x;
            if (dy) {
                const a = (box.top - drag.y) / dy, b = (box.bottom - drag.y) / dy;
                const enter = Math.max(0, Math.min(a, b)), exit = Math.min(1, Math.max(a, b));
                if (enter > exit) continue;
                start += (x - drag.x) * enter;
                end = drag.x + (x - drag.x) * exit;
            } else if (y < box.top || y > box.bottom) continue;
            if (Math.min(start, end) <= box.right && Math.max(start, end) >= box.left)
                piece.classList.add('swept');
        }
        drag.x = x;
        drag.y = y;
    }

    // On Windows the context menu targets whatever is under the pointer
    // after release, which may be outside the rack once the tiles move.
    function suppressMenu(event) {
        event.preventDefault();
    }

    function enableDrag(rack) {
        rack.onpointerdown = event => {
            const right = event.button === 2 && layout.length === 2;
            if (!event.isPrimary || (!right && event.button !== 0) || drag) return;
            const element = event.target.closest('[data-item]');
            if (!element || !rack.contains(element)) return;
            const lines = [...rack.querySelectorAll('.activeHand')];
            const from = lines.indexOf(element.parentElement);
            const item = layout[from][element.dataset.item];
            const canMove = layout.length === 2 || !(auto.checked || item.drawn || item.set);
            if (!canMove && event.pointerType !== 'touch') return;
            drag = {element, item, lines, from, rack, canMove, id:event.pointerId, x:event.clientX, y:event.clientY};
            if (right) {
                event.preventDefault();
                window.addEventListener('contextmenu', suppressMenu, {once: true, capture: true});
                window.addEventListener('pointerdown', () => {
                    window.removeEventListener('contextmenu', suppressMenu, true);
                }, {once: true, capture: true});
                rack.setPointerCapture(event.pointerId);
                drag.sweep = Array.from(lines[from].querySelectorAll('[data-item]'),
                    piece => ({piece, box: piece.getBoundingClientRect()}));
                element.classList.add('swept');
                lines[1 - from].classList.add('target');
            } else element.setPointerCapture(event.pointerId);
        };
        rack.onpointermove = event => {
            if (event.pointerId !== drag?.id) return;
            if (drag.sweep) return sweep(event);
            const dx = event.clientX - drag.x, dy = event.clientY - drag.y;
            if (drag.pan) {
                drag.pan.scrollLeft = drag.startScroll - dx;
                return;
            }
            if (!drag.moving && Math.hypot(dx, dy) < 6) return;
            // Capture taps on the tile, but finish a drag on the rack so
            // releasing it can never also trigger the tile's discard.
            if (!drag.moving) {
                const line = drag.lines[drag.from];
                const track = line.parentElement;
                rack.setPointerCapture(event.pointerId);
                // A sideways swipe pans only an overfull row. Otherwise the
                // player can still rearrange tiles within the hand by touch.
                if (event.pointerType === 'touch' && Math.abs(dx) > Math.abs(dy) &&
                    track.scrollWidth > track.clientWidth) {
                    drag.pan = track;
                    drag.startScroll = track.scrollLeft;
                    track.scrollLeft = drag.startScroll - dx;
                    return;
                }
                if (!drag.canMove) return;
                drag.moving = true;
                // The track stops clipping during a drag. Preserve its scroll
                // position so the tile stays under the pointer.
                drag.scrollLeft = track.scrollLeft;
                if (drag.scrollLeft) line.style.translate = -drag.scrollLeft + 'px';
                drag.element.classList.add('moving');
            }
            drag.element.style.transform = 'translate(' + dx + 'px,' + dy + 'px)';
            drag.to = drag.lines.findIndex(line => {
                const r = line.getBoundingClientRect();
                return event.clientY >= r.top && event.clientY <= r.bottom;
            });
            drag.lines.forEach((line, i) => line.classList.toggle('target', i === drag.to));
        };
        rack.onpointerup = event => {
            if (event.pointerId !== drag?.id) return;
            const {item, lines, from, to, moving} = drag;
            if (drag.sweep) {
                sweep(event);
                const moved = drag.sweep.filter(({piece}) => piece.classList.contains('swept'))
                    .map(({piece}) => layout[from][piece.dataset.item]);
                layout[from] = layout[from].filter(entry => !moved.includes(entry));
                layout[1 - from].push(...moved);
                finishDrag();
                return;
            }
            finishDrag();
            if (!moving || to < 0 || (from === to && (item.drawn || item.set || auto.checked))) return;
            const before = [...lines[to].querySelectorAll(':scope > [data-item]')].find(piece => {
                const candidate = layout[to][piece.dataset.item];
                if (candidate === item || candidate.set || candidate.drawn) return false;
                const rect = piece.getBoundingClientRect();
                return event.clientX < rect.left + rect.width / 2;
            });
            const next = before && layout[to][before.dataset.item];
            layout[from].splice(layout[from].indexOf(item), 1);
            layout[to].splice(next ? layout[to].indexOf(next) : layout[to].length, 0, item);
            drawOwn();
        };
        rack.onpointercancel = finishDrag;
        rack.onlostpointercapture = event => {
            if (event.target === rack || (!drag?.moving && !drag?.pan)) finishDrag();
        };
    }
    function updateOwn(next) {
        const {storage, me, settled, discarded, rack} = next;
        if (context?.storage !== storage) {
            layout = [];
            try {
                const saved = JSON.parse(sessionStorage.getItem(key));
                if (saved?.storage === storage) layout = saved.layout;
            } catch { /* Optional storage. */ }
        }
        layout = reconcile(items(me), layout, !!settled.length, discarded, order);
        context = next;
        drawOwn();
        enableDrag(rack);
    }

    window.addEventListener('blur', finishDrag);
    return {
        render(rack, player, settled, own) {
            if (!own) {
                rack.replaceChildren();
                for (const win of settled) rack.append(completed(win));
                if (settled.length < 2) {
                    const rows = reconcile(items(player), [], !!settled.length, undefined, order);
                    for (const row of rows) rack.append(drawRow(row, false));
                }
                for (const flowers of player.exposures.filter(set => set.flowers)) rack.append(exposure(flowers));
                return;
            }
            const next = {...own, rack, me:player, settled};
            // Opponents may act during a sweep. Keep its hit boxes fixed,
            // then reconcile the moved tiles with the newest pool on release.
            if (drag?.sweep && own.storage === context.storage && !own.ended && !settled.length) {
                checks.clear();
                drag.update = next;
                return;
            }
            drag = undefined;
            updateOwn(next);
        },
        checked(message) {
            if (message.valid && message.turn === context?.turn) checks.get(message.revision)?.();
            checks.delete(message.revision);
        },
        sort() {
            if (drag?.sweep) finishDrag();
            else if (context) {
                drag = undefined;
                drawOwn();
            }
        },
        reset() {
            drag = undefined;
            if (context) {
                const {rack} = context;
                rack.onpointerdown = rack.onpointermove = rack.onpointerup = null;
                rack.onpointercancel = rack.onlostpointercapture = null;
            }
            checks.clear();
            context = undefined;
            layout = [];
        }
    };
}
