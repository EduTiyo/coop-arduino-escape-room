import { randomInt } from 'node:crypto';
import { rules, decodeSnapshot } from './rules.js';

export class Game {
  constructor(nextId, clock = Date.now) {
    this.nextId = nextId;
    this.clock = clock;
    this.seen = { 1: null, 2: null };
    this.reset();
  }
  reset() {
    this.id = this.nextId();
    this.phase = 'idle';
    this.difficulty = 1;
    this.seed = 0;
    this.config = rules(1, 0);
    this.nodes = {};
    this.startedAt = this.deadline = this.endedAt = null;
    return `STOP ${this.id}`;
  }
  start(difficulty, seconds, seed = randomInt(65536)) {
    if (['preparing', 'playing'].includes(this.phase)) throw new Error('Reinicie a partida antes de iniciar outra.');
    const config = rules(difficulty, seed);
    seconds ??= config.seconds;
    if (!Number.isInteger(seconds) || seconds < 5 || seconds > 1800) throw new Error('Tempo deve ser inteiro entre 5 e 1800 segundos.');
    this.id = this.nextId();
    this.difficulty = difficulty;
    this.seed = seed;
    this.config = config;
    this.phase = 'preparing';
    this.nodes = {};
    this.startedAt = this.clock();
    this.deadline = this.startedAt + seconds * 1000;
    this.endedAt = null;
    return `START ${this.id} ${difficulty} ${seed}`;
  }
  command() { return this.phase === 'idle' ? `STOP ${this.id}` : `START ${this.id} ${this.difficulty} ${this.seed}`; }
  online(node) { return this.seen[node] !== null && this.clock() - this.seen[node] < 10000; }
  observe(node) { if (node === 1 || node === 2) this.seen[node] = this.clock(); }
  receive(node, id, value) {
    this.observe(node);
    this.tick();
    if (id !== this.id || !['preparing', 'playing'].includes(this.phase)) return false;
    const state = decodeSnapshot(node, value, this.config);
    if (!state) return false;
    this.nodes[node] = state;
    if (this.nodes[1] && this.nodes[2]) this.phase = 'playing';
    if (this.nodes[1]?.done && this.nodes[2]?.done) {
      this.phase = 'won';
      this.endedAt = this.clock();
    }
    return true;
  }
  buttonReady(id, round, errors) {
    this.tick();
    const node = this.nodes[1];
    if (id !== this.id || !['preparing', 'playing'].includes(this.phase) || !node?.waiting ||
        node.rounds !== round || node.errors !== errors) throw new Error('Esta apresentacao nao pertence a rodada atual.');
    return `ARM ${this.id} ${round} ${errors}`;
  }
  tick() {
    if (['preparing', 'playing'].includes(this.phase) && this.clock() >= this.deadline) {
      this.phase = 'lost';
      this.endedAt = this.deadline;
    }
  }
  view() {
    this.tick();
    return {
      id: this.id, phase: this.phase, difficulty: this.difficulty, config: this.config,
      startedAt: this.startedAt, deadline: this.deadline,
      remainingMs: this.deadline === null ? 0 : Math.max(0, this.deadline - (this.endedAt ?? this.clock())),
      nodes: Object.fromEntries([1, 2].map(node => [node, { online: this.online(node), lastSeen: this.seen[node], ready: Boolean(this.nodes[node]), ...this.nodes[node] }])),
    };
  }
}
