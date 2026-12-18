#!/usr/bin/env node
// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Pavel Karliukou
// tm_interp.js — универсальный интерпретатор машины Тьюринга (ОДИН слой), V8/JIT.
// © Корлюков Павел Николаевич (Pavel Karliukou), 2026.
// Использование: node tm_interp.js input.xml > output.xml
'use strict';
const fs = require('fs');

const xml = fs.readFileSync(process.argv[2], 'utf8');

// таблица инструкций
const table = new Map();
const insRe = /<Instruction\s+CurrState="([^"]*)"\s+CurrSymb="([^"]*)"\s+NextSymb="([^"]*)"\s+NextState="([^"]*)"\s+Movement="([^"]*)"\s*\/?>/g;
let m;
while ((m = insRe.exec(xml)) !== null) {
  table.set(m[1] + '\u0000' + m[2], [m[3], m[4], m[5]]);
}

// лента: секции ОТ ГОЛОВКИ наружу — левая зеркалится; головка на Symbol
function cells(section) {
  const out = [];
  const re = /<Cell>([^<]*)<\/Cell>/g;
  let k;
  while ((k = re.exec(section)) !== null) out.push(k[1]);
  return out;
}
const lt = xml.slice(xml.indexOf('<LeftTape>'), xml.indexOf('</LeftTape>'));
const sym = /<Symbol>([^<]*)<\/Symbol>/.exec(xml)[1];
const rt = xml.slice(xml.indexOf('<RightTape>'), xml.indexOf('</RightTape>'));
const lcells = cells(lt), rcells = cells(rt);
let tape = lcells.slice().reverse().concat([sym], rcells);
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

function chain(cs) {
  let out = '';
  for (const c of cs) out += '<Nod><Cell>' + c + '</Cell>';
  out += '</Nod>'.repeat(cs.length);
  return out;
}
process.stdout.write(
  '<tm><LeftTape>' + chain(tape.slice(0, head).reverse()) +
  '</LeftTape><Symbol>' + (tape[head] || 'B') +
  '</Symbol><RightTape>' + chain(tape.slice(head + 1)) + '</RightTape></tm>');
