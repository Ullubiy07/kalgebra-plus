(function (root) {
  'use strict';
  const functions = new Set(['sin', 'cos', 'tan', 'sqrt', 'exp', 'ln', 'abs']);
  const variables = new Set(['x', 'y', 't', 'a', 'b', 'c', 'e', 'pi']);
  function parseAscii(source) {
    source = source.trim().replace(/^x\s*->\s*/, '').replace(/^y\s*=\s*/, '');
    if (!source) return '';
    if (source.length > 2000) throw new Error('Formula is too long. Use Text mode.');
    const tokens = [];
    const re = /\s+|(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?|[A-Za-z]+|[()+\-*/^|]/gy;
    let position = 0;
    while (position < source.length) {
      re.lastIndex = position;
      const m = re.exec(source);
      if (!m) throw new Error('Unsupported symbol. Use Text mode for advanced expressions.');
      position = re.lastIndex;
      if (!/^\s+$/.test(m[0])) tokens.push(m[0]);
    }
    let index = 0, depth = 0;
    const peek = () => tokens[index];
    const expect = (s) => { if (tokens[index++] !== s) throw new Error('Complete the brackets or fraction.'); };
    function expression(minimum = 0) {
      if (++depth > 100) throw new Error('Formula is too deeply nested.');
      const token = tokens[index++];
      let left;
      if (token === '+' || token === '-') left = '(' + token + expression(25) + ')';
      else if (token === '(') { left = expression(); expect(')'); }
      else if (token === '|') { left = 'abs(' + expression() + ')'; expect('|'); }
      else if (token && /^(?:\d|\.)/.test(token)) left = token;
      else if (functions.has(token)) {
        if (peek() !== '(') throw new Error('Put the argument of ' + token + ' in brackets.');
        index++; const argument = expression(); expect(')');
        left = token === 'sqrt' ? '(' + argument + '^(1/2))' : token + '(' + argument + ')';
      } else if (variables.has(token)) left = token;
      else throw new Error(token ? 'Unsupported name: ' + token + '. Use Text mode.' : 'Complete the formula.');
      while (index < tokens.length) {
        const next = peek();
        if (next === ')' || next === '|') break;
        const implicit = next === '(' || /^[A-Za-z\d.]/.test(next);
        const op = implicit ? '*' : next;
        const priority = op === '+' || op === '-' ? 10 : op === '*' || op === '/' ? 20 : op === '^' ? 30 : -1;
        if (priority < minimum) break;
        if (!implicit) index++;
        const right = expression(priority + (op === '^' ? 0 : 1));
        left = '(' + left + op + right + ')';
      }
      depth--; return left;
    }
    const result = expression();
    if (index !== tokens.length) throw new Error('Unexpected bracket or symbol.');
    return result;
  }
  function fromLatex(latex, converter) {
    if (latex.length > 4000) throw new Error('Formula is too long.');
    const commands = latex.match(/\\[A-Za-z]+/g) || [];
    const allowed = new Set(['frac','dfrac','tfrac','sqrt','sin','cos','tan','exp','ln','pi','left','right','cdot','times','div','quad','qquad','placeholder']);
    for (const command of commands) {
      if (!allowed.has(command.slice(1))) throw new Error('Not supported in Formula mode: ' + command + '. Use Text mode.');
    }
    if (/\\sqrt\s*\[/.test(latex)) throw new Error('Use a fractional power for an indexed root, or Text mode.');
    if (/\\placeholder/.test(latex)) throw new Error('Fill in the empty boxes.');
    return parseAscii(converter(latex));
  }
  const api = {parseAscii, fromLatex};
  if (typeof module !== 'undefined') module.exports = api;
  else root.KAlgebraFormula = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
