import fs from 'node:fs';
import assert from 'node:assert/strict';
let instance, spiBuffer, spiCallback, timerCallback;
const pins = new Map(), watches = new Map();
const values = new Map();
const memory = () => new DataView(instance.exports.memory.buffer);
const bytes = () => new Uint8Array(instance.exports.memory.buffer);
const word = p => memory().getUint32(p, true);
const call = (fn, ...args) => instance.exports.__indirect_function_table.get(fn)(...args);
const imports = {env: {
  pinInit(p, mode) {
    let s = ''; for (; bytes()[p]; ++p) s += String.fromCharCode(bytes()[p]);
    const id = pins.size + 1; pins.set(s, id); values.set(id, mode === 2 || mode === 17 ? 1 : 0); return id;
  },
  pinRead: p => values.get(p) || 0,
  pinWrite: (p,v) => values.set(p,v),
  pinWatch(p,c) { watches.set(p, {data:word(c), fn:word(c+8)}); return 1; },
  spiInit(c) { spiCallback = word(c+20); return 1; },
  spiStart(s,p,n) { assert.equal(n,1); spiBuffer=p; },
  spiStop() { spiBuffer=undefined; },
  timerInit(c) { timerCallback=word(c+4); return 1; },
  timerStart() {}, timerStop() {},
}};
const wasm = fs.readFileSync(new URL('../sim/bg-nor.chip.wasm', import.meta.url));
({instance} = await WebAssembly.instantiate(wasm, imports));
instance.exports.chipInit();
function pin(name, value) { const id=pins.get(name); values.set(id,value); const w=watches.get(id); if(w)call(w.fn,w.data,id,value); }
function transaction(input) {
  pin('CS',0); const output=[];
  for(const b of input) {
    if(spiBuffer===undefined) {output.push(255); continue;}
    const p=spiBuffer; output.push(bytes()[p]); bytes()[p]=b; call(spiCallback,0,p,1);
  }
  pin('CS',1); return output;
}
const read=(a,n)=>transaction([3,(a>>16)&255,(a>>8)&255,a&255,...Array(n).fill(255)]).slice(4);
const status=()=>transaction([5,255])[1];
function program(a,data) { transaction([6]); assert.equal(status(),2); transaction([2,(a>>16)&255,(a>>8)&255,a&255,...data]); assert.equal(status(),1); }
function ticks(n) { for(let i=0;i<n;++i)call(timerCallback,0); }
pin('PWR',1);
assert.deepEqual(transaction([0x9f,255,255,255]).slice(1),[0xef,0x40,0x16]);
assert.deepEqual(read(0,32),Array(32).fill(255));
program(32,[1,2,3,4]); ticks(30); assert.equal(status(),0); assert.deepEqual(read(32,4),[1,2,3,4]);
transaction([2,0,0,32,0]); assert.deepEqual(read(32,4),[1,2,3,4]);
program(64,Array(28).fill(0x33)); ticks(9); pin('PWR',0); pin('PWR',1);
const torn=read(64,28); assert(torn.some(x=>x===0x33) && torn.some(x=>x===255));
transaction([6]); transaction([0x20,0,0,0]); assert.equal(status(),1); ticks(45);
assert.deepEqual(read(32,64),Array(64).fill(255));
// A previously queued erase callback must not cancel a later write enable.
transaction([6]); assert.equal(status(),2); ticks(1); assert.equal(status(),2);
transaction([2,0,0,0,...Array.from(Buffer.from('BGS3'))]);
assert.equal(status(),1); ticks(30);
assert.deepEqual(read(0,4),Array.from(Buffer.from('BGS3')));
ticks(1); assert.deepEqual(read(0,4),Array.from(Buffer.from('BGS3')));
console.log('NOR wasm model: JEDEC, erased read, WEL/WIP, read/program, no-WREN rejection, partial program cut, erase PASS');
console.log('Scope: WebAssembly model under a host API stub, not an MCU or Wokwi simulation.');
