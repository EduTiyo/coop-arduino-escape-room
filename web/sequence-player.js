// Controla apenas a apresentacao. A entrada fisica e liberada pelo backend depois.
export class SequencePlayer {
  constructor({ flash, phase, wait = ms => new Promise(resolve => setTimeout(resolve, ms)) }) {
    this.flash = flash; this.phase = phase; this.wait = wait; this.generation = 0;
  }
  cancel() { this.generation++; this.flash(null); this.phase('cancelled'); }
  async play(sequence, { flashMs, gapMs, leadMs = 900 }) {
    const generation = ++this.generation;
    const valid = () => generation === this.generation;
    this.flash(null); this.phase('showing');
    await this.wait(leadMs);
    for (let index = 0; index < sequence.length; index++) {
      if (!valid()) return false;
      this.flash(sequence[index], index);
      await this.wait(flashMs);
      if (!valid()) return false;
      this.flash(null);
      await this.wait(gapMs);
    }
    if (!valid()) return false;
    this.phase('ready');
    return true;
  }
}

