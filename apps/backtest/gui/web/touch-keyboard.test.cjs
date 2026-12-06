const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { join } = require('node:path');
const test = require('node:test');
const { runInNewContext } = require('node:vm');

const script = readFileSync(join(__dirname, 'pludux_library.js'), 'utf8');

function setup(touchPoints = 1) {
  const functions = {};
  const received = [];
  const frames = [];
  const document = { body: { appendChild() {} }, activeElement: null };
  const canvas = Object.assign(new EventTarget(), { style: { maxHeight: '' } });
  const viewport = Object.assign(new EventTarget(), { height: 800, pageTop: 0 });
  const window = Object.assign(new EventTarget(), {
    innerHeight: 800, innerWidth: 400, visualViewport: viewport
  });
  const keyboardButton = new EventTarget();
  let focusChanges = 0;
  const editor = Object.assign(new EventTarget(), {
    style: {},
    setAttribute() {},
    setSelectionRange() {},
    focus() {
      if (document.activeElement !== this) {
        ++focusChanges;
        document.activeElement = this;
      }
    },
    blur() {
      document.activeElement = null;
      this.dispatchEvent(new Event('blur'));
    }
  });
  document.createElement = tag => tag === 'textarea' ? editor : keyboardButton;
  const state = { editor: null, active: false };
  runInNewContext(script, {
    LibraryManager: { library: functions },
    mergeInto: Object.assign,
    navigator: { maxTouchPoints: touchPoints },
    matchMedia: () => ({ matches: true }),
    document,
    window,
    Event,
    Module: { canvas },
    requestAnimationFrame: callback => frames.push(callback),
    pluduxTouchKeyboard: state,
    _pludux_web_text_input: codepoint => received.push(codepoint)
  });
  functions.pludux_js_install_touch_keyboard();
  return {
    state, editor, keyboardButton, canvas, viewport, window, document, received,
    activate: functions.pludux_js_set_touch_keyboard_active,
    tap: () => canvas.dispatchEvent(new Event('touchend')),
    frame: () => frames.splice(0).forEach(callback => callback()),
    focusChanges: () => focusChanges
  };
}

test('a canvas tap opens the keyboard only for an active ImGui field', () => {
  const app = setup();
  app.tap();
  app.frame();
  assert.equal(app.document.activeElement, null);
  app.tap();
  app.frame();
  assert.equal(app.document.activeElement, null);
  app.activate(1);
  app.frame();
  assert.equal(app.document.activeElement, app.editor);
  assert.equal(app.focusChanges(), 1);

  app.window.innerHeight = 500;
  app.viewport.height = 500;
  app.activate(1);
  app.tap();
  app.frame();
  assert.equal(app.focusChanges(), 1);
  app.window.innerHeight = 800;
  app.viewport.height = 800;
  app.tap();
  app.frame();
  assert.equal(app.focusChanges(), 2);
  app.activate(0);
  app.frame();
  assert.equal(app.document.activeElement, null);
  assert.equal(app.focusChanges(), 2);
});

test('an already active field focuses within the touch gesture', () => {
  const app = setup();
  app.activate(1);
  app.tap();
  assert.equal(app.document.activeElement, app.editor);
  assert.equal(app.keyboardButton.hidden, true);
});

test('a field activated after the touch can retry focus in a native click', () => {
  const app = setup();
  app.tap();
  app.activate(1);
  app.frame();
  assert.equal(app.keyboardButton.hidden, false);
  app.keyboardButton.dispatchEvent(new Event('click'));
  assert.equal(app.focusChanges(), 2);
  assert.equal(app.keyboardButton.hidden, true);
});

test('a visual-only resize fits the canvas and notifies GLFW', () => {
  const app = setup();
  let resizes = 0;
  app.window.addEventListener('resize', () => ++resizes);
  app.tap();
  app.activate(1);
  app.frame();
  app.viewport.height = 490.5;
  app.viewport.dispatchEvent(new Event('resize'));
  assert.equal(app.canvas.style.maxHeight, '490px');
  assert.equal(app.keyboardButton.hidden, true);
  assert.equal(resizes, 1);
  app.viewport.pageTop = 65.2;
  app.viewport.dispatchEvent(new Event('scroll'));
  assert.equal(app.canvas.style.top, '65px');
  assert.equal(resizes, 1);
  app.activate(0);
  assert.equal(app.canvas.style.maxHeight, '');
  assert.equal(app.canvas.style.top, '');
  assert.equal(resizes, 2);
});

test('the keyboard can reopen after the device rotates', () => {
  const app = setup();
  app.activate(1);
  app.tap();
  app.frame();
  app.window.innerHeight = 400;
  app.window.innerWidth = 800;
  app.tap();
  app.frame();
  assert.equal(app.focusChanges(), 2);
});

test('an old tap cannot open the keyboard for a later field', () => {
  const app = setup();
  app.tap();
  for (let frame = 0; frame < 5; ++frame) {
    app.frame();
  }
  app.activate(1);
  app.frame();
  assert.equal(app.focusChanges(), 0);
});

test('touch input forwards committed text, backspace and the keyboard Enter action', () => {
  const app = setup();
  app.activate(1);
  app.tap();
  app.frame();
  const marker = app.editor.value;
  function input(value, inputType) {
    app.editor.value = value;
    app.editor.dispatchEvent(Object.assign(new Event('input'), { inputType }));
  }

  input(marker + 'a', 'insertText');
  app.editor.dispatchEvent(new Event('compositionstart'));
  input(marker + 'n', 'insertCompositionText');
  input(marker + 'ñ', 'insertCompositionText');
  assert.deepEqual(app.received, [97]);
  app.editor.dispatchEvent(new Event('compositionend'));
  input('', 'deleteContentBackward');
  input('', 'deleteContentBackward');
  input(marker + '\n', 'insertLineBreak');
  input(marker + 'x\ny', 'insertFromPaste');
  assert.deepEqual(app.received, [97, 241, 8, 8, 13, 120, 10, 121]);
  assert.equal(app.editor.value, marker);
  app.activate(0);
  input(marker + 'b', 'insertText');
  assert.equal(app.received.length, 8);
});

test('non-touch browsers do not install the editor', () => {
  const app = setup(0);
  app.activate(1);
  app.tap();
  app.frame();
  assert.equal(app.state.editor, null);
  assert.equal(app.focusChanges(), 0);
});
