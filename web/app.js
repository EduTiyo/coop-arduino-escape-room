const $ = id => document.getElementById(id);
const names = ['', 'Amarelo', 'Vermelho', 'Verde', 'Azul', 'Preto'];
const colors = ['', '#edc84c', '#ed7974', '#75c995', '#6fa9ef', '#17202a'];
let current = null, streamOnline = false;

async function request(path, data) {
  $('error').hidden = true;
  try {
    const response = await fetch(path, data === undefined ? {} : { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(data) });
    const result = await response.json();
    if (!response.ok) throw new Error(result.error || 'Não foi possível concluir.');
    return result;
  } catch (error) { $('error').textContent = error.message; $('error').hidden = false; throw error; }
}
const act = callback => async event => { try { await callback(event); } catch { /* erro exibido no alerta */ } };
const time = ms => {
  const seconds = Math.max(0, Math.ceil(ms / 1000));
  return `${String(Math.floor(seconds / 60)).padStart(2, '0')}:${String(seconds % 60).padStart(2, '0')}`;
};
function render(state) {
  const changedGame = current?.id !== state.id;
  current = state;
  if (changedGame) { $('sim-position').value = 0; $('sim-position-value').textContent = '0'; }
  const active = ['preparing', 'playing'].includes(state.phase), config = state.config;
  document.body.className = state.phase;
  $('mode').textContent = state.simulated ? 'MODO SIMULADO' : 'USB · RÁDIO REAL';
  $('stream-status').textContent = streamOnline ? (state.connection.connected ? 'Gateway conectado' : 'Gateway desconectado') : 'Servidor desconectado';
  $('simulation').hidden = !state.simulated;
  document.querySelector('.serial-controls').hidden = state.simulated;
  $('game-id').textContent = `· PARTIDA ${state.id}`;
  $('phase').textContent = { idle: 'AGUARDANDO', preparing: 'SINCRONIZANDO OS NÓS', playing: 'PARTIDA EM ANDAMENTO', won: 'MISSÃO CONCLUÍDA', lost: 'TEMPO ESGOTADO' }[state.phase];
  $('headline').textContent = { idle: 'Dois desafios. Uma saída.', preparing: 'Preparando a fuga.', playing: 'Cada segundo conta.', won: 'Vocês escaparam.', lost: 'A missão terminou.' }[state.phase];
  $('instructions').textContent = { idle: 'Aguarde os dois nós ficarem online e inicie uma partida.', preparing: 'Enviando a configuração. O timer já está correndo.', playing: 'Concluam os dois desafios antes de o tempo acabar.', won: 'A sequência e o cofre foram concluídos dentro do prazo.', lost: 'Reinicie para tentar novamente com uma nova combinação.' }[state.phase];
  $('timer').textContent = time(state.phase === 'idle' ? Number($('seconds').value) * 1000 : state.remainingMs);
  document.querySelector('.clock').classList.toggle('urgent', active && state.remainingMs < 30000);
  $('difficulty').disabled = active; $('seconds').disabled = active;
  $('start').disabled = active || !streamOnline || !state.connection.connected || !state.nodes[1].online || !state.nodes[2].online;
  $('reset').disabled = !streamOnline || !state.connection.connected;
  if (state.connection.error) { $('error').hidden = false; $('error').textContent = state.connection.error; }
  for (const node of [1, 2]) {
    const n = state.nodes[node], badge = $(`node${node}-link`);
    badge.classList.toggle('online', n.online);
    badge.textContent = n.online ? (n.ready ? 'Online · sincronizado' : 'Online') : 'Offline';
  }
  const buttons = state.nodes[1], safe = state.nodes[2];
  $('sequence').innerHTML = config.buttons.map((color, i) => `<li class="color-chip ${i < (buttons.progress || 0) ? 'passed' : (i === (buttons.progress || 0) && active ? 'current' : '')}" style="--color:${colors[color]}" aria-label="${i + 1}: ${names[color]}${i < (buttons.progress || 0) ? ', concluído' : ''}">${names[color]}</li>`).join('');
  $('buttons-progress').textContent = `${buttons.progress || 0} / ${config.buttonCount} cores`;
  $('buttons-errors').textContent = `${buttons.errors || 0} erros`;
  $('buttons-bar').max = config.buttonCount; $('buttons-bar').value = buttons.progress || 0;
  $('buttons-result').textContent = buttons.done ? 'Sequência concluída. Aguardando a dupla.' : (active ? 'Siga a ordem. Uma cor errada reinicia a sequência.' : 'Aguardando partida.');
  $('buttons-result').classList.toggle('done', Boolean(buttons.done));
  $('position').textContent = safe.position ?? '—';
  $('position-meter').value = safe.position || 0;
  $('safe-help').textContent = `Comece entre 0 e 10. Mantenha cada alvo por ${config.holdMs} ms, com tolerância de ±${config.tolerance}.`;
  $('targets').innerHTML = config.targets.map((target, i) => `<li class="${i < (safe.progress || 0) ? 'passed' : (i === (safe.progress || 0) && active ? 'current' : '')}">${i % 2 ? 'Diminuir' : 'Aumentar'} até <strong>${target}</strong></li>`).join('');
  $('safe-progress').textContent = `${safe.progress || 0} / ${config.safeCount} alvos`;
  $('safe-errors').textContent = `${safe.errors || 0} erros`;
  $('safe-result').textContent = safe.done ? 'Cofre aberto. Aguardando a dupla.' : (active ? (safe.status === 1 ? 'Acerte o próximo alvo e mantenha a posição.' : 'Volte a 0–10 e mantenha para começar.') : 'Aguardando partida.');
  $('safe-result').classList.toggle('done', Boolean(safe.done));
  document.querySelectorAll('#sim-buttons button, #sim-position').forEach(control => { control.disabled = !active || !streamOnline; });
  document.querySelectorAll('.fault').forEach(button => { button.disabled = !state.connection.connected || !streamOnline; });
  const metrics = state.metrics;
  $('metrics').innerHTML = [['rts', 'RTS recebidos'], ['cts', 'CTS enviados'], ['data', 'DATA recebidos'], ['ack', 'ACK enviados'], ['retries', 'Pedidos repetidos'], ['duplicates', 'Duplicatas'], ['timeouts', 'Timeouts no gateway'], ['drops', 'Descartes de teste'], ['latencyMs', 'Última troca (ms)']].map(([key, label]) => `<div class="metric"><strong>${metrics?.[key] ?? '—'}</strong><span>${label}</span></div>`).join('');
  $('fault-state').textContent = metrics?.armed ? `Descarte armado: ${metrics.armed}` : '';
  if (metrics) $('metric-note').textContent = `Contadores desde que o servidor iniciou. ${state.simulated ? 'Quadros simulados; não representam qualidade de RF.' : 'Observações do gateway; ACK enviado não prova recebimento no nó.'} Latência mede RTS até envio de ACK.`;
  const log = $('logs'), bottom = log.scrollHeight - log.scrollTop - log.clientHeight < 40;
  log.textContent = state.logs.map(entry => `${new Date(entry.time).toLocaleTimeString('pt-BR')}  ${entry.text}`).join('\n');
  if (bottom) log.scrollTop = log.scrollHeight;
}
async function refreshPorts() {
  if (current?.simulated) return;
  const ports = await request('/api/ports'), selected = $('port').value;
  $('port').replaceChildren(new Option('Selecione a porta do gateway', ''));
  for (const port of ports) $('port').add(new Option(port.path, port.path));
  if (ports.some(port => port.path === selected)) $('port').value = selected;
}
$('refresh').onclick = act(refreshPorts);
$('connect').onclick = act(() => request('/api/connect', { path: $('port').value }));
$('start').onclick = act(() => request('/api/start', { difficulty: Number($('difficulty').value), seconds: Number($('seconds').value) }));
$('reset').onclick = act(() => request('/api/reset'));
$('difficulty').onchange = () => { $('seconds').value = { 1: 180, 2: 120, 3: 90 }[$('difficulty').value]; if (current) render(current); };
$('seconds').oninput = () => { if (current?.phase === 'idle') render(current); };
$('sim-buttons').innerHTML = names.slice(1).map((name, i) => `<button data-color="${i + 1}" style="--color:${colors[i + 1]}">${name}</button>`).join('');
$('sim-buttons').onclick = act(event => { const color = event.target.dataset.color; if (color) return request('/api/sim/button', { color: Number(color) }); });
let sliderTimer;
$('sim-position').oninput = () => {
  $('sim-position-value').textContent = $('sim-position').value;
  clearTimeout(sliderTimer);
  sliderTimer = setTimeout(() => request('/api/sim/position', { position: Number($('sim-position').value) }).catch(() => {}), 60);
};
document.querySelectorAll('.fault').forEach(button => { button.onclick = act(() => request('/api/fault', { type: button.dataset.type })); });
$('export').onclick = act(async () => {
  const response = await fetch('/api/evidence');
  const data = response.ok ? await response.json() : current;
  const url = URL.createObjectURL(new Blob([JSON.stringify(data, null, 2)], { type: 'application/json' }));
  const link = document.createElement('a'); link.href = url; link.download = `escape-room-partida-${current.id}.json`; link.click(); URL.revokeObjectURL(url);
});
const events = new EventSource('/api/events');
events.onopen = () => { streamOnline = true; if (current) render(current); };
events.onmessage = event => render(JSON.parse(event.data));
events.onerror = () => { streamOnline = false; if (current) render(current); };
request('/api/state').then(render).then(refreshPorts).catch(() => {});
