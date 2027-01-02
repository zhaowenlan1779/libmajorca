import { setAttr } from './i18n.js';

// Classic and Black use the bundled FluffyStuff SVG artwork. The labeled
// faces below use an inline sprite with a 64 × 84 coordinate system.
export const tileSets = { classic: 'Classic', black: 'Black', labeled: 'Labeled' };
const preference = 'majorca.tileset';
let selected = 'classic';
try {
    const saved = localStorage.getItem(preference);
    if (Object.hasOwn(tileSets, saved)) selected = saved;
} catch { /* Browser storage is optional. */ }

const black = '#142c47', green = '#00714d', red = '#c32b24', ivory = '#fff9e9';
const suits = { m: 'characters', s: 'bamboo', p: 'circles' };
const honors = ['East', 'South', 'West', 'North', 'White dragon', 'Green dragon', 'Red dragon'];

export function tileName(code) {
    if (code === '?') return 'Face down';
    const [rank, suit] = code;
    if (suit === 'f') return ['Spring', 'Summer', 'Autumn', 'Winter', 'Plum', 'Orchid', 'Chrysanthemum', 'Bamboo'][rank - 1];
    if (suit === 'z') return honors[rank - 1];
    return (rank === '0' ? 'Red 5' : rank) + ' of ' + suits[suit];
}

const suitsZh = { m: '万', s: '条', p: '筒' };
export function tileZh(code) {
    if (code === '?') return '牌背';
    const [rank, suit] = code;
    if (suit === 'f') return '春夏秋冬梅兰菊竹'[rank - 1];
    if (suit === 'z') return '东南西北白发中'[rank - 1];
    return (rank === '0' ? '赤五' : '一二三四五六七八九'[rank - 1]) + suitsZh[suit];
}

function repeatAround(n, shape) {
    return Array.from({length: n}, (_, i) =>
        `<g transform="rotate(${i * 360 / n})">${shape}</g>`).join('');
}

function circle(r, color) {
    return `<circle r="${r}" fill="${color}"/>`;
}

function pin() {
    return circle(10, 'currentColor') + circle(7, ivory) + circle(5.8, 'currentColor') +
        circle(2.3, ivory);
}

function wheel(ink) {
    return `<g transform="translate(32 45)">
        ${circle(28, ink || black)}${circle(25, ivory)}${circle(24, ink || green)}
        ${repeatAround(12, '<path fill="' + ivory + '" d="M0-23Q6-21 0-11Q-6-21 0-23"/>')}
        ${circle(13, ink || black)}${circle(11, ivory)}${circle(9, ink || red)}
        ${repeatAround(6, '<ellipse cy="-5" rx="1.3" ry="2.6" fill="' + ivory + '"/>')}
        ${circle(1.5, ivory)}</g>`;
}

function sprig() {
    return `<path fill="currentColor" d="M-6-10Q0-14 6-10L4-2Q8 0 4 2L6 10Q0 14-6 10L-4 2Q-8 0-4-2Z"/>
        <path stroke="${ivory}" stroke-width="1.5" d="M-1-9V-2M-1 2V9M-4 0H4"/>`;
}

// Suit emblems stay legible at score-panel size, independent of the tile set.
const emblems = {
    m: '<path fill="#b12923" d="M2 4H22V7H12L11.6 10H21L20 19Q20 23 13 21L12 18Q17 20 17 17L17.5 13H11Q9 19 4 22L2 20Q8 15 8.6 7H2Z"/>',
    p: '<g color="#175889" transform="translate(12 12)">' + pin() + '</g>',
    s: '<g color="#07774b" transform="translate(12 12) scale(.8)">' + sprig() + '</g>'
};
export function suitIcon(suit) {
    const icon = document.createElement('span');
    icon.className = 'suit-icon';
    const label = 'Missing ' + (suit === 'p' ? 'dots' : suits[suit]);
    setAttr(icon, 'title', label, '缺' + suitsZh[suit]);
    icon.setAttribute('role', 'img');
    setAttr(icon, 'aria-label', label, '缺' + suitsZh[suit]);
    icon.innerHTML = '<svg aria-hidden="true" viewBox="0 0 24 24">' + emblems[suit] + '</svg>';
    return icon;
}

function bird() {
    return `<g fill="${green}">
        <path d="M11 50Q-3 32 20 17Q6 32 17 40Q10 26 37 13Q18 33 24 40Q22 26 51 20Q31 34 32 51Z"/>
        <path d="M10 42Q31 37 39 51Q45 52 40 42C35 29 55 24 55 37L62 41L51 42Q61 66 34 66Q16 64 10 42"/>
        <path d="M35 59L9 79L28 55L5 72L17 51Z"/></g>
        <path fill="${black}" stroke="${ivory}" stroke-width="2" d="M7 38Q34 43 39 59Q18 63 7 38Z"/>
        <path d="M15 45L32 56M22 46L34 54" stroke="${ivory}" stroke-width="1.5"/>
        <circle cx="49" cy="36" r="2" fill="${ivory}"/>
        <path stroke="${red}" stroke-width="3" fill="none" d="M44 30L42 24M47 29V22M50 30L53 24M37 65L31 76H39M45 65L43 76H51"/>
        <path fill="${red}" d="M41 53Q51 50 52 45Q53 58 41 61Z"/>`;
}

// Each row describes the colored pips from left to right.
const pips = {
    2: ['g', 'g'], 3: ['b..', '.r.', '..g'], 4: ['bg', 'gb'],
    5: ['bg', 'r', 'gb'], 6: ['gg', 'rr', 'rr'], 7: ['b..', '.b.', '..b', 'rr', 'rr'],
    8: ['bb', 'bb', 'bb', 'bb'], 9: ['ggg', 'rrr', 'bbb']
};
const bamboo = {
    2: ['g', 'g'], 3: ['g', 'gg'], 4: ['gg', 'gg'],
    5: ['gg', 'r', 'gg'], 6: ['ggg', 'ggg'], 7: ['r', 'ggg', 'ggg'],
    8: ['gggg', 'gggg'], 9: ['grg', 'grg', 'grg']
};

function marks(rank, suit, ink) {
    if (rank === 1) return suit === 'p' ? wheel(ink) : bird();
    const sticks = suit === 's';
    const rows = (sticks ? bamboo : pips)[rank];
    const scale = Math.min(sticks ? 1.42 : 1.5, 65 / rows.length / (sticks ? 25 : 21),
        (sticks ? 3.5 : 2.75) / Math.max(...rows.map(row => row.length)));
    return rows.map((row, i) => [...row].map((color, j) => {
        if (color === '.') return '';
        const seven = !sticks && rank === 7;
        const width = row.length === 4 ? 44 : 34;
        const x = row.length === 1 ? 32 : 32 + width * (j / (row.length - 1) - 0.5);
        const y = seven ? [23, 33, 43, 58, 74][i] : 46 + (rows.length === 2 ? 34 : 46) * (i / (rows.length - 1) - 0.5);
        const angle = sticks && rank === 8 ? [0, 20, -20, 0][j] * (i ? -1 : 1) : 0;
        const fill = ink || {g: green, b: black, r: red}[color];
        return `<g color="${fill}" transform="translate(${x} ${y}) rotate(${angle}) scale(${seven ? 0.77 : scale})">
            ${sticks ? sprig() : pin()}</g>`;
    }).join('')).join('');
}

const numerals = '一二三四五六七八九';
const fonts = 'KaiTi, STKaiti, Kaiti SC, Yu Mincho, Noto Serif CJK JP, serif';

function glyph(text, size, y, color) {
    return `<text text-anchor="middle" fill="${color}" font-family="${fonts}" font-size="${size}"
        font-weight="bold" x="32" y="${y}">${text}</text>`;
}

function face(code) {
    const suit = code[1], rank = Number(code[0]) || 5;
    const ink = code[0] === '0' ? red : null;
    let label = rank, color = ink || black, art;
    if (suit === 'z') {
        label = ['E', 'S', 'W', 'N', 'Wh', 'G', 'R'][rank - 1];
        color = [black, black, black, black, '#195c99', green, red][rank - 1];
        art = rank === 5 ?
            `<rect x="11" y="21" width="42" height="53" rx="3" stroke="${color}" stroke-width="5" fill="none"/>
             <rect x="16" y="26" width="32" height="43" rx="1" stroke="${color}" stroke-width="1.5" fill="none"/>` :
            glyph('東南西北白發中'[rank - 1], 58, 67, color);
    } else if (suit === 'm') {
        art = glyph(numerals[rank - 1], 36, 39, color) + glyph('萬', 42, 76, red);
    } else {
        art = marks(rank, suit, ink);
    }
    return `<symbol id="tile-${code}" viewBox="0 0 64 84">
        ${art}
        <text x="3" y="16" fill="${color}" font-family="Arial,sans-serif" font-size="17"
            font-weight="bold" stroke="${ivory}" stroke-width="2" paint-order="stroke">${label}</text>
        ${ink ? '<circle cx="56" cy="8" r="3.5" fill="' + red + '"/>' : ''}
    </symbol>`;
}

export async function installTiles() {
    const sprite = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
    sprite.setAttribute('width', 0);
    sprite.setAttribute('height', 0);
    sprite.setAttribute('aria-hidden', 'true');
    sprite.style.position = 'absolute';
    sprite.innerHTML = [...'mpsz'].map(suit =>
        [...(suit === 'z' ? '1234567' : '0123456789')].map(n => face(n + suit)).join('')
    ).join('');
    // Install once. External <use> references can refetch the full SVG
    // whenever the server sends a new table state.
    try {
        const response = await fetch('/riichi.svg');
        if (!response.ok) throw new Error(response.statusText);
        const art = new DOMParser().parseFromString(await response.text(), 'image/svg+xml');
        if (art.documentElement.localName !== 'svg') throw new Error('Invalid tile sprite');
        sprite.append(...art.querySelectorAll('symbol'));
    } catch (error) {
        console.warn('Using labeled tiles', error);
        selected = 'labeled';
        delete tileSets.classic;
        delete tileSets.black;
    }
    document.body.prepend(sprite);
}

function applySet(element, code, set) {
    element.dataset.set = set;
    const use = element.querySelector('use');
    const prefix = code[1] === 'f' ? 'flower' : set === 'labeled' ? 'tile' : set;
    if (use) use.setAttribute('href', `#${prefix}-${code}`);
}

export function selectedTileSet() {
    return selected;
}

export function selectTileSet(set) {
    if (!Object.hasOwn(tileSets, set)) return;
    selected = set;
    try { localStorage.setItem(preference, set); } catch { /* Keep the session choice. */ }
    // Keep the current buttons, focus and action indices intact during play.
    for (const element of document.querySelectorAll('.tile[data-code]'))
        applySet(element, element.dataset.code, set);
}

export function tile(code, sideways = false, playable = false, previewSet) {
    const element = document.createElement(playable ? 'button' : 'span');
    element.className = 'tile' + (sideways ? ' sideways' : '') + (code === '?' ? ' back' : '');
    setAttr(element, 'title', tileName(code), tileZh(code));
    setAttr(element, 'aria-label', (playable ? 'Discard ' : '') + tileName(code),
        (playable ? '打出' : '') + tileZh(code));
    if (!playable) element.setAttribute('role', 'img');
    const flower = /^[1-8]f$/.test(code);
    if (flower && !document.getElementById('flower-' + code)) {
        // Retain a text face if the bundled artwork failed to load.
        const color = code[0] <= 4 ? red : green;
        const symbol = tileZh(code);
        element.innerHTML = '<svg aria-hidden="true" viewBox="0 0 64 84"><g fill="' + color +
            '"><text x="8" y="19" font-size="16">' + ((code[0] - 1) % 4 + 1) +
            '</text><text x="32" y="61" font-size="42" text-anchor="middle">' + symbol + '</text></g></svg>';
    } else if (flower || /^[0-9][mps]$|^[1-7]z$/.test(code)) {
        element.innerHTML = '<svg aria-hidden="true"><use/></svg>';
    }
    if (!previewSet) element.dataset.code = code;
    applySet(element, code, previewSet || selected);
    return element;
}
