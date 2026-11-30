import { listPorts } from './serial.js';
console.table(await listPorts());
