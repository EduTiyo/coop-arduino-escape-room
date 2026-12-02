import { EventEmitter } from 'node:events';
import { rules, buttonValue, safeValue } from './rules.js';

// Simula entradas e quadros para testar o aplicativo. Nao simula propagacao RF.
export class SimulatedGateway extends EventEmitter {
  constructor() {
    super(); this.connected = true; this.path = 'simulado'; this.id = 0; this.active = false;
    this.config = rules(1, 0); this.ids = { 1: 0, 2: 0 }; this.pending = {}; this.latest = {};
    this.tasks = new Set(); this.fault = null; this.resetInputs();
    this.timer = setInterval(() => this.tick(), 50);
    this.lastHeartbeat = 0;
  }
  resetInputs() {
    this.buttons = { progress: 0, color: 0, errors: 0, rounds: 0, input: false };
    this.safe = { progress: 0, position: 0, status: 0, errors: 0, lastError: 0 };
    this.holdSince = null; this.extreme = 0; this.anchor = 0; this.leftStart = false;
  }
  write(command) {
    if (command.startsWith('ARM ')) {
      const [, id, round, errors] = command.split(' ').map(Number);
      if (id === this.id && this.active && this.buttons.rounds === round && this.buttons.errors === errors && round < 5) {
        this.buttons.input = true;
        this.publish(1, buttonValue(this.buttons, this.config.buttonCount));
      }
      return;
    }
    if (command.startsWith('DROP ')) { this.fault = command.slice(5); this.emit('line', `FAULT armed=${this.fault}`); return; }
    const [type, id, difficulty, seed] = command.split(' ');
    for (const task of this.tasks) clearTimeout(task);
    this.tasks.clear(); this.pending = {}; this.latest = {};
    this.id = Number(id); this.active = type === 'START';
    this.config = rules(this.active ? Number(difficulty) : 1, Number(seed) || 0);
    this.resetInputs(); this.lastHeartbeat = 0;
    this.emit('line', `COMMAND ${type} game=${id}`);
  }
  later(callback) {
    const task = setTimeout(() => { this.tasks.delete(task); callback(); }, 120);
    this.tasks.add(task);
  }
  publish(node, value) {
    if (this.pending[node]) { this.latest[node] = value; return; }
    const id = this.ids[node] = (this.ids[node] + 1) & 255;
    const message = { node, value, id, game: this.id, applied: false };
    this.pending[node] = message;
    this.deliver(message);
  }
  deliver(message) {
    const { node, value, id, game } = message;
    if (game !== this.id) return;
    const log = (direction, type) => this.emit('line', `${direction} ${type} src=${direction === 'RX' ? node : 0} dst=${direction === 'RX' ? 0 : node} id=${id} value=${value} game=${game}`);
    const drop = type => {
      if (this.fault !== type) return false;
      this.fault = null; this.emit('line', `TEST: ${type} descartado`);
      this.later(() => this.deliver(message));
      return true;
    };
    log('RX', 'RTS'); if (drop('CTS')) return;
    log('TX', 'CTS'); log('RX', 'DATA'); if (drop('DATA')) return;
    if (message.applied) this.emit('line', 'DUPLICATE: confirmado sem aplicar novamente');
    else { message.applied = true; this.emit('line', `EVENT node=${node} game=${game} value=${value}`); }
    if (drop('ACK')) return;
    log('TX', 'ACK'); delete this.pending[node];
    const latest = this.latest[node]; delete this.latest[node];
    if (latest !== undefined && latest !== value) this.publish(node, latest);
  }
  press(color) {
    const buttons = this.buttons;
    if (!this.active || !buttons.input || buttons.rounds === 5) return;
    if (!Number.isInteger(color) || color < 1 || color > 5) throw new Error('Cor invalida.');
    buttons.color = color;
    const sequence = this.config.buttonSequences[buttons.rounds];
    if (color === sequence[buttons.progress]) {
      buttons.progress++;
      if (buttons.progress === sequence.length) { buttons.progress = 0; buttons.rounds++; buttons.input = false; }
    } else {
      buttons.progress = 0; buttons.input = false;
      buttons.errors = Math.min(255, buttons.errors + 1);
    }
    this.publish(1, buttonValue(buttons, this.config.buttonCount));
  }
  position(position) {
    if (!Number.isInteger(position) || position < 0 || position > 100) throw new Error('Posicao deve ser 0 a 100.');
    this.safe.position = position;
    this.publish(2, safeValue(this.safe));
  }
  updateSafe(now) {
    const s = this.safe, config = this.config;
    if (!this.active || s.status === 2) return;
    const hold = () => { if (this.holdSince === null) this.holdSince = now; return now - this.holdSince >= config.holdMs; };
    if (s.status === 0) {
      if (s.position > 10) { this.holdSince = null; return; }
      if (hold()) { s.status = 1; this.anchor = this.extreme = s.position; this.holdSince = null; this.leftStart = false; }
      return;
    }
    if (s.progress === 0 && !this.leftStart) {
      if (s.position <= 10) { this.anchor = this.extreme = s.position; this.holdSince = null; return; }
      this.leftStart = true;
    }
    const up = s.progress % 2 === 0, target = config.targets[s.progress];
    this.extreme = up ? Math.max(this.extreme, s.position) : Math.min(this.extreme, s.position);
    const reverse = up ? this.extreme - s.position : s.position - this.extreme;
    const overshot = up ? s.position > target + config.tolerance : s.position < target - config.tolerance;
    if (reverse >= 6 || overshot) {
      s.status = 0; s.progress = 0; s.errors = Math.min(255, s.errors + 1);
      s.lastError = reverse >= 6 ? 1 : 2; this.holdSince = null; return;
    }
    const travel = up ? s.position - this.anchor : this.anchor - s.position;
    if (travel < 5 || Math.abs(s.position - target) > config.tolerance) { this.holdSince = null; return; }
    if (hold()) {
      s.progress++; if (s.progress === config.safeCount) s.status = 2;
      this.anchor = this.extreme = s.position; this.holdSince = null;
    }
  }
  tick() {
    const previous = safeValue(this.safe), now = Date.now();
    this.updateSafe(now);
    if (previous !== safeValue(this.safe)) this.publish(2, safeValue(this.safe));
    if (now - this.lastHeartbeat >= 1000) {
      this.lastHeartbeat = now;
      this.publish(1, buttonValue(this.buttons, this.config.buttonCount));
      this.publish(2, safeValue(this.safe));
    }
  }
  close() { clearInterval(this.timer); for (const task of this.tasks) clearTimeout(task); this.tasks.clear(); }
}
