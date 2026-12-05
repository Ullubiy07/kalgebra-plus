import assert from 'node:assert/strict';
import {createRequire} from 'node:module';

import {convertAsciiMathToLatex, convertLatexToAsciiMath} from '../sources/kalgebra/src/formula-assets/mathlive-ssr.min.mjs';

const require = createRequire(import.meta.url);
const {parseAscii, fromLatex, toLatex} =
    require('../sources/kalgebra/src/formula-assets/adapter.js');
const evaluate = (expression, x) => Function(
    'x', 'sin', 'cos', 'tan', 'sqrt', 'exp', 'ln', 'abs', 'e', 'pi',
    'return ' + expression.replaceAll('^', '**'))(
    x, Math.sin, Math.cos, Math.tan, Math.sqrt, Math.exp, Math.log, Math.abs, Math.E, Math.PI);
const cases = [
  [String.raw`\frac{1}{x^2+1}`, x => 1 / (x * x + 1)],
  [String.raw`e^{-\frac{x^2}{2}}`, x => Math.exp(-x * x / 2)],
  [String.raw`\sqrt{x}`, x => Math.sqrt(x)],
  [String.raw`\sin\left(x\right)`, Math.sin],
  [String.raw`2x+3\left(x+1\right)`, x => 2 * x + 3 * (x + 1)],
  [String.raw`-x^2`, x => -x * x],
  [String.raw`\left|x\right|`, Math.abs],
  [String.raw`\ln(x)`, Math.log],
  [String.raw`\pi x`, x => Math.PI * x],
  [String.raw`\frac{1}{\frac{x}{2}+1}`, x => 1 / (x / 2 + 1)],
  [String.raw`y=x^2`, x => x * x],
];
for (const [latex, expected] of cases) {
  const expression = fromLatex(latex, convertLatexToAsciiMath);
  const roundTrip = fromLatex(convertAsciiMathToLatex(expression), convertLatexToAsciiMath);
  for (const x of [0.25, 1, 2.5]) {
    assert.ok(Math.abs(evaluate(expression, x) - expected(x)) < 1e-10, latex + ' conversion');
    assert.ok(Math.abs(evaluate(roundTrip, x) - expected(x)) < 1e-10, latex + ' round trip');
  }
}
for (const latex
         of [String.raw`\frac{1}{}`, String.raw`\sqrt[3]{x}`, String.raw`\sum_{k=1}^{n}k`,
             String.raw`\int x dx`, String.raw`\alpha`, String.raw`\placeholder{}`])
  assert.throws(() => fromLatex(latex, convertLatexToAsciiMath), latex);
for (const text of ['x=2', 'x;evil()', 'sin x', 'unknown(x)', 'x^', '(x+1', 'root(3)(x)'])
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
