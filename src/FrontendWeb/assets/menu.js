import { original, setAttr, setText } from './i18n.js';
import { tile, tileName, tileZh } from './tiles.js';

const $ = selector => document.querySelector(selector);
const summaries = {
    gauntlet: 'Play all four rulesets in random order. Each wind has four dealer turns, plus Riichi repeats. Seats change between winds and global points carry over.',
    twohand: 'Two or three players, based on 1998 + MIL 2025. Make two hands from one pool. Only the winner scores, with double points for the second win.',
    mcr98: 'Original Chinese competition rules. Strict Seven Pairs combinations and separate points for a mixed pair of kongs.',
    mil: 'The 1998 rules with MIL trial clarifications. Mixed kongs score 5 points.',
    mcr: 'Modern competition rules. Mixed kongs score 6 and two concealed kongs score 8. Flowers do not count toward the minimum.',
    zungjung: 'Add pattern points directly. A winner collects three times the hand value. On Ron, the responsible player covers the excess above the shared payment.',
    sichuan2v2: 'Random partners sit opposite and share a score. Both partners winning ends the deal. A deal-in after a kong refunds its payers.',
    sichuan: '108 suited tiles. Exchange three, declare a missing suit and play until three players win or the wall runs out.',
    soul: 'Four-player ranked rules. Red fives, triple Ron and double yakuman variants.',
    tenhou: 'Four-player ranked rules. Red fives, a draw on triple Ron and a larger placement bonus.',
    wrc: 'Championship rules. No red fives or abortive draws. Only the nearest Ron wins.',
    house: 'The server’s standard rules, including its wall and dealer settings.'
};

function button(text) {
    const item = document.createElement('button');
    item.type = 'button';
    setText(item, text);
    return item;
}

function tilePicker(values, changed) {
    const grid = document.createElement('div');
    grid.id = 'picker';
    for (const suit of 'mpsz') {
        for (let rank = 1; rank <= (suit === 'z' ? 7 : 9); rank++) {
            const code = rank + suit;
            const option = button('');
            const face = tile(code);
            option.append(face);
            setAttr(option, 'aria-label', tileName(code), tileZh(code));
            option.setAttribute('aria-pressed', values.nuki.includes(code));
            option.onclick = () => {
                const remove = values.nuki.includes(code);
                if (remove) values.nuki = values.nuki.filter(item => item !== code);
                else values.nuki.push(code);
                option.setAttribute('aria-pressed', !remove);
                changed();
            };
            grid.append(option);
        }
    }
    return grid;
}

function control(field, values, changed) {
    const {key, label, choices, min, max, step} = field;
    const row = document.createElement(key === 'nuki' ? 'div' : 'label');
    setText(row, label);
    if (key === 'nuki') {
        row.append(tilePicker(values, changed));
        return row;
    }
    const input = document.createElement(choices ? 'select' : 'input');
    input.name = key;
    const flag = typeof values[key] === 'boolean';
    const units = key === 'halfHan' ? 2 : 1;
    if (choices) {
        choices.forEach((name, index) => {
            const option = new Option('', index);
            setText(option, name);
            input.add(option);
        });
        input.value = values[key];
    } else if (flag) {
        input.type = 'checkbox';
        input.checked = values[key];
    } else {
        Object.assign(input, {type: 'number', required: true, min: min / units,
            max: max / units, step: step / units, value: values[key] / units});
    }
    input.oninput = () => {
        values[key] = flag ? input.checked : Number(input.value) * units;
        changed();
    };
    row.append(input);
    return row;
}

function revealInvalidField(event) {
    const section = event.target.closest('details');
    if (section) section.open = true;
}

export function showMenu(menu, send) {
    const form = $('#setup');
    const editor = $('#rules');
    const humans = $('#humans');
    humans.value = menu.humans;
    $('#botAfter').value = '0';
    function policy() {
        $('#disconnectPolicy').hidden = Number(humans.value) < 2;
    }
    humans.onchange = policy;
    const resume = $('#resume div');
    resume.replaceChildren();
    $('#resume').hidden = !menu.resume?.length;
    for (const seat of menu.resume || []) {
        const item = button('');
        const code = seat.room;
        const n = seat.player + 1;
        setText(item, (code || 'Default table') + ' · Player ' + n + (seat.online ? ' · Online' : ''),
            (code || '默认牌桌') + ' · 玩家 ' + n + (seat.online ? ' · 在线' : ''));
        item.onclick = () => send({type: 'join', version: 1, room: seat.room, resume: seat.player, token: ''});
        resume.append(item);
    }
    $('#menuError').textContent = '';
    $('#sample').replaceChildren(...['1s','5m','6z'].map(code => tile(code)));
    let preset, values;
    function playerCounts(seats) {
        if (humans.options.length === seats) return;
        const selected = Math.min(seats, Number(humans.value));
        humans.replaceChildren();
        for (let i = 1; i <= seats; ++i) {
            const option = new Option('', i);
            const bots = seats - i;
            const label = (i === 1 ? 'You' : i + ' players') +
                (bots ? ' + ' + bots + (bots === 1 ? ' bot' : ' bots') : '');
            const cn = (i === 1 ? '你' : i + ' 位玩家') + (bots ? '和 ' + bots + ' 位电脑玩家' : '');
            setText(option, label, cn);
            humans.add(option);
        }
        humans.value = selected;
    }
    function changed() {
        playerCounts(values.seats === undefined ? 4 : values.seats === 2 ? 2 : 3);
        policy();
        const count = Object.keys(values).filter(key =>
            JSON.stringify(values[key]) !== JSON.stringify(preset.values[key])).length;
        $('#resetRules').disabled = count === 0;
        setText($('#resetRules'), count ? 'Reset changes (' + count + ')' : 'Preset defaults',
            count ? '重置更改（' + count + '）' : '预设默认值');
    }
    function select(next) {
        preset = next;
        values = structuredClone(next.values);
        setText($('#description'), summaries[next.id]);
        for (const item of $('#presets').querySelectorAll('button'))
            item.setAttribute('aria-pressed', item.dataset.preset === next.id);
        for (const input of document.querySelectorAll('#quick [name=length], #quick [name=seats]'))
            input.parentElement.remove();
        const active = original(editor.querySelector('details[open] summary'));
        editor.replaceChildren();
        const groups = new Map();
        for (const field of next.fields ?? menu.fields) {
            const row = control(field, values, changed);
            if (field.key === 'length' || field.key === 'seats') {
                $('#quick').prepend(row);
                continue;
            }
            if (!groups.has(field.group)) {
                const section = document.createElement('details');
                const title = document.createElement('summary');
                setText(title, field.group);
                section.open = next.id === 'gauntlet' || active === field.group;
                section.ontoggle = () => {
                    if (section.open && next.id !== 'gauntlet') section.scrollIntoView({block: 'start'});
                };
                section.append(title);
                groups.set(field.group, section);
                editor.append(section);
            }
            groups.get(field.group).append(row);
        }
        changed();
    }
    const sections = new Map();
    for (const option of menu.presets) {
        if (!sections.has(option.group)) {
            const section = document.createElement('section');
            const heading = document.createElement('h2');
            setText(heading, option.group, option.group === 'Riichi' ? '日本立直麻将' : undefined);
            section.append(heading);
            sections.set(option.group, section);
        }
        const item = button(option.name);
        item.dataset.preset = option.id;
        item.onclick = () => select(option);
        sections.get(option.group).append(item);
    }
    $('#presets').replaceChildren(...sections.values());
    select(menu.presets.find(p => p.id === 'house'));
    $('#resetRules').onclick = () => select(preset);
    form.addEventListener('invalid', revealInvalidField, true);
    form.onsubmit = event => {
        event.preventDefault();
        send({type: 'create', version: 1, humans: Number(humans.value),
              botAfter: humans.value === '1' ? 0 : Number($('#botAfter').value),
              preset: preset.id, rules: values});
    };
    const join = (room, token = '') => {
        $('#joinDialog').close();
        send({type: 'join', version: 1, room, token});
    };
    $('#joinTable').onclick = () => {
        $('#room').value = '';
        $('#recover').open = false;
        $('#secret').value = '';
        $('#joinDialog').showModal();
    };
    $('#joinForm').onsubmit = event => {
        event.preventDefault();
        join($('#room').value.trim());
    };
    $('#recoverForm').onsubmit = event => {
        event.preventDefault();
        const [code, token] = $('#secret').value.toLowerCase().split('.');
        $('#secret').value = '';
        join(code === 'default' ? '' : code, token);
    };
    $('#defaultTable').onclick = () => join('');
    $('#cancelJoin').onclick = () => $('#joinDialog').close();
}
