(function(root) {
'use strict';
const supportedFunctions = new Set([
  'sqrt', 'abs',    'sin',     'cos',     'tan',     'cot',    'ln',     'log',     'log2',
  'exp',  'arcsin', 'arccos',  'arctan',  'min',     'max',    'floor',  'ceiling', 'factorial',
  'sinh', 'cosh',   'tanh',    'sec',     'csc',     'arccot', 'gcd',    'lcm',     'sech',
  'csch', 'coth',   'arcsinh', 'arccosh', 'arctanh', 'arcsec', 'arccsc', 'arcsech', 'arccsch'
]);
const variadicFunctions = new Set(['min', 'max', 'gcd', 'lcm']);
const functionAliases = {
  asin: 'arcsin',
  acos: 'arccos',
  atan: 'arctan',
  asinh: 'arcsinh',
  acosh: 'arccosh',
  atanh: 'arctanh',
  ceil: 'ceiling'
};
function formatFunctionCall(name, args, latex) {
  if (name === 'log2')
    return latex ? '\\log_{2}\\left(' + args[0] + '\\right)' : '(ln(' + args[0] + ')/ln(2))';
  // Analitza 26.08.3 computes these inverse functions incorrectly.
  // Equivalent expressions preserve their mathematical definitions.
  if (!latex && name === 'arccot')
    return '(arccos(-1)/2-arctan(' + args[0] + '))';
  if (!latex && name === 'arcsec')
    return 'arccos(1/(' + args[0] + '))';
  if (!latex && name === 'arccsc')
    return 'arcsin(1/(' + args[0] + '))';
  if (!latex)
    return name === 'sqrt' ? '(' + args[0] + '^(1/2))' : name + '(' + args.join(',') + ')';
  if (name === 'sqrt')
    return '\\sqrt{' + args[0] + '}';
  if (name === 'abs')
    return '\\left|' + args[0] + '\\right|';
  if (name === 'floor' || name === 'ceiling')
    return '\\left\\l' + (name === 'floor' ? 'floor' : 'ceil') + ' ' + args[0] + '\\right\\r' +
        (name === 'floor' ? 'floor' : 'ceil');
  if (name === 'factorial')
    return '\\left(' + args[0] + '\\right)!';
  return '\\operatorname{' + name + '}\\left(' + args.join(',') + '\\right)';
}
const parameterNames = [...'abcdfghjklmnopqrstuvwABCDEFGHIJKLMNOPQRSTUVWXYZ'];
const supportedVariables = new Set(['x', 'y', 'z', 'e', 'i', 'pi', ...parameterNames]);
function parseSurface(source, latex) {
  source = source.trim();
  if (!source)
    return '';
  let dependent = 'z';
  let body = source;
  let explicitAxis = false;
  const equation = source.match(/^([xyz])\s*=\s*(.*)$/);
  const lambda = source.match(/^\(\s*([xyz])\s*,\s*([xyz])\s*\)\s*->\s*(.*)$/);
  if (equation) {
    dependent = equation[1];
    body = equation[2];
    explicitAxis = true;
  } else if (lambda && lambda[1] !== lambda[2]) {
    dependent = ['x', 'y', 'z'].find(name => !lambda.slice(1, 3).includes(name));
    body = lambda[3];
    explicitAxis = true;
  }
  if (!body.trim())
    throw new Error('Complete the formula.');
  if (new RegExp('\\b' + dependent + '\\b').test(body))
    throw new Error('Express ' + dependent + ' using the other two coordinates.');
  const value = parseAscii(body, latex);
  if (latex)
    return (explicitAxis ? dependent + '=' : '') + value;
  const parameters = ['x', 'y', 'z'].filter(name => name !== dependent).join(',');
  return '(' + parameters + ')->' + value;
}

function parseAscii(source, latex = false, dimension = 2) {
  const assignment = source.trim().match(/^([a-df-hj-wA-Z])\s*=\s*(.*)$/);
  if (assignment) {
    if (!assignment[2].trim() || assignment[2].includes('='))
      throw new Error('Complete the parameter value.');
    return assignment[1] + '=' + parseAscii(assignment[2], latex);
  }
  if (dimension === 3)
    return parseSurface(source, latex);
  source = source.trim();
  if (/^[xy]\s*=\s*$/.test(source))
    throw new Error('Complete the formula.');
  const vertical = source.match(/^(?:x\s*=|y\s*->)\s*(.*)$/);
  if (vertical) {
    if (!vertical[1].trim())
      throw new Error('Complete the formula.');
    const value = parseAscii(vertical[1], latex);
    return latex ? 'x=' + value : 'y->' + value;
  }
  source = source.replace(/^x\s*->\s*/, '').replace(/^y\s*=\s*/, '');
  if (!source)
    return '';
  if (source.length > 2000)
    throw new Error('Formula is too long. Use Text mode.');
  const tokens = [];
  const tokenPattern =
      /\s+|(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?|log2\b|[A-Za-z]+|[(),!+\-*/^|]/gy;
  let position = 0;
  let previousWasNumber = false;
  while (position < source.length) {
    tokenPattern.lastIndex = position;
    const match = tokenPattern.exec(source);
    if (!match)
      throw new Error('Unsupported symbol. Use Text mode for advanced expressions.');
    position = tokenPattern.lastIndex;
    if (/^\s+$/.test(match[0]))
      continue;
    const token = match[0];
    const isNumber = /^(?:\d|\.)/.test(token);
    if (isNumber && previousWasNumber)
      throw new Error('Separate numbers with an operator.');
    previousWasNumber = isNumber;
    if (token.length > 1 && token.length <= 3 && /^[A-Za-z]+$/.test(token) &&
        !supportedVariables.has(token) && !supportedFunctions.has(token) &&
        !functionAliases[token] && [...token].every(letter => supportedVariables.has(letter))) {
      tokens.push(...token);
    } else {
      tokens.push(token);
    }
  }
  let tokenIndex = 0, nestingDepth = 0;
  const peek = () => tokens[tokenIndex];
  const expectToken = (s) => {
    if (tokens[tokenIndex++] !== s)
      throw new Error('Complete the brackets or fraction.');
  };
  function expression(minimumPrecedence = 0) {
    if (++nestingDepth > 100)
      throw new Error('Formula is too deeply nested.');
    const rawToken = tokens[tokenIndex++];
    const token = functionAliases[rawToken] || rawToken;
    let left;
    if (token === '+' || token === '-')
      left = '(' + token + expression(25) + ')';
    else if (token === '(') {
      left = expression();
      expectToken(')');
    } else if (token === '|') {
      left = formatFunctionCall('abs', [expression()], latex);
      expectToken('|');
    } else if (token && /^(?:\d|\.)/.test(token)) {
      // Analitza requires digits on both sides of the decimal separator.
      const literal = token.replace(/^\./, '0.').replace(/\.(?=[eE]|$)/, '.0');
      if (!Number.isFinite(Number(literal)))
        throw new Error('Enter a finite number.');
      left = latex ? literal.replace(/^(.+)[eE]([+-]?\d+)$/, '\\left($1\\cdot 10^{$2}\\right)') : literal;
    }
    else if (supportedFunctions.has(token)) {
      if (peek() !== '(')
        throw new Error('Put the argument of ' + token + ' in brackets.');
      tokenIndex++;
      const args = [expression()];
      while (peek() === ',') {
        tokenIndex++;
        args.push(expression());
      }
      expectToken(')');
      if (!variadicFunctions.has(token) && args.length !== 1)
        throw new Error(token + ' takes one argument.');
      left = formatFunctionCall(token, args, latex);
    } else if (supportedVariables.has(token))
      left = latex && token === 'pi' ? '\\pi ' : token;
    else
      throw new Error(
          token ? 'Unsupported name: ' + token + '. Use Text mode.' : 'Complete the formula.');
    while (tokenIndex < tokens.length) {
      const next = peek();
      if (next === ')' || next === '|' || next === ',')
        break;
      if (next === '!') {
        if (40 < minimumPrecedence)
          break;
        tokenIndex++;
        left = formatFunctionCall('factorial', [left], latex);
        continue;
      }
      const implicitMultiplication = next === '(' || /^[A-Za-z\d.]/.test(next);
      const operator = implicitMultiplication ? '*' : next;
      const precedence = operator === '+' || operator === '-' ? 10 :
          operator === '*' || operator === '/'                ? 20 :
          operator === '^'                                    ? 30 :
                                                                -1;
      if (precedence < minimumPrecedence)
        break;
      if (!implicitMultiplication)
        tokenIndex++;
      const right = expression(precedence + (operator === '^' ? 0 : 1));
      if (!latex) {
        left = '(' + left + operator + right + ')';
      } else if (operator === '/') {
        left = '\\frac{' + left + '}{' + right + '}';
      } else if (operator === '^') {
        left = '{' + left + '}^{' + right + '}';
      } else {
        left = '\\left(' + left + (operator === '*' ? '\\cdot ' : operator) + right + '\\right)';
      }
    }
    nestingDepth--;
    return left;
  }
  const result = expression();
  if (tokenIndex !== tokens.length)
    throw new Error('Unexpected bracket or symbol.');
  return result;
}
function fromLatex(latex, converter, dimension = 2) {
  if (latex.length > 4000)
    throw new Error('Formula is too long.');
  // MathLive serializes typed log2(x) as \log 2(x). Keep log(2*x) distinct.
  latex = latex.replace(/\\log\s*_\s*(?:\{\s*2\s*\}|2)\s*/g, '\\operatorname{log2}');
  latex = latex.replace(/\\log\s*2\s*(?=(?:\\left\s*)?\()/g, '\\operatorname{log2}');
  // Interactive MathLive insertion can serialize upright function names as mathrm.
  latex =
      latex.replace(/\\operatorname\{\\mathrm\{([A-Za-z][A-Za-z0-9]*)\}\}/g, '\\operatorname{$1}');
  latex = latex.replace(/\\(?:operatorname|mathrm)\{([A-Za-z][A-Za-z0-9]*)\}/g, (all, name) => {
    if (!supportedFunctions.has(functionAliases[name] || name))
      throw new Error('Unsupported function: ' + name);
    return '\\operatorname{' + name + '}';
  });
  const commands = latex.match(/\\[A-Za-z]+/g) || [];
  const allowed = new Set([
    'frac',         'dfrac',  'tfrac',  'sqrt',  'sin',   'cos',
    'tan',          'exp',    'ln',     'pi',    'left',  'right',
    'cdot',         'times',  'div',    'quad',  'qquad', 'placeholder',
    'operatorname', 'lfloor', 'rfloor', 'lceil', 'rceil', ...supportedFunctions
  ]);
  for (const command of commands) {
    if (!allowed.has(command.slice(1)))
      throw new Error('Not supported in Formula mode: ' + command + '. Use Text mode.');
  }
  if (/\\sqrt\s*\[/.test(latex))
    throw new Error('Use a fractional power for an indexed root, or Text mode.');
  if (/\\placeholder/.test(latex))
    throw new Error('Fill in the empty boxes.');
  latex = latex.replace(/\\(?:left|right)\b/g, '')
              .replace(/\\lfloor/g, '\\operatorname{floor}(')
              .replace(/\\rfloor/g, ')')
              .replace(/\\lceil/g, '\\operatorname{ceiling}(')
              .replace(/\\rceil/g, ')');
  let ascii = converter(latex);
  // MathLive exports nonstandard operator names as spaced letters.
  for (const name of [...supportedFunctions, ...Object.keys(functionAliases)].sort(
           (a, b) => b.length - a.length)) {
    // A name can follow a coefficient directly, as in 2log2(x).
    ascii = ascii.replace(
        new RegExp('(?<![A-Za-z])' + name.split('').join('\\s*') + '\\s*(?=\\()', 'g'), name);
  }
  return parseAscii(ascii, false, dimension);
}
const api = {
  parseAscii,
  fromLatex,
  toLatex: (source, dimension = 2) => parseAscii(source, true, dimension),
  functionNames: [...supportedFunctions],
  parameterNames
};
if (typeof module !== 'undefined')
  module.exports = api;
else
  root.KAlgebraFormula = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
