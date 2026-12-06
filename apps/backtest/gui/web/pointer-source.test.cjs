const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { join } = require('node:path');
const test = require('node:test');
const { runInNewContext } = require('node:vm');

test('the input source reaches ImGui before the first tap and when switching to a mouse', () => {
  const script = readFileSync(join(__dirname, 'pludux_library.js'), 'utf8');
  const functions = {};
  const canvas = new EventTarget();
  let source = 'mouse';
  runInNewContext(script, {
    LibraryManager: { library: functions },
    mergeInto: Object.assign,
    Module: { canvas },
    _pludux_web_set_pointer_source: touch => { source = touch ? 'touch' : 'mouse'; }
  });
  functions.pludux_js_install_pointer_source_tracking();

  const received = [];
  const events = ['touchstart', 'touchend', 'mousedown', 'mouseup', 'touchstart', 'touchcancel'];
  for (const type of new Set(events)) {
    canvas.addEventListener(type, () => received.push(source), true);
  }
  for (const type of events) {
    const event = new Event(type, { cancelable: true });
    assert.equal(canvas.dispatchEvent(event), true);
  }
  assert.deepEqual(received, ['touch', 'touch', 'mouse', 'mouse', 'touch', 'touch']);
});
