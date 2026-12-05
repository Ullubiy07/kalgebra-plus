import assert from 'node:assert/strict';
import {createRequire} from 'node:module';

import {convertLatexToAsciiMath} from '../sources/kalgebra/src/formula-assets/mathlive-ssr.min.mjs';

const require = createRequire(import.meta.url);
const {parseAscii, fromLatex, toLatex} =
    require('../sources/kalgebra/src/formula-assets/adapter.js');
const evaluate = (expression, x) => Function(
    'x', 'sin', 'cos', 'tan', 'sqrt', 'exp', 'ln', 'log', 'abs', 'e', 'pi',
    'return ' + expression.replaceAll('^', '**'))(
    x, Math.sin, Math.cos, Math.tan, Math.sqrt, Math.exp, Math.log, Math.log10, Math.abs, Math.E, Math.PI);
const cases = [
  [String.raw`\frac{1}{x^2+1}`, x => 1 / (x * x + 1)],
  [String.raw`e^{-\frac{x^2}{2}}`, x => Math.exp(-x * x / 2)],
  [String.raw`\sqrt{x}`, x => Math.sqrt(x)],
  [String.raw`\sin\left(x\right)`, Math.sin],
  [String.raw`2x+3\left(x+1\right)`, x => 2 * x + 3 * (x + 1)],
  [String.raw`-x^2`, x => -x * x],
  [String.raw`\left|x\right|`, Math.abs],
  [String.raw`\ln(x)`, Math.log],
  [String.raw`\log_{2}\left(x\right)`, Math.log2],
  [String.raw`\log 2\left(x\right)`, Math.log2],
  [String.raw`2\log_{2}\left(x\right)`, x => 2 * Math.log2(x)],
  [String.raw`\log\left(2x\right)`, x => Math.log10(2 * x)],
  [String.raw`\pi x`, x => Math.PI * x],
  [String.raw`\frac{1}{\frac{x}{2}+1}`, x => 1 / (x / 2 + 1)],
  [String.raw`y=x^2`, x => x * x],
];
for (const [latex, expected] of cases) {
  const expression = fromLatex(latex, convertLatexToAsciiMath);
  // Match FormulaInput: the adapter formats expressions before MathLive reads them.
  const roundTrip = fromLatex(toLatex(expression), convertLatexToAsciiMath);
  for (const x of [0.25, 1, 2.5]) {
    assert.ok(Math.abs(evaluate(expression, x) - expected(x)) < 1e-10, latex + ' conversion');
    assert.ok(Math.abs(evaluate(roundTrip, x) - expected(x)) < 1e-10, latex + ' round trip');
  }
}
for (const latex
         of [String.raw`\frac{1}{}`, String.raw`\sqrt[3]{x}`, String.raw`\sum_{k=1}^{n}k`,
             String.raw`\int x dx`, String.raw`\alpha`, String.raw`\placeholder{}`])
  assert.throws(() => fromLatex(latex, convertLatexToAsciiMath), latex);
for (const text of ['x;evil()', 'sin x', 'unknown(x)', 'x^', '(x+1', 'root(3)(x)'])
  assert.throws(() => parseAscii(text), text);
assert.equal(parseAscii(''), '');
assert.equal(parseAscii('x->x^2'), '(x^2)');
assert.equal(parseAscii('2^3^2'), '(2^(3^2))');
console.log(
    'PASS: formula semantics, round trips, precedence, implicit multiplication and rejected unsupported/incomplete input');

const extras =
    JSON.parse((await import('node:fs'))
                   .readFileSync(new URL('./extra-functions.json', import.meta.url), 'utf8'));
for (const [raw] of extras) {
  const canonical = parseAscii(raw);
  assert.equal(fromLatex(toLatex(raw), convertLatexToAsciiMath), canonical, raw);
}
for (const name of require('../sources/kalgebra/src/formula-assets/adapter.js').functionNames) {
  const args = ['min', 'max', 'gcd', 'lcm'].includes(name) ? 'x,2' : 'x';
  assert.equal(
      fromLatex('2\\operatorname{' + name + '}(' + args + ')', convertLatexToAsciiMath),
      parseAscii('2*' + name + '(' + args + ')'), name + ' with an implicit coefficient');
  assert.equal(
      fromLatex('\\mathrm{' + name + '}(' + args + ')', convertLatexToAsciiMath),
      parseAscii(name + '(' + args + ')'), name + ' dropdown formatting');
  assert.equal(
      fromLatex('\\operatorname{\\mathrm{' + name + '}}(' + args + ')', convertLatexToAsciiMath),
      parseAscii(name + '(' + args + ')'), name + ' nested dropdown formatting');
}
assert.throws(() => fromLatex(String.raw`\mathrm{unknown}(x)`, convertLatexToAsciiMath));
assert.equal(
    fromLatex(String.raw`\left\lfloor x\right\rfloor`, convertLatexToAsciiMath), 'floor(x)');
assert.equal(
    fromLatex(String.raw`\left\lceil x\right\rceil`, convertLatexToAsciiMath), 'ceiling(x)');
for (const text of ['sin(x,2)', 'min()', 'max(x,)', 'gcd(,2)'])
  assert.throws(() => parseAscii(text));
console.log(
    'PASS: all extra scalar functions round-trip, floor/ceiling notation and invalid argument lists');

assert.equal(parseAscii('log2(8)'), '(ln(8)/ln(2))');
assert.equal(fromLatex(toLatex('log2(x)'), convertLatexToAsciiMath), '(ln(x)/ln(2))');
assert.throws(() => parseAscii('log2(x,2)'));
console.log('PASS: log2 uses base 2; log(2*x) remains a decimal logarithm');

for (const value of ['0', '1', '2+3', 'log2(8)']) {
  const vertical = parseAscii('x=' + value);
  assert.equal(vertical, 'y->' + parseAscii(value));
  assert.equal(fromLatex(toLatex(vertical), convertLatexToAsciiMath), vertical);
  assert.equal(parseAscii('y=' + value), parseAscii(value));
}
assert.throws(() => parseAscii('x='));
assert.throws(() => parseAscii('y='));
console.log('PASS: horizontal constants and vertical x=... expressions preserve their orientation');

// The same editor can describe 3D surfaces without changing 2D equation rules.
for (const source of ['x^2+y^2', 'z=sin(x)*cos(y)', '1', 'z=1', 'x=1', 'y=x+z', 'x=sin(y)+z']) {
  const canonical = parseAscii(source, false, 3);
  assert.match(canonical, /^\([xyz],[xyz]\)->/);
  assert.equal(fromLatex(toLatex(source, 3), convertLatexToAsciiMath, 3), canonical, source);
  assert.equal(fromLatex(toLatex(canonical, 3), convertLatexToAsciiMath, 3), canonical, source);
}
assert.equal(parseAscii('x^2+y^2', false, 3), '(x,y)->((x^2)+(y^2))');
assert.equal(parseAscii('x=1', false, 3), '(y,z)->1');
assert.equal(parseAscii('y=1', false, 3), '(x,z)->1');
assert.equal(parseAscii('z=1', false, 3), '(x,y)->1');
for (const source of ['x=', 'y=', 'z=', 'z=x+z', 'x=x+y', '(x,x)->1'])
  assert.throws(() => parseAscii(source, false, 3), source);
console.log('PASS: 3D surfaces, constant planes and axis orientation round-trip; incomplete/self-dependent input is rejected');

assert.equal(parseAscii('ax+b'), '((a*x)+b)');
assert.equal(parseAscii('a=1'), 'a=1');
assert.equal(parseAscii('X=-3'), 'X=(-3)');
for (const dimension of [2, 3]) {
  for (const source of ['a=1', 'b=2*pi', 'X=-3', 'ax+b']) {
    assert.equal(fromLatex(toLatex(source, dimension), convertLatexToAsciiMath, dimension),
                 parseAscii(source, false, dimension), source);
  }
}
assert.throws(() => parseAscii('a='));
assert.throws(() => parseAscii('a=b=1'));
console.log('PASS: parameter definitions and implicit products like ax+b survive visual round trips');

for (const [source, canonical] of [
  ['1.x', '(1.0*x)'], ['.5x', '(0.5*x)'], ['1.', '1.0']
]) {
  assert.equal(parseAscii(source), canonical, source);
  assert.equal(fromLatex(source, convertLatexToAsciiMath), canonical, source + ' from MathLive');
  assert.equal(fromLatex(toLatex(source), convertLatexToAsciiMath), canonical, source + ' round trip');
}
assert.equal(parseAscii('1.e2*x'), '(1.0e2*x)');
assert.equal(evaluate(fromLatex(toLatex('1.e2*x'), convertLatexToAsciiMath), 0.5), 50);
for (const source of ['.', '1..2', '1.2.3', '2 3', '1e999', 'x+', 'sin()', 'sqrt()', 'sin(,)', 'a=()'])
  assert.throws(() => parseAscii(source), source);
// Exercise incomplete prefixes that occur while typing, including punctuation
// mutations. A rejected edit must throw an ordinary error, never produce NaN.
let seed = 907;
const alphabet = '0123x.+-*/^()';
for (let i = 0; i < 3000; ++i) {
  let source = '';
  for (let j = 0; j < 12; ++j) {
    seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
    source += alphabet[seed % alphabet.length];
  }
  let canonical;
  try {
    canonical = parseAscii(source);
  } catch (error) {
    assert.ok(error instanceof Error && !(error instanceof RangeError), source);
    continue;
  }
  assert.ok(!canonical.includes('undefined') && !canonical.includes('NaN'), source);
  assert.doesNotThrow(() => toLatex(canonical), source);
}
console.log('PASS: decimal normalization, malformed number rejection and 3000 deterministic input mutations');
