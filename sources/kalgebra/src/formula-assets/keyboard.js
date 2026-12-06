'use strict';

// Qt WebEngine can deliver navigation keys without the physical key code that
// MathLive's bindings expect. Use the logical key and MathLive's own commands.
function handleFormulaBoundaryKey(field, event) {
  if (event.isComposing || event.altKey || event.metaKey ||
      (event.key !== 'Home' && event.key !== 'End'))
    return false;
  const command = event.key === 'Home' ?
      (event.shiftKey ? 'extendToMathFieldStart' : 'moveToMathfieldStart') :
      (event.shiftKey ? 'extendToMathFieldEnd' : 'moveToMathfieldEnd');
  event.preventDefault();
  event.stopImmediatePropagation();
  field.executeCommand(command);
  return true;
}
