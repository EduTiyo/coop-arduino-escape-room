// Somente observacoes do gateway. Nao estima RSSI ou CRCs descartados pelo chip.
export class Diagnostics {
  constructor(clock = Date.now) {
    this.clock = clock;
    this.last = {};
    this.metrics = { rts: 0, cts: 0, data: 0, ack: 0, retries: 0, duplicates: 0, timeouts: 0, drops: 0, latencyMs: null, armed: null };
  }
  observe(line) {
    const match = /^(RX|TX) (RTS|CTS|DATA|ACK|CONFIG) src=([012]) dst=([012]) id=(\d+) value=(\d+) game=(\d+)$/.exec(line);
    if (match) {
      const [, direction, type, source, destination, id, value, game] = match;
      const node = Number(direction === 'RX' ? source : destination);
      const key = `${game}/${id}/${value}`, now = this.clock();
      if (direction === 'RX' && type === 'RTS') {
        this.metrics.rts++;
        const previous = this.last[node];
        if (previous?.key === key && now - previous.lastAt < 15000) {
          this.metrics.retries++; previous.lastAt = now;
        } else this.last[node] = { key, firstAt: now, lastAt: now };
      }
      if (direction === 'TX' && type === 'CTS') this.metrics.cts++;
      if (direction === 'RX' && type === 'DATA') this.metrics.data++;
      if (direction === 'TX' && type === 'ACK') {
        this.metrics.ack++;
        if (this.last[node]?.key === key) this.metrics.latencyMs = now - this.last[node].firstAt;
      }
    }
    if (line.startsWith('DUPLICATE:')) this.metrics.duplicates++;
    if (line.startsWith('Timeout: DATA')) this.metrics.timeouts++;
    const armed = /^FAULT armed=(CTS|DATA|ACK)$/.exec(line);
    if (armed) this.metrics.armed = armed[1];
    if (/^TEST: (CTS|DATA|ACK) descartado$/.test(line)) { this.metrics.drops++; this.metrics.armed = null; }
  }
  view() { return { ...this.metrics }; }
}
