"use strict";
class TargetSteps {
  constructor(onBusy, onIdle, onError) {
    this.onBusy = onBusy; this.onIdle = onIdle; this.onError = onError;
    this.queue = []; this.running = false; this.reset();
  }
  reset() { this.lastDirection = 0; this.lastAt = 0; }
  get pending() { return this.running; }
  press(direction) {
    if (direction !== 1 && direction !== -1) return;
    const now = performance.now();
    const fast = this.lastDirection === direction && now - this.lastAt <= 400;
    this.lastAt = now; this.lastDirection = direction;
    this.queue.push(direction * (fast ? 10 : 1));
    if (!this.running) void this.drain();
  }
  async drain() {
    this.running = true; this.onBusy();
    try {
      while (this.queue.length) {
        const value = this.queue.shift();
        const r = await fetch('/api/target-step', {
          method: 'POST', headers: {'Content-Type':'application/x-www-form-urlencoded'},
          body: new URLSearchParams({value:String(value)})
        });
        const j = await r.json();
        if (!r.ok || !j.ok) throw new Error(j.error || 'Не удалось изменить температуру');
      }
    } catch (e) {
      this.queue.length = 0; this.reset();
      this.onError(e.message || 'Ошибка соединения');
    } finally {
      this.running = false; this.onBusy(); this.onIdle();
    }
  }
}
