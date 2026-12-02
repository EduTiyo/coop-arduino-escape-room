import { SequencePlayer } from './sequence-player.js';
const $ = id => document.getElementById(id);
const names = ['', 'Amarelo', 'Vermelho', 'Verde', 'Azul', 'Preto'];
const colors = ['', '#edc84c', '#ed7974', '#75c995', '#6fa9ef', '#bfc6bc'];
const lampOrder = [2, 3, 4, 1, 5];
const rgb = { 1: '238, 201, 64', 2: '244, 88, 77', 3: '93, 210, 124', 4: '74, 162, 255', 5: '224, 235, 218' };
let current = null, streamOnline = false, presentationKey = null, presentationPhase = 'idle';
let audio = null, alertTimer = null;

async function request(path, data) {
  $('error').hidden = true;
  try {
    const response = await fetch(path, data === undefined ? {} : { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(data) });
    const result = await response.json();
    if (!response.ok) throw new Error(result.error || 'Não foi possível concluir a ação.');
    return result;
  } catch (error) { $('error').textContent = error.message; $('error').hidden = false; throw error; }
}
const act = callback => async event => { try { await callback(event); } catch { /* alerta exibido por request */ } };
const time = ms => {
  const seconds = Math.max(0, Math.ceil(ms / 1000));
  return `${String(Math.floor(seconds / 60)).padStart(2, '0')}:${String(seconds % 60).padStart(2, '0')}`;
};
function unlockSound() {
  if (!$('sound').checked) return;
  try { audio ||= new (window.AudioContext || window.webkitAudioContext)(); audio.resume().catch(() => {}); } catch { /* jogo continua com alerta visual */ }
}
function tone(frequency, duration = .16) {
  if (!$('sound').checked || !audio || audio.state !== 'running') return;
  const oscillator = audio.createOscillator(), gain = audio.createGain(), now = audio.currentTime;
  oscillator.type = 'sine'; oscillator.frequency.value = frequency;
  gain.gain.setValueAtTime(.0001, now); gain.gain.exponentialRampToValueAtTime(.08, now + .015);
  gain.gain.exponentialRampToValueAtTime(.0001, now + duration);
  oscillator.connect(gain); gain.connect(audio.destination); oscillator.start(now); oscillator.stop(now + duration + .02);
}
$('lamp-grid').innerHTML = lampOrder.map(color => `<div class="lamp-assembly ${color === 5 ? 'black' : ''}" data-color="${color}" style="--rgb:${rgb[color]}" role="img" aria-label="${names[color]} apagado"><div class="lamp-bezel"><div class="lamp-lens"></div></div><span class="lamp-label">${names[color]}</span></div>`).join('');
const lamps = [...document.querySelectorAll('.lamp-assembly')];
function setFlash(color, index = 0) {
  lamps.forEach(lamp => {
    const flashing = Number(lamp.dataset.color) === color;
    lamp.classList.toggle('flash', flashing);
    const lit = lamp.classList.contains('lit');
    lamp.setAttribute('aria-label', `${names[Number(lamp.dataset.color)]} ${flashing ? 'piscando' : (lit ? 'aceso' : 'apagado')}`);
  });
  if (color) { tone([0, 329.63, 261.63, 392, 523.25, 196][color], .18); $('entry-progress').textContent = `LUZ ${index + 1} / ${current?.nodes[1].total || 0}`; }
}
function updateCue() {
  if (!current) return;
  const node = current.nodes[1], active = ['preparing', 'playing'].includes(current.phase);
  $('round-label').textContent = `CIRCUITO ${Math.min(5, (node.rounds || 0) + 1)} / 5`;
  if (node.done) {
    $('sequence-phase').textContent = 'ESTABILIZADO'; $('entry-progress').textContent = 'Os cinco circuitos estão acesos.';
    $('light-instruction').textContent = 'Painel concluído. Aguarde a abertura do cofre.';
  } else if (!streamOnline || !current.connection.connected || !node.online) {
    $('sequence-phase').textContent = 'SEM CONEXÃO'; $('entry-progress').textContent = 'Aguardando a estação dos botões.';
    $('light-instruction').textContent = 'Verifique os indicadores de conexão.';
  } else if (!active || current.phase === 'preparing') {
    $('sequence-phase').textContent = active ? 'SINCRONIZANDO' : 'ENCERRADO';
    $('entry-progress').textContent = active ? 'Preparando as duas estações.' : 'Prepare uma nova missão.';
    $('light-instruction').textContent = 'Cada sequência completa estabiliza um circuito.';
  } else if (node.inputEnabled) {
    $('sequence-phase').textContent = 'SUA VEZ'; $('entry-progress').textContent = `${node.progress || 0} / ${node.total} ENTRADAS`;
    $('light-instruction').textContent = 'Repita a sequência nos botões. Solte entre os cliques.';
  } else {
    $('sequence-phase').textContent = presentationPhase === 'showing' ? 'OBSERVE' : 'ATIVANDO PAINEL';
    if (presentationPhase !== 'showing') $('entry-progress').textContent = 'Aguarde a indicação “Sua vez”.';
    $('light-instruction').textContent = 'Memorize a ordem das piscadas. Ainda não pressione.';
  }
  $('replay').hidden = !node.waiting || presentationPhase === 'showing' || !active || !node.online;
}
const player = new SequencePlayer({ flash: setFlash, phase: phase => { presentationPhase = phase; updateCue(); } });
function cancelPresentation() { presentationKey = null; player.cancel(); }
async function present(state, key, hadError) {
  const round = state.nodes[1].rounds, errors = state.nodes[1].errors;
  const completed = await player.play(state.config.buttonSequences[round], { ...state.config, leadMs: hadError ? 1900 : 900 });
  if (!completed || presentationKey !== key || !streamOnline) return;
  try {
    await request('/api/buttons/ready', { gameId: state.id, round, errors });
  } catch { if (presentationKey === key) { presentationPhase = 'retry'; updateCue(); } }
}
function warn(panel, text) {
  const element = $(panel); element.classList.remove('failed'); void element.offsetWidth; element.classList.add('failed');
  $('round-alert').textContent = text; $('round-alert').hidden = false;
  clearTimeout(alertTimer); alertTimer = setTimeout(() => { $('round-alert').hidden = true; element.classList.remove('failed'); }, 2200);
  tone(130, .4);
}
function link(id, label, online) {
  const element = $(id); element.classList.toggle('online', online); element.classList.toggle('offline', !online);
  element.textContent = `${label} ${!streamOnline ? 'sem atualização' : (online ? 'online' : 'offline')}`;
}
function render(state) {
  const previous = current, changedGame = previous?.id !== state.id;
  current = state;
  if (changedGame) { cancelPresentation(); $('sim-position').value = 0; $('sim-position-value').textContent = '0'; $('round-alert').hidden = true; }
  if (state.config.buttonRounds !== 5) { $('error').hidden = false; $('error').textContent = 'Reinicie o backend atualizado para carregar o novo modo de jogo.'; return; }
  const active = ['preparing', 'playing'].includes(state.phase), buttons = state.nodes[1], safe = state.nodes[2], config = state.config;
  const inMenu = state.phase === 'idle';
  $('menu').hidden = !inMenu; $('game').hidden = inMenu;
  document.body.dataset.screen = inMenu ? 'menu' : 'game';
  $('mode').textContent = state.simulated ? 'BANCADA VIRTUAL' : 'ARDUINO / RF24';
  link('gateway-status', 'Gateway', streamOnline && state.connection.connected);
  link('node1-status', 'Botões', streamOnline && state.connection.connected && buttons.online);
  link('node2-status', 'Cofre', streamOnline && state.connection.connected && safe.online);
  $('connection-panel').hidden = state.simulated;
  $('start').disabled = !streamOnline || !state.connection.connected || !buttons.online || !safe.online;
  $('start-help').textContent = $('start').disabled ? 'Aguardando gateway e estações online.' : 'Pronto para iniciar.';
  if (state.connection.error) { $('error').textContent = state.connection.error; $('error').hidden = false; }
  $('mission-id').textContent = `MISSÃO ${state.id} / ${config.name.toUpperCase()}`;
  $('mission-title').textContent = state.phase === 'preparing' ? 'Conectando as estações.' : 'O tempo corre. Trabalhem juntos.';
  $('timer').textContent = time(state.remainingMs);
  document.querySelector('.bomb-column').classList.toggle('urgent', active && state.remainingMs < 30000);
  $('phase').textContent = { idle: 'EM ESPERA', preparing: 'SINCRONIZANDO', playing: 'CONTAGEM ATIVA', won: 'DESATIVADO', lost: 'TEMPO ESGOTADO' }[state.phase];
  const buttonError = !changedGame && (buttons.errors || 0) > (previous?.nodes[1].errors || 0);
  if (buttonError) { warn('light-console', 'Cor incorreta. Repita apenas a sequência atual. Os circuitos concluídos continuam acesos.'); }
  if (!changedGame && (safe.errors || 0) > (previous?.nodes[2].errors || 0)) warn('safe-console', 'Movimento incorreto. Volte a 0–10 para rearmar o cofre.');
  lamps.forEach((lamp, i) => lamp.classList.toggle('lit', i < (buttons.rounds || 0)));
  $('entry-steps').replaceChildren(...Array.from({ length: buttons.total || 0 }, (_, i) => {
    const step = document.createElement('span'); step.classList.toggle('complete', i < (buttons.progress || 0)); return step;
  }));
  $('entry-steps').setAttribute('aria-label', `${buttons.progress || 0} de ${buttons.total || 0} cores corretas na sequência atual`);
  $('round-progress').textContent = `${buttons.rounds || 0} de 5 circuitos estabilizados`;
  $('buttons-errors').textContent = `${buttons.errors || 0} erros`;
  $('position').textContent = safe.position ?? '—';
  $('safe-wheel').style.transform = `rotate(${(safe.position || 0) * 3 - 150}deg)`;
  $('safe-model').classList.toggle('open', Boolean(safe.done));
  const target = config.targets[safe.progress || 0];
  $('safe-target').textContent = safe.done ? 'COFRE ABERTO' : (safe.status === 1 ? `ALVO ${target}` : 'INICIAR EM 0–10');
  $('safe-instruction').textContent = safe.done ? 'Travas liberadas. Aguarde o painel de circuitos.' : (safe.status === 1 ? `${(safe.progress || 0) % 2 ? 'Diminua' : 'Aumente'} a posição até ${target}.` : 'Comece entre 0 e 10 e mantenha a posição.');
  $('safe-help').textContent = safe.done ? 'A combinação foi concluída.' : `Mantenha por ${config.holdMs} ms. Tolerância de ±${config.tolerance} pontos.`;
  if ($('safe-stages').children.length !== config.safeCount) $('safe-stages').innerHTML = '<span></span>'.repeat(config.safeCount);
  [...$('safe-stages').children].forEach((stage, i) => stage.classList.toggle('complete', i < (safe.progress || 0)));
  $('safe-progress').textContent = `${safe.progress || 0} de ${config.safeCount} travas liberadas`;
  $('safe-errors').textContent = `${safe.errors || 0} erros`;
  const canPresent = state.phase === 'playing' && streamOnline && state.connection.connected && buttons.online && buttons.waiting;
  if (canPresent) {
    const key = `${state.id}/${buttons.rounds}/${buttons.errors}`;
    if (key !== presentationKey) { player.cancel(); presentationKey = key; void present(state, key, buttonError); }
  } else if (presentationKey !== null && (!active || !streamOnline || !state.connection.connected || !buttons.online || buttons.done)) cancelPresentation();
  if (buttons.inputEnabled && presentationPhase !== 'input') { player.cancel(); presentationPhase = 'input'; }
  updateCue();
  $('simulation').hidden = !state.simulated;
  document.querySelectorAll('#sim-buttons button').forEach(button => { button.disabled = !active || !buttons.inputEnabled || !streamOnline; });
  $('sim-position').disabled = !active || !streamOnline;
  document.querySelectorAll('.fault').forEach(button => { button.disabled = !streamOnline || !state.connection.connected; });
  $('reset').disabled = !state.connection.connected;
  $('result-menu').disabled = !state.connection.connected;
  const ended = ['won', 'lost'].includes(state.phase);
  $('result').hidden = !ended; $('result').classList.toggle('lost', state.phase === 'lost');
  if (ended) {
    cancelPresentation();
    $('result-code').textContent = state.phase === 'won' ? 'MISSÃO CONCLUÍDA' : 'CONTAGEM ENCERRADA';
    $('result-title').textContent = state.phase === 'won' ? 'Vocês escaparam.' : 'O tempo acabou.';
    $('result-copy').textContent = state.phase === 'won' ? `Cinco circuitos estabilizados e cofre aberto. Restaram ${time(state.remainingMs)}.` : 'A saída depende dos dois. Preparem uma nova missão e tentem novamente.';
  }
  if ($('diagnostics').open) renderDiagnostics(state);
}
function renderDiagnostics(state) {
  const metrics = state.metrics;
  $('metrics').innerHTML = [['rts', 'RTS recebidos'], ['cts', 'CTS enviados'], ['data', 'DATA recebidos'], ['ack', 'ACK enviados'], ['retries', 'Repetições'], ['duplicates', 'Duplicatas'], ['timeouts', 'Timeouts'], ['drops', 'Descartes']].map(([key, label]) => `<div class="metric"><strong>${metrics?.[key] ?? '—'}</strong><span>${label}</span></div>`).join('');
  $('fault-state').textContent = metrics?.armed ? `Descarte armado: ${metrics.armed}` : '';
  $('metric-note').textContent = state.simulated ? 'Quadros simulados. Não representam qualidade de RF.' : 'Contadores observados no gateway. ACK enviado não comprova recebimento no nó.';
  const logs = $('logs'), bottom = logs.scrollHeight - logs.scrollTop - logs.clientHeight < 40;
  logs.textContent = state.logs.map(entry => `${new Date(entry.time).toLocaleTimeString('pt-BR')}  ${entry.text}`).join('\n');
  if (bottom) logs.scrollTop = logs.scrollHeight;
}
async function refreshPorts() {
  if (current?.simulated) return;
  const ports = await request('/api/ports'), selected = $('port').value || current?.connection.path;
  $('port').replaceChildren(new Option('Selecione o gateway', ''));
  for (const port of ports) $('port').add(new Option(port.path, port.path));
  if (selected && !ports.some(port => port.path === selected)) $('port').add(new Option(selected, selected));
  if (selected) $('port').value = selected;
}
$('refresh').onclick = act(refreshPorts);
$('connect').onclick = act(() => request('/api/connect', { path: $('port').value }));
$('start').onclick = act(async () => { unlockSound(); cancelPresentation(); await request('/api/start', { difficulty: Number(document.querySelector('input[name=difficulty]:checked').value), seconds: Number($('seconds').value) }); });
$('reset').onclick = $('result-menu').onclick = act(async () => { cancelPresentation(); await request('/api/reset', {}); });
$('replay').onclick = () => { unlockSound(); cancelPresentation(); if (current) render(current); };
function updateMenuTime() { $('menu-time').textContent = time(Number($('seconds').value) * 1000); }
$('seconds').oninput = updateMenuTime;
for (const [id, delta] of [['time-less', -30], ['time-more', 30]]) $(id).onclick = () => {
  $('seconds').value = Math.min(1800, Math.max(5, Number($('seconds').value) + delta)); updateMenuTime();
};
document.querySelectorAll('input[name=difficulty]').forEach(input => { input.onchange = () => { $('seconds').value = { 1: 300, 2: 240, 3: 180 }[input.value]; updateMenuTime(); }; });
document.querySelectorAll('[data-seconds]').forEach(button => { button.onclick = () => { $('seconds').value = button.dataset.seconds; }; });
$('sound').onchange = unlockSound;
$('diagnostics').ontoggle = () => { if ($('diagnostics').open && current) renderDiagnostics(current); };
$('sim-buttons').innerHTML = names.slice(1).map((name, i) => `<button data-color="${i + 1}" style="--color:${colors[i + 1]}">${name}</button>`).join('');
$('sim-buttons').onclick = act(event => { const color = event.target.dataset.color; if (color) return request('/api/sim/button', { color: Number(color) }); });
let sliderTimer;
$('sim-position').oninput = () => {
  $('sim-position-value').textContent = $('sim-position').value; clearTimeout(sliderTimer);
  sliderTimer = setTimeout(() => request('/api/sim/position', { position: Number($('sim-position').value) }).catch(() => {}), 60);
};
document.querySelectorAll('.fault').forEach(button => { button.onclick = act(() => request('/api/fault', { type: button.dataset.type })); });
$('export').onclick = act(async () => {
  const data = await request('/api/evidence');
  const url = URL.createObjectURL(new Blob([JSON.stringify(data, null, 2)], { type: 'application/json' }));
  const link = document.createElement('a'); link.href = url; link.download = `escape-room-partida-${current.id}.json`; link.click(); URL.revokeObjectURL(url);
});
const events = new EventSource('/api/events');
events.onopen = () => { streamOnline = true; if (current) render(current); };
events.onmessage = event => render(JSON.parse(event.data));
events.onerror = () => { streamOnline = false; cancelPresentation(); if (current) render(current); };
request('/api/state').then(render).then(refreshPorts).catch(() => {});
