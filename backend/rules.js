export const COLORS = ['Amarelo', 'Vermelho', 'Verde', 'Azul', 'Preto'];
export const PROFILES = {
  1: { name: 'Fácil', buttonCount: 5, safeCount: 3, tolerance: 5, holdMs: 500, seconds: 300, flashMs: 600, gapMs: 250 },
  2: { name: 'Médio', buttonCount: 8, safeCount: 5, tolerance: 3, holdMs: 400, seconds: 240, flashMs: 450, gapMs: 220 },
  3: { name: 'Difícil', buttonCount: 12, safeCount: 7, tolerance: 2, holdMs: 300, seconds: 180, flashMs: 300, gapMs: 180 },
};
export function rules(difficulty, seed) {
  const profile = PROFILES[difficulty];
  if (!profile) throw new Error('Dificuldade deve ser 1, 2 ou 3.');
  let state = seed & 65535;
  const next = () => (state = (state * 25173 + 13849) & 65535);
  const buttonSequences = Array.from({ length: 5 }, (_, round) => {
    state = (seed ^ ((round + 1) * 0x9E37)) & 65535;
    const sequence = [1, 2, 3, 4, 5];
    for (let i = 4; i > 0; i--) {
      const j = next() % (i + 1); [sequence[i], sequence[j]] = [sequence[j], sequence[i]];
    }
    for (let i = 5; i < profile.buttonCount + round; i++) sequence.push(next() % 5 + 1);
    return sequence;
  });
  state = (seed ^ 0x5A5A) & 65535;
  const targets = Array.from({ length: profile.safeCount }, (_, i) => (i % 2 ? 15 : 70) + next() % 16);
  return { ...profile, buttonRounds: 5, buttons: buttonSequences[0], buttonSequences, targets };
}
export function decodeSnapshot(node, value, config) {
  if (!Number.isInteger(value) || value < 0 || value > 0xFFFFFFFF) return null;
  if (node === 1 && (value & 0x60000000) === 0x60000000 && !(value & 0x80000000)) {
    const progress = (value >>> 3) & 31, total = (value >>> 24) & 31;
    const rounds = (value >>> 8) & 7, done = Boolean((value >>> 12) & 1);
    const waiting = Boolean((value >>> 13) & 1), color = value & 7;
    if (rounds > 5 || total !== config.buttonCount + Math.min(rounds, 4) || progress >= total ||
        color > 5 || done !== (rounds === 5) || (done && (waiting || progress !== 0)) || (waiting && progress !== 0)) return null;
    return { progress, total, rounds, roundTotal: 5, done, waiting, inputEnabled: !waiting && !done, color, errors: (value >>> 16) & 255 };
  }
  if (node === 2 && (value & 0x80000000)) {
    const progress = (value >>> 8) & 7, status = (value >>> 11) & 3, position = value & 127;
    if (progress > config.safeCount || position > 100 || status > 2 || (status === 2) !== (progress === config.safeCount)) return null;
    return { progress, total: config.safeCount, done: status === 2, status, position, errors: (value >>> 16) & 255, lastError: (value >>> 24) & 3 };
  }
  return null;
}
export function buttonValue(state, baseLength) {
  const rounds = state.rounds || 0;
  return (0x60000000 | state.color | (state.progress << 3) | (rounds << 8) |
    (Number(rounds === 5) << 12) | (Number(!state.input && rounds < 5) << 13) |
    (state.errors << 16) | ((baseLength + Math.min(rounds, 4)) << 24)) >>> 0;
}
export function safeValue(state) {
  return (0x80000000 | state.position | (state.progress << 8) | (state.status << 11) | (state.errors << 16) | (state.lastError << 24)) >>> 0;
}
