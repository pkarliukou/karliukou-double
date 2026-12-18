#!/usr/bin/env node
// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Pavel Karliukou
// tm_interp_bench.js — ТЁПЛЫЕ замеры TM-интерпретатора (V8) в одном процессе.
// Логика идентична tm_interp.js; каждая итерация = полная обработка файла.
// Использование: node tm_interp_bench.js input.xml reps -> JSON {warm_s, all}
'use strict';
const fs = require('fs');

const xml = fs.readFileSync(process.argv[2], 'utf8');
const reps = parseInt(process.argv[3] || '5', 10);

function run(xml) {
  const table = new Map();
  const insRe = /<Instruction\s+CurrState="([^"]*)"\s+CurrSymb="([^"]*)"\s+NextSymb="([^"]*)"\s+NextState="([^"]*)"\s+Movement="([^"]*)"\s*\/?>/g;
  let m;
  while ((m = insRe.exec(xml)) !== null) table.set(m[1] + '\u0000' + m[2], [m[3], m[4], m[5]]);
  const cells = (section) => {
    const out = []; const re = /<Cell>([^<]*)<\/Cell>/g; let k;
    while ((k = re.exec(section)) !== null) out.push(k[1]);
    return out;
  };
  const lt = xml.slice(xml.indexOf('<LeftTape>'), xml.indexOf('</LeftTape>'));
  const sym = /<Symbol>([^<]*)<\/Symbol>/.exec(xml)[1];
  const rt = xml.slice(xml.indexOf('<RightTape>'), xml.indexOf('</RightTape>'));
  const lcells = cells(lt), rcells = cells(rt);
  const tape = lcells.slice().reverse().concat([sym], rcells);
  let head = lcells.length;
  let state = 'start';
  for (;;) {
    while (head < 0) { tape.unshift('B'); head++; }
    while (head >= tape.length) tape.push('B');
    const act = table.get(state + '\u0000' + tape[head]);
    if (!act) break;
    tape[head] = act[0];
    state = act[1];
    head += act[2] === 'right' ? 1 : -1;
  }
  const chain = (cs) => {
    let out = '';
    for (const c of cs) out += '<Nod><Cell>' + c + '</Cell>';
    out += '</Nod>'.repeat(cs.length);
    return out;
  };
  return '<tm><LeftTape>' + chain(tape.slice(0, head).reverse()) +
    '</LeftTape><Symbol>' + (tape[head] || 'B') +
    '</Symbol><RightTape>' + chain(tape.slice(head + 1)) + '</RightTape></tm>';
}

run(xml); // прогрев JIT
const times = [];
for (let i = 0; i < reps; i++) {
  const t0 = process.hrtime.bigint();
  run(xml);
  times.push(Number(process.hrtime.bigint() - t0) / 1e9);
}
times.sort((a, b) => a - b);
console.log(JSON.stringify({ warm_s: times[Math.floor(reps / 2)], all: times.map(t => +t.toFixed(4)) }));
