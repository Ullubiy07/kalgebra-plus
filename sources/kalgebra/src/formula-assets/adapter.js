(function (root) {
  'use strict';
  const functions = new Set(['sin','cos','tan','sqrt','exp','ln','abs','sec','csc','cot',
    'sinh','cosh','tanh','sech','csch','coth','arcsin','arccos','arctan','arccot',
    'arccosh','arccsc','arccsch','arcsec','arcsech','arcsinh','arctanh',
    'log','floor','ceiling','factorial','min','max','gcd','lcm']);
  const variadic = new Set(['min','max','gcd','lcm']);
  const aliases = {asin:'arcsin',acos:'arccos',atan:'arctan',asinh:'arcsinh',acosh:'arccosh',atanh:'arctanh',ceil:'ceiling'};
  function call(name,args,latex) {
    if (!latex && name==='arccot')return '(arccos(-1)/2-arctan('+args[0]+'))';
    if (!latex && name==='arcsec')return 'arccos(1/('+args[0]+'))';
    if (!latex && name==='arccsc')return 'arcsin(1/('+args[0]+'))';
    if (!latex) return name === 'sqrt' ? '('+args[0]+'^(1/2))' : name+'('+args.join(',')+')';
    if(name==='sqrt') return '\\sqrt{'+args[0]+'}';
    if(name==='abs') return '\\left|'+args[0]+'\\right|';
    if(name==='floor'||name==='ceiling')return '\\left\\l'+(name==='floor'?'floor':'ceil')+' '+args[0]+'\\right\\r'+(name==='floor'?'floor':'ceil');
    if(name==='factorial')return '\\left('+args[0]+'\\right)!';
    return '\\operatorname{'+name+'}\\left('+args.join(',')+'\\right)';
  }
  const variables = new Set(['x', 'y', 't', 'a', 'b', 'c', 'e', 'pi']);
  function parseAscii(source, latex = false) {
    source = source.trim().replace(/^x\s*->\s*/, '').replace(/^y\s*=\s*/, '');
    if (!source) return '';
    if (source.length > 2000) throw new Error('Formula is too long. Use Text mode.');
    const tokens = [];
    const re = /\s+|(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?|[A-Za-z]+|[(),!+\-*/^|]/gy;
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
      const rawToken = tokens[index++];
      const token = aliases[rawToken] || rawToken;
      let left;
      if (token === '+' || token === '-') left = '(' + token + expression(25) + ')';
      else if (token === '(') { left = expression(); expect(')'); }
      else if (token === '|') { left = call('abs',[expression()],latex); expect('|'); }
      else if (token && /^(?:\d|\.)/.test(token)) left = latex ? token.replace(/^(.+)[eE]([+-]?\d+)$/, '\\left($1\\cdot 10^{$2}\\right)') : token;
      else if (functions.has(token)) {
        if (peek() !== '(') throw new Error('Put the argument of ' + token + ' in brackets.');
        index++; const args = [expression()];
        while(peek()===','){index++;args.push(expression());}
        expect(')');
        if(!variadic.has(token) && args.length!==1)throw new Error(token+' takes one argument.');
        left = call(token,args,latex);
      } else if (variables.has(token)) left = latex && token==='pi' ? '\\pi ' : token;
      else throw new Error(token ? 'Unsupported name: ' + token + '. Use Text mode.' : 'Complete the formula.');
      while (index < tokens.length) {
        const next = peek();
        if (next === ')' || next === '|' || next===',') break;
        if(next==='!'){if(40<minimum)break;index++;left=call('factorial',[left],latex);continue;}
        const implicit = next === '(' || /^[A-Za-z\d.]/.test(next);
        const op = implicit ? '*' : next;
        const priority = op === '+' || op === '-' ? 10 : op === '*' || op === '/' ? 20 : op === '^' ? 30 : -1;
        if (priority < minimum) break;
        if (!implicit) index++;
        const right = expression(priority + (op === '^' ? 0 : 1));
        left = !latex ? '('+left+op+right+')' : op==='/' ? '\\frac{'+left+'}{'+right+'}' : op==='^' ? '{'+left+'}^{'+right+'}' : '\\left('+left+(op==='*'?'\\cdot ':op)+right+'\\right)';
      }
      depth--; return left;
    }
    const result = expression();
    if (index !== tokens.length) throw new Error('Unexpected bracket or symbol.');
    return result;
  }
  function fromLatex(latex, converter) {
    if (latex.length > 4000) throw new Error('Formula is too long.');
    // Interactive MathLive insertion can serialize upright function names as mathrm.
    latex=latex.replace(/\\operatorname\{\\mathrm\{([A-Za-z]+)\}\}/g,'\\operatorname{$1}');
    latex=latex.replace(/\\(?:operatorname|mathrm)\{([A-Za-z]+)\}/g,(all,name)=>{
      if(!functions.has(aliases[name]||name))throw new Error('Unsupported function: '+name);
      return '\\operatorname{'+name+'}';
    });
    const commands = latex.match(/\\[A-Za-z]+/g) || [];
    const allowed = new Set(['frac','dfrac','tfrac','sqrt','sin','cos','tan','exp','ln','pi','left','right','cdot','times','div','quad','qquad','placeholder','operatorname','lfloor','rfloor','lceil','rceil',...functions]);
    for (const command of commands) {
      if (!allowed.has(command.slice(1))) throw new Error('Not supported in Formula mode: ' + command + '. Use Text mode.');
    }
    if (/\\sqrt\s*\[/.test(latex)) throw new Error('Use a fractional power for an indexed root, or Text mode.');
    if (/\\placeholder/.test(latex)) throw new Error('Fill in the empty boxes.');
    latex=latex.replace(/\\(?:left|right)\b/g,'').replace(/\\lfloor/g,'\\operatorname{floor}(').replace(/\\rfloor/g,')').replace(/\\lceil/g,'\\operatorname{ceiling}(').replace(/\\rceil/g,')');
    let ascii=converter(latex);
    // MathLive exports nonstandard operator names as spaced letters.
    for(const name of [...functions,...Object.keys(aliases)].sort((a,b)=>b.length-a.length)){
      ascii=ascii.replace(new RegExp('\\b'+name.split('').join('\\s*')+'\\s*(?=\\()','g'),name);
    }
    return parseAscii(ascii);
  }
  const api = {parseAscii, fromLatex, toLatex: source => parseAscii(source,true), functionNames: [...functions]};
  if (typeof module !== 'undefined') module.exports = api;
  else root.KAlgebraFormula = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
