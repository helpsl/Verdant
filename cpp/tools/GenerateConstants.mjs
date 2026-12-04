// Generates the C, JavaScript and TypeScript versions of cpp/include/VerdantConstants.hpp:
//   <out>/include/VerdantConstants.h   C: enum VerdantTapeOp { VerdantTapeOpNull = 0, ... }, #define VERDANT_ORGAN_STRIDE 44
//   <out>/js/VerdantConstants.js       the global VerdantConstants: { TapeOp: { Null: 0, ... }, ORGAN_STRIDE: 44 }
//   <out>/api/VerdantConstants.d.ts    its type, and each enum's values as a union
//
//   node cpp/tools/GenerateConstants.mjs <out>     (the build runs it: cpp/CMakeLists.txt)
//
// The header keeps to what this reads, each with an optional // comment above it:
//   enum class TapeOp : uint8_t { Null = 0, ... };
//   inline constexpr int ORGAN_STRIDE = 44;   (int or double)
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const SOURCE = 'cpp/include/VerdantConstants.hpp';
const repoRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const outDir = process.argv[2];
if (!outDir) throw new Error('usage: node cpp/tools/GenerateConstants.mjs <out>');

const OPTIONAL_COMMENT = String.raw`((?:[ \t]*//[^\n]*\n)*)[ \t]*`;
const ENUM_DECLARATION = new RegExp(OPTIONAL_COMMENT + String.raw`enum\s+class\s+(\w+)\s*:\s*\w+\s*\{([^}]*)\}\s*;`, 'g');
const ENUM_MEMBER = new RegExp(OPTIONAL_COMMENT + String.raw`(\w+)\s*=\s*(-?[\d.e]+)`, 'g');
const CONSTANT_DECLARATION = new RegExp(OPTIONAL_COMMENT + String.raw`inline\s+constexpr\s+(int|double)\s+(\w+)\s*=\s*(-?[\d.e]+)\s*;`, 'g');

const commentAsOneLine = (lines) => lines.replace(/^\s*\/\/ ?/gm, '').replace(/\s+/g, ' ').trim();
const pascalToUpperSnake = (name) => name.replace(/([a-z0-9])([A-Z])/g, '$1_$2').toUpperCase();

function parseHeader(headerText) {
  const declarations = [];
  for (const match of headerText.matchAll(ENUM_DECLARATION)) {
    const [, comment, name, body] = match;
    const members = [...body.matchAll(ENUM_MEMBER)].map(([, memberComment, memberName, value]) => ({ name: memberName, value: Number(value), doc: commentAsOneLine(memberComment) }));
    if (!members.length) throw new Error(`${SOURCE}: enum ${name} has no members with values`);
    declarations.push({ offset: match.index, name, doc: commentAsOneLine(comment), members });
  }
  for (const match of headerText.matchAll(CONSTANT_DECLARATION)) {
    const [, comment, type, name, value] = match;
    declarations.push({ offset: match.index, name, type, doc: commentAsOneLine(comment), value: Number(value) });
  }
  if (!declarations.length) throw new Error(SOURCE + ': nothing read');
  return declarations.sort((a, b) => a.offset - b.offset);
}

const BANNER = `// GENERATED from ${SOURCE} by cpp/tools/GenerateConstants.mjs.\n`;
const docComment = (text, indent) => (text ? `${indent}/** ${text} */\n` : '');
const cDouble = (value) => (Number.isInteger(value) && Math.abs(value) < 1e15 ? value.toFixed(1) : String(value));

function renderC(declarations) {
  const body = declarations.map((decl) => {
    const name = pascalToUpperSnake(decl.name);
    if (!decl.members) return docComment(decl.doc, '') + `#define VERDANT_${name} ${decl.type === 'double' ? `(${cDouble(decl.value)})` : decl.value}\n`;
    const type = `Verdant${decl.name}`;
    const members = decl.members.map((member) => docComment(member.doc, '  ') + `  ${type}${member.name} = ${member.value}`).join(',\n');
    return docComment(decl.doc, '') + `typedef enum ${type} {\n${members}\n} ${type};\n`;
  }).join('\n');
  return `${BANNER}#pragma once\n\n${body}`;
}

function renderJavaScript(declarations) {
  const body = declarations.map((decl) => docComment(decl.doc, '  ') + (decl.members
    ? `  ${decl.name}: Object.freeze({\n${decl.members.map((member) => docComment(member.doc, '    ') + `    ${member.name}: ${member.value},\n`).join('')}  }),\n`
    : `  ${decl.name}: ${decl.value},\n`)).join('');
  return `${BANNER}'use strict';\n\n/** @type {any} */ (globalThis).VerdantConstants = Object.freeze({\n${body}});\n`;
}

function renderTypeScript(declarations) {
  const body = declarations.map((decl) => docComment(decl.doc, '  ') + (decl.members
    ? `  readonly ${decl.name}: {\n${decl.members.map((member) => docComment(member.doc, '    ') + `    readonly ${member.name}: ${member.value};\n`).join('')}  };\n`
    : `  readonly ${decl.name}: ${decl.value};\n`)).join('');
  const unions = declarations.filter((decl) => decl.members)
    .map((decl) => '\n' + docComment(decl.doc, '') + `export type ${decl.name} = Constants['${decl.name}'][keyof Constants['${decl.name}']];\n`).join('');
  return `${BANNER}\nexport interface Constants {\n${body}}\n${unions}\ndeclare global {\n  var VerdantConstants: Constants;\n}\n`;
}

const declarations = parseHeader(fs.readFileSync(path.join(repoRoot, SOURCE), 'utf8').replace(/\r\n/g, '\n'));
const outputs = {
  'include/VerdantConstants.h': renderC(declarations),
  'js/VerdantConstants.js': renderJavaScript(declarations),
  'api/VerdantConstants.d.ts': renderTypeScript(declarations),
};
for (const [file, text] of Object.entries(outputs)) {
  const filePath = path.join(outDir, file);
  fs.mkdirSync(path.dirname(filePath), { recursive: true });
  if (!fs.existsSync(filePath) || fs.readFileSync(filePath, 'utf8') !== text) fs.writeFileSync(filePath, text);
}
