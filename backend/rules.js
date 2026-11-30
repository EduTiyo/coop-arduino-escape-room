export const COLORS = ['Amarelo', 'Vermelho', 'Verde', 'Azul', 'Preto'];
export const PROFILES = {
  1: { name: 'Fácil', buttonCount: 5, safeCount: 3, tolerance: 5, holdMs: 500, seconds: 180 },
  2: { name: 'Médio', buttonCount: 8, safeCount: 5, tolerance: 3, holdMs: 400, seconds: 120 },
  3: { name: 'Difícil', buttonCount: 12, safeCount: 7, tolerance: 2, holdMs: 300, seconds: 90 },
};
export function rules(difficulty, seed) {
  const profile = PROFILES[difficulty];
  if (!profile) throw new Error('Dificuldade deve ser 1, 2 ou 3.');
  let state = seed & 65535;
  const next = () => (state = (state * 25173 + 13849) & 65535);
  const buttons = Array.from({ length: profile.buttonCount }, () => next() % 5 + 1);
  state = (seed ^ 0x5A5A) & 65535;
  const targets = Array.from({ length: profile.safeCount }, (_, i) => (i % 2 ? 15 : 70) + next() % 16);
  return { ...profile, buttons, targets };
}
export function decodeSnapshot(node, value, config) {
  if (!Number.isInteger(value) || value < 0 || value > 0xFFFFFFFF) return null;
  if (node === 1 && (value & 0x40000000) && !(value & 0x80000000)) {
    const progress = (value >>> 8) & 15, total = (value >>> 24) & 15;
    const done = Boolean((value >>> 12) & 1), color = value & 7;
    if (total !== config.buttonCount || progress > total || color > 5 || done !== (progress === total)) return null;
    return { progress, total, done, color, errors: (value >>> 16) & 255 };
  }
  if (node === 2 && (value & 0x80000000)) {
    const progress = (value >>> 8) & 7, status = (value >>> 11) & 3, position = value & 127;
    if (progress > config.safeCount || position > 100 || status > 2 || (status === 2) !== (progress === config.safeCount)) return null;
    return { progress, total: config.safeCount, done: status === 2, status, position, errors: (value >>> 16) & 255, lastError: (value >>> 24) & 3 };
  }
  return null;
}
export function buttonValue(state, total) {
  return (0x40000000 | state.color | (state.progress << 8) | (Number(state.progress === total) << 12) | (state.errors << 16) | (total << 24)) >>> 0;
}
export function safeValue(state) {
  return (0x80000000 | state.position | (state.progress << 8) | (state.status << 11) | (state.errors << 16) | (state.lastError << 24)) >>> 0;
}
