'use strict';

// A single document and WebChannel serve every row. Each MathLive field keeps
// its own selection/undo history, without another WebEngine page or renderer.
const api = window.MathLive;
api.MathfieldElement.fontsDirectory = './fonts';
api.MathfieldElement.soundsDirectory = null;
api.MathfieldElement.restoreFocusWhenDocumentFocused = false;
const container = document.getElementById('rows');
const formulaDimension = Number(document.body.dataset.dimension) || 2;
const rows = new Map();
let bridge = null;
let activeId = null;
let draggedId = null;

function showError(row) {
  row.error.textContent = row.inputError || row.state.error || '';
  row.error.hidden = !row.error.textContent;
}

function hasContent(row) {
  return (row.state.textMode ? row.text.value : row.field.value).trim().length > 0;
}

function send(row) {
  const filled = hasContent(row);
  row.circle.hidden = !filled || !!row.state.parameter;
  try {
    const expression = row.state.textMode ?
        row.text.value :
        KAlgebraFormula.fromLatex(row.field.value, api.convertLatexToAsciiMath, formulaDimension);
    row.inputError = '';
    bridge.edit(row.id, expression, '', filled);
  } catch (error) {
    row.inputError = String(error.message);
    bridge.edit(row.id, '', row.inputError, filled);
  }
  showError(row);
}

function activate(row) {
  activeId = row.id;
  bridge.activate(row.id);
}

function focusRow(row) {
  const editor = row.state.textMode ? row.text : row.field;
  editor.focus();
  activate(row);
  row.element.scrollIntoView({block: 'nearest'});
}

function handleKey(row, event) {
  if (!row.state.textMode && handleFormulaBoundaryKey(row.field, event))
    return;
  // Composition keystrokes belong to the IME, not list navigation.
  if (event.isComposing || event.altKey || event.ctrlKey || event.metaKey || event.shiftKey)
    return;
  if (['ArrowDown', 'ArrowUp', 'Enter'].includes(event.key)) {
    event.preventDefault();
    event.stopImmediatePropagation();
    send(row);
    bridge.navigate(row.id, event.key === 'ArrowUp' ? -1 : 1);
  } else if (event.key === 'Backspace' && !hasContent(row)) {
    event.preventDefault();
    event.stopImmediatePropagation();
    send(row);
    bridge.removeEmpty(row.id);
  }
}

function makeParameterControls(row) {
  row.suggestions = document.createElement('div');
  row.suggestions.className = 'parameter-suggestions';
  row.suggestions.hidden = true;
  row.sliderBox = document.createElement('div');
  row.sliderBox.className = 'parameter-slider';
  row.minButton = document.createElement('button');
  row.maxButton = document.createElement('button');
  row.slider = document.createElement('input');
  row.slider.type = 'range';
  row.slider.setAttribute('aria-label', 'Parameter value');
  row.sliderBox.append(row.minButton, row.slider, row.maxButton);
  row.parameterSettings = document.createElement('div');
  row.parameterSettings.className = 'parameter-settings';
  row.parameterSettings.hidden = true;
  row.minimum = document.createElement('input');
  row.maximum = document.createElement('input');
  row.step = document.createElement('input');
  row.step.placeholder = 'Auto';
  for (const [labelText, input] of [
           ['Min', row.minimum], ['Max', row.maximum], ['Step', row.step]]) {
    const label = document.createElement('label');
    label.textContent = labelText;
    input.type = 'number';
    input.step = 'any';
    input.setAttribute('aria-label', labelText);
    label.append(input);
    row.parameterSettings.append(label);
    input.addEventListener('change', () => {
      const minimum = Number(row.minimum.value);
      const maximum = Number(row.maximum.value);
      const step = row.step.value.trim() ? Number(row.step.value) : 0;
      if (!row.minimum.value.trim() || !row.maximum.value.trim() || !Number.isFinite(minimum) ||
          !Number.isFinite(maximum) || minimum >= maximum || !Number.isFinite(step) || step < 0 ||
          (row.step.value.trim() && step === 0)) {
        row.inputError = 'Enter valid bounds and a positive step, or leave step empty.';
        showError(row);
        return;
      }
      row.inputError = '';
      bridge.parameterRange(row.id, minimum, maximum, step);
    });
  }
  for (const button of [row.minButton, row.maxButton]) {
    button.title = 'Set minimum, maximum and step';
    button.addEventListener('click', () => {
      row.parameterSettings.hidden = !row.parameterSettings.hidden;
    });
  }
  row.slider.addEventListener('pointerdown', () => row.sliderDragging = true);
  row.slider.addEventListener('pointerup', () => row.sliderDragging = false);
  row.slider.addEventListener('pointercancel', () => row.sliderDragging = false);
  row.slider.addEventListener('blur', () => row.sliderDragging = false);
  row.slider.addEventListener('input', () => {
    if (row.state.parameter)
      bridge.parameterValue(row.state.parameter.name, Number(row.slider.value));
  });
  row.content.append(row.suggestions, row.sliderBox, row.parameterSettings);
}

function syncParameterControls(row) {
  const parameter = row.state.parameter;
  row.sliderBox.hidden = !parameter;
  if (parameter) {
    row.minButton.textContent = String(parameter.minimum);
    row.maxButton.textContent = String(parameter.maximum);
    row.slider.min = String(parameter.minimum);
    row.slider.max = String(parameter.maximum);
    row.slider.step = parameter.step > 0 ? String(parameter.step) : 'any';
    if (!row.sliderDragging)
      row.slider.value = String(parameter.value);
    for (const [input, value] of [
             [row.minimum, parameter.minimum], [row.maximum, parameter.maximum],
             [row.step, parameter.step || '']]) {
      if (document.activeElement !== input)
        input.value = String(value);
    }
  } else {
    row.parameterSettings.hidden = true;
  }
  const missing = row.state.missing || [];
  const key = missing.join(',');
  if (row.missingKey !== key) {
    row.missingKey = key;
    row.suggestions.replaceChildren();
    if (missing.length) {
      row.suggestions.append(document.createTextNode('Add sliders: '));
      for (const name of [...missing, '']) {
        const button = document.createElement('button');
        button.textContent = name || 'All';
        button.dataset.name = name;
        button.addEventListener('click', () => bridge.addParameters(row.id, name));
        row.suggestions.append(button);
      }
    }
  }
  row.suggestions.hidden = !missing.length;
}

function makeRow(state) {
  const element = document.createElement('section');
  element.className = 'row';
  element.dataset.id = state.id;
  const content = document.createElement('div');
  content.className = 'content';
  const field = new api.MathfieldElement();
  field.setAttribute('aria-label', 'Function expression');
  field.mathVirtualKeyboardPolicy = 'manual';
  const text = document.createElement('textarea');
  text.setAttribute('aria-label', 'Function expression (Text)');
  text.spellcheck = false;
  const range = document.createElement('div');
  range.className = 'range';
  const fromLabel = document.createElement('label');
  fromLabel.textContent = 'From:';
  const from = document.createElement('input');
  from.setAttribute('aria-label', 'From');
  const toLabel = document.createElement('label');
  toLabel.textContent = 'To:';
  const to = document.createElement('input');
  to.setAttribute('aria-label', 'To');
  range.append(fromLabel, from, toLabel, to);
  const error = document.createElement('div');
  error.className = 'error';
  error.setAttribute('role', 'status');
  content.append(field, text, range, error);
  const controls = document.createElement('div');
  controls.className = 'controls';
  controls.draggable = true;
  controls.title = 'Drag to reorder; right-click for options';
  const circle = document.createElement('button');
  circle.className = 'circle';
  circle.tabIndex = -1;
  circle.setAttribute('aria-label', 'Show/hide graph');
  circle.title = 'Show/hide graph; right-click for options';
  controls.append(circle);
  const remove = document.createElement('button');
  remove.className = 'remove';
  remove.textContent = '×';
  remove.title = 'Remove expression';
  remove.setAttribute('aria-label', 'Remove expression');
  remove.addEventListener('click', () => bridge.remove(state.id));
  element.append(remove, content, controls);
  const row = {
    id: state.id,
    state,
    element,
    content,
    field,
    text,
    range,
    from,
    to,
    controls,
    circle,
    remove,
    error,
    inputError: '',
    version: -1
  };
  makeParameterControls(row);
  for (const editor of [field, text]) {
    editor.addEventListener('input', () => send(row));
    editor.addEventListener('keydown', event => handleKey(row, event), true);
  }
  element.addEventListener('focusin', () => activate(row));
  for (const input of [from, to]) {
    input.addEventListener('input', () => bridge.limits(row.id, from.value, to.value));
  }
  circle.addEventListener('click', () => bridge.toggle(row.id));
  controls.addEventListener('contextmenu', event => {
    event.preventDefault();
    bridge.options(row.id, Math.round(event.clientX), Math.round(event.clientY));
  });
  controls.addEventListener('dragstart', event => {
    draggedId = row.id;
    event.dataTransfer.effectAllowed = 'move';
    event.dataTransfer.setData('application/x-kalgebra-formula-row', row.id);
    event.dataTransfer.setDragImage(element, 0, 0);
  });
  controls.addEventListener('dragend', clearDrag);
  element.addEventListener('dragover', event => {
    if (!draggedId)
      return;
    event.preventDefault();
    event.stopPropagation();
    clearMarkers();
    if (draggedId !== row.id) {
      element.classList.add(beforeRow(row, event) ? 'drop-before' : 'drop-after');
    }
    event.dataTransfer.dropEffect = 'move';
  });
  element.addEventListener('dragleave', () => {
    element.classList.remove('drop-before', 'drop-after');
  });
  element.addEventListener('drop', event => {
    if (!draggedId)
      return;
    event.preventDefault();
    event.stopPropagation();
    bridge.reorder(draggedId, row.id, beforeRow(row, event));
    clearDrag();
  });
  rows.set(row.id, row);
  return row;
}

function beforeRow(row, event) {
  const rect = row.element.getBoundingClientRect();
  return event.clientY < rect.top + rect.height / 2;
}

function clearMarkers() {
  for (const row of rows.values())
    row.element.classList.remove('drop-before', 'drop-after');
}

function clearDrag() {
  draggedId = null;
  clearMarkers();
}

container.addEventListener('dragover', event => {
  if (draggedId) {
    event.preventDefault();
    clearMarkers();
  }
});
container.addEventListener('drop', event => {
  if (!draggedId || !container.lastElementChild)
    return;
  event.preventDefault();
  bridge.reorder(draggedId, container.lastElementChild.dataset.id, false);
  clearDrag();
});

function applySource(row, source, latex) {
  row.text.value = source;
  row.inputError = '';
  try {
    row.field.setValue(
        latex || KAlgebraFormula.toLatex(source, formulaDimension), {silenceNotifications: true});
  } catch (error) {
    // Imported expressions beyond the Formula subset remain editable in Text.
    row.state.textMode = true;
    bridge.useText(row.id);
  }
}

function sync(states, controlsOnLeft) {
  document.body.classList.toggle('controls-left', controlsOnLeft);
  const ids = new Set(states.map(state => state.id));
  for (const [id, row] of rows) {
    if (!ids.has(id)) {
      row.element.remove();
      rows.delete(id);
    }
  }
  // Do not rebuild fields on plot updates: that would reset selection/undo and
  // make a new empty row jump in height. Only external source changes reload it.
  const focused = document.activeElement;
  let movedFocus = false;
  states.forEach((state, index) => {
    const row = rows.get(state.id) || makeRow(state);
    const modeChanged = row.state.textMode !== state.textMode;
    row.state = state;
    if (container.children[index] !== row.element) {
      movedFocus ||= row.element.contains(focused);
      const next = container.children[index] || null;
      if (row.element.isConnected && container.moveBefore) {
        // Atomic DOM moves preserve MathLive's mounted state and undo history.
        container.moveBefore(row.element, next);
      } else {
        container.insertBefore(row.element, next);
      }
    }
    row.field.menuItems = [];
    if (row.version !== state.version || modeChanged) {
      row.version = state.version;
      applySource(row, state.source, state.latex);
      // A slider's formatted value is a display update, not another user edit.
      // Feeding it back would round the stored value and restart plot timers.
      if (!state.parameter)
        send(row);
    }
    row.field.hidden = row.state.textMode;
    row.text.hidden = !row.state.textMode;
    row.range.hidden = !state.range;
    if (document.activeElement !== row.from)
      row.from.value = state.from;
    if (document.activeElement !== row.to)
      row.to.value = state.to;
    row.circle.style.setProperty('--color', state.color);
    row.circle.classList.toggle('off', !state.visible);
    row.circle.setAttribute('aria-pressed', String(state.visible));
    row.circle.hidden = !hasContent(row) || !!state.parameter;
    row.remove.disabled = false;
    row.remove.title = states.length === 1 ? 'Clear expression' : 'Remove expression';
    row.remove.setAttribute('aria-label', row.remove.title);
    syncParameterControls(row);
    showError(row);
  });
  if (movedFocus && focused?.isConnected)
    focused.focus();
}

function functionLatex(name) {
  const special = {
    floor: '\\lfloor#0\\rfloor',
    ceiling: '\\lceil#0\\rceil',
    factorial: '{#0}!',
    sqrt: '\\sqrt{#0}',
    log2: '\\log_{2}\\left(#0\\right)',
    abs: '\\left|#0\\right|'
  };
  return special[name] ||
      '\\operatorname{' + name + '}\\left(#0' +
      (['min', 'max', 'gcd', 'lcm'].includes(name) ? ',#?' : '') + '\\right)';
}

window.formulaList = {
  sync,
  snapshot() {
    return [...rows.values()].map(row => {
      const state = {
        id: row.id, source: row.state.source, textMode: row.state.textMode,
        hasContent: hasContent(row), latex: row.field.value, valid: false
      };
      try {
        state.source = state.textMode ? row.text.value :
          KAlgebraFormula.fromLatex(row.field.value, api.convertLatexToAsciiMath, formulaDimension);
        state.valid = state.hasContent;
      } catch (_) {
        // Preserve the actual visual input and the last valid native expression.
      }
      return state;
    });
  },
  focus(id) {
    const row = rows.get(id);
    if (row)
      focusRow(row);
  },
  setFocused(focused) {
    document.body.classList.toggle('focused', focused);
    if (!focused && document.activeElement instanceof api.MathfieldElement)
      document.activeElement.blur();
  },
  insertFunction(id, name) {
    const row = rows.get(id);
    if (!row || !KAlgebraFormula.functionNames.includes(name))
      return;
    focusRow(row);
    if (row.state.textMode) {
      row.text.setRangeText(name + '()', row.text.selectionStart, row.text.selectionEnd, 'end');
      row.text.selectionStart--;
      row.text.selectionEnd = row.text.selectionStart;
    } else {
      row.field.executeCommand(['insert', functionLatex(name)]);
    }
    send(row);
  }
};

document.addEventListener('contextmenu', event => {
  // Native options exist only on the control strip, never inside MathLive.
  if (!event.target.closest('.controls')) {
    event.preventDefault();
    event.stopImmediatePropagation();
  }
}, true);

new QWebChannel(qt.webChannelTransport, channel => {
  bridge = channel.objects.listBridge;
  bridge.ready();
});
