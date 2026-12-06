'use strict';
const api = window.MathLive;
api.MathfieldElement.fontsDirectory = './fonts';
api.MathfieldElement.soundsDirectory = null;
api.MathfieldElement.restoreFocusWhenDocumentFocused = false;
const field = document.getElementById('formula');
field.addEventListener('keydown', event => handleFormulaBoundaryKey(field, event), true);
// Formula rows use the native circle menu; MathLive's matrix menu is not part
// of the supported input. Capture the event before it reaches the math field.
document.addEventListener('contextmenu', event => {
  event.preventDefault();
  event.stopImmediatePropagation();
}, true);
let bridge = null;
function send() {
  if (!bridge)
    return;
  bridge.contentChanged(field.value.trim().length > 0);
  try {
    const expression = KAlgebraFormula.fromLatex(field.value, api.convertLatexToAsciiMath);
    bridge.inputChanged(expression, '');
  } catch (error) {
    bridge.inputChanged('', String(error.message));
  }
}
function setExpression(source) {
  try {
    const expression = KAlgebraFormula.parseAscii(source);
    field.setValue(KAlgebraFormula.toLatex(expression), {silenceNotifications: true});
    field.readOnly = false;
    send();
  } catch (error) {
    bridge.unsupportedSource(String(error.message));
  }
}
field.addEventListener('input', send);
field.addEventListener('focusin', () => {
  if (bridge)
    bridge.focused();
});
function resizeEditor() {
  if (bridge)
    bridge.resized(Math.ceil(field.getBoundingClientRect().height + 6));
}
new ResizeObserver(resizeEditor).observe(field);
field.addEventListener('keydown', event => {
  if (event.key === 'Enter') {
    event.preventDefault();
    send();
    if (bridge)
      bridge.submit();
  }
});
field.addEventListener('keydown', event => {
  if (document.body.classList.contains('compact') && bridge && !event.altKey && !event.ctrlKey &&
      !event.metaKey && !event.shiftKey && event.key === 'Backspace' && !field.value.trim()) {
    event.preventDefault();
    event.stopImmediatePropagation();
    bridge.contentChanged(false);
    bridge.removeEmptyRow();
    return;
  }
  if (document.body.classList.contains('compact') && bridge && !event.altKey && !event.ctrlKey &&
      !event.metaKey && !event.shiftKey &&
      (event.key === 'ArrowDown' || event.key === 'ArrowUp' || event.key === 'Enter')) {
    event.preventDefault();
    event.stopImmediatePropagation();
    bridge.navigate(event.key === 'ArrowUp' ? -1 : 1);
  }
}, true);
const functionSelect = document.getElementById('functions');
for (const name of KAlgebraFormula.functionNames) {
  const option = document.createElement('option');
  option.value = name;
  option.textContent = name;
  functionSelect.appendChild(option);
}
functionSelect.onchange = () => {
  const name = functionSelect.value;
  if (!name)
    return;
  const special = {
    floor: '\\lfloor#0\\rfloor',
    ceiling: '\\lceil#0\\rceil',
    factorial: '{#0}!',
    sqrt: '\\sqrt{#0}',
    log2: '\\log_{2}\\left(#0\\right)',
    abs: '\\left|#0\\right|'
  };
  const latex = special[name] ||
      '\\operatorname{' + name + '}\\left(#0' +
          (['min', 'max', 'gcd', 'lcm'].includes(name) ? ',#?' : '') + '\\right)';
  field.focus();
  field.executeCommand(['insert', latex]);
  functionSelect.value = '';
  send();
};
document.querySelectorAll('[data-insert]').forEach(button => button.onclick = () => {
  field.focus();
  field.executeCommand(['insert', button.dataset.insert]);
  send();
});
new QWebChannel(qt.webChannelTransport, channel => {
  field.menuItems = [];
  bridge = channel.objects.editorBridge;
  bridge.sourceChanged.connect(setExpression);
  bridge.ready();
  resizeEditor();
});
