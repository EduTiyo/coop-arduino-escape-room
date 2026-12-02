import http from 'node:http';
import { readFileSync, writeFileSync, renameSync, mkdirSync, createReadStream, existsSync } from 'node:fs';
import { dirname, resolve, extname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { Game } from './game.js';
import { SerialGateway, listPorts } from './serial.js';
import { SimulatedGateway } from './simulator.js';
import { Diagnostics } from './diagnostics.js';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
export function persistentIds(directory = resolve(root, 'data')) {
  mkdirSync(directory, { recursive: true });
  const file = resolve(directory, 'game-id.json');
  let counter = existsSync(file) ? JSON.parse(readFileSync(file, 'utf8')) : 0;
  if (!Number.isSafeInteger(counter) || counter < 0 || counter > 0xFFFFFFFF) throw new Error('Contador de partidas invalido.');
  return () => {
    if (counter === 0xFFFFFFFF) throw new Error('Limite de IDs de partida atingido.');
    writeFileSync(file + '.tmp', JSON.stringify(++counter)); renameSync(file + '.tmp', file);
    return counter;
  };
}
export function createApp({ simulated = false, nextId = persistentIds(simulated ? resolve(root, 'data/simulation') : resolve(root, 'data')), transport = simulated ? new SimulatedGateway() : new SerialGateway() } = {}) {
  const game = new Game(nextId), streams = new Map(), logs = [], diagnostics = new Diagnostics();
  let lastError = null;
  function state() { return { ...game.view(), simulated, connection: { connected: transport.connected, path: transport.path, error: lastError }, metrics: diagnostics.view(), logs }; }
  function send(stream, data) {
    if (stream.destroyed || stream.writableEnded) { streams.delete(stream); return; }
    const client = streams.get(stream);
    if (!client) return;
    if (client.blocked) { client.latest = data; return; }
    // write(false) pede para esperar drain; nao significa que o cliente caiu.
    client.blocked = !stream.write(data);
    if (client.blocked) stream.once('drain', () => {
      client.blocked = false;
      const latest = client.latest; client.latest = null;
      if (latest) send(stream, latest);
    });
  }
  function broadcast() {
    const data = `data: ${JSON.stringify(state())}\n\n`;
    for (const stream of streams.keys()) send(stream, data);
  }
  function line(text) {
    diagnostics.observe(text);
    logs.push({ time: Date.now(), text }); if (logs.length > 200) logs.shift();
    const event = /^EVENT node=([12]) game=(\d+) value=(\d+)$/.exec(text);
    if (event) game.receive(Number(event[1]), Number(event[2]), Number(event[3]));
    if (/^SERIAL ERROR/.test(text)) lastError = text.slice(13);
    // O tick de 250 ms agrupa uma rajada USB em uma unica atualizacao de tela.
  }
  transport.on('line', line);
  transport.on('connection', connected => {
    if (connected) {
      lastError = null;
      try { transport.write(game.command()); } catch (error) { lastError = error.message; }
    }
    broadcast();
  });
  if (simulated) transport.write(game.command());
  const tick = setInterval(broadcast, 250);
  const json = (res, code, value) => { res.writeHead(code, { 'Content-Type': 'application/json; charset=utf-8', 'Cache-Control': 'no-store' }); res.end(JSON.stringify(value)); };
  async function body(req) {
    let content = '';
    for await (const chunk of req) { content += chunk; if (content.length > 4096) throw new Error('Requisicao muito grande.'); }
    return content ? JSON.parse(content) : {};
  }
  const server = http.createServer(async (req, res) => {
    const url = new URL(req.url, 'http://localhost');
    try {
      if (req.method === 'GET' && url.pathname === '/api/evidence') return json(res, 200, { generatedAt: new Date().toISOString(), ...state(), limitations: ['Simulacao nao mede interferencia RF.', 'ACK enviado nao comprova recebimento pelo no.', 'Pedidos repetidos nao provam colisao.', 'Latencia medida no gateway de RTS ate envio de ACK.', 'Log limitado as ultimas 200 linhas; contadores desde o inicio do servidor.'] });
      if (req.method === 'GET' && url.pathname === '/api/state') return json(res, 200, state());
      if (req.method === 'GET' && url.pathname === '/api/ports') return json(res, 200, simulated ? [] : await listPorts());
      if (req.method === 'GET' && url.pathname === '/api/events') {
        res.writeHead(200, { 'Content-Type': 'text/event-stream', 'Cache-Control': 'no-cache', Connection: 'keep-alive' });
        streams.set(res, { blocked: false, latest: null });
        res.on('error', () => streams.delete(res));
        send(res, `data: ${JSON.stringify(state())}\n\n`);
        req.on('close', () => streams.delete(res)); return;
      }
      if (req.method === 'POST') {
        const input = await body(req);
        if (url.pathname === '/api/connect') {
          if (simulated) throw new Error('Modo simulado nao usa porta serial.');
          const ports = await listPorts();
          if (!ports.some(port => port.path === input.path)) throw new Error('Selecione uma porta serial disponivel.');
          lastError = null; transport.connect(input.path);
        } else if (url.pathname === '/api/start') {
          if (!transport.connected || !game.online(1) || !game.online(2)) throw new Error('Aguarde gateway e os dois nos ficarem online.');
          const command = game.start(Number(input.difficulty), input.seconds === undefined ? undefined : Number(input.seconds));
          transport.write(command);
        } else if (url.pathname === '/api/buttons/ready') {
          transport.write(game.buttonReady(Number(input.gameId), Number(input.round), Number(input.errors)));
        } else if (url.pathname === '/api/reset') {
          if (!transport.connected) throw new Error('Conecte o gateway antes de reiniciar.');
          transport.write(game.reset());
        } else if (url.pathname === '/api/sim/button' && simulated) transport.press(Number(input.color));
        else if (url.pathname === '/api/sim/position' && simulated) transport.position(Number(input.position));
        else if (url.pathname === '/api/fault') {
          if (!['CTS', 'DATA', 'ACK'].includes(input.type)) throw new Error('Falha deve ser CTS, DATA ou ACK.');
          transport.write('DROP ' + input.type);
        } else return json(res, 404, { error: 'Rota nao encontrada.' });
        broadcast(); return json(res, 200, state());
      }
      if (req.method !== 'GET') return json(res, 405, { error: 'Metodo nao permitido.' });
      const files = { '/': 'index.html', '/app.js': 'app.js', '/style.css': 'style.css', '/sequence-player.js': 'sequence-player.js' };
      const name = files[url.pathname];
      if (!name || !existsSync(resolve(root, 'web', name))) return json(res, 404, { error: 'Arquivo nao encontrado.' });
      const mime = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css' };
      res.writeHead(200, { 'Content-Type': `${mime[extname(name)]}; charset=utf-8`, 'Cache-Control': 'no-cache' });
      createReadStream(resolve(root, 'web', name)).pipe(res);
    } catch (error) { if (!res.headersSent) json(res, 400, { error: error.message }); else res.end(); }
  });
  function close() {
    clearInterval(tick); transport.close(); for (const stream of streams.keys()) stream.end(); streams.clear();
  }
  server.on('close', close);
  return { server, game, transport, state, close };
}
if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) {
  const simulated = process.argv.includes('--simulate');
  const { server, transport, close } = createApp({ simulated });
  const port = Number(process.env.PORT || 3000);
  const host = process.env.HOST || '0.0.0.0';
  server.listen(port, host, () => console.log(`Escape room: http://${host}:${port} (${simulated ? 'simulado' : 'USB real'})`));
  if (!simulated && process.env.SERIAL_PORT) transport.connect(process.env.SERIAL_PORT);
  const stop = () => { close(); server.close(() => process.exit(0)); };
  process.on('SIGINT', stop); process.on('SIGTERM', stop);
}
