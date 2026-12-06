mergeInto(LibraryManager.library, {
  pludux_js_install_pointer_source_tracking__deps: ['pludux_web_set_pointer_source'],
  pludux_js_install_pointer_source_tracking: function () {
    const canvas = Module.canvas;
    let isTouch = false;
    function setSource(touch) {
      if (isTouch !== touch) {
        isTouch = touch;
        _pludux_web_set_pointer_source(touch ? 1 : 0);
      }
    }

    // Register before GLFW so ImGui sees the touch position one frame before
    // the press, as required by controls that use overlap-aware hit testing.
    for (const type of ['touchstart', 'touchmove', 'touchend', 'touchcancel']) {
      canvas.addEventListener(type, () => setSource(true), true);
    }
    for (const type of ['mousedown', 'mousemove', 'mouseup', 'mouseenter', 'mouseleave', 'wheel']) {
      canvas.addEventListener(type, () => setSource(false), true);
    }
  },

  $pluduxTouchKeyboard: {
    editor: null,
    active: false
  },

  pludux_js_install_touch_keyboard__deps: ['$pluduxTouchKeyboard', 'pludux_web_text_input'],
  pludux_js_install_touch_keyboard: function () {
    if (!navigator.maxTouchPoints || !matchMedia('(any-pointer: coarse)').matches) {
      return 0;
    }

    const editor = document.createElement('textarea');
    editor.tabIndex = -1;
    editor.setAttribute('aria-label', 'Pludux text input');
    editor.setAttribute('autocomplete', 'off');
    editor.style.cssText = 'position:fixed;top:0;left:0;width:1px;height:1px;' +
      'padding:0;border:0;opacity:0;pointer-events:none;font-size:16px;';
    document.body.appendChild(editor);
    pluduxTouchKeyboard.editor = editor;

    const keyboardButton = document.createElement('button');
    keyboardButton.id = 'show-touch-keyboard';
    keyboardButton.type = 'button';
    keyboardButton.textContent = 'Show keyboard';
    keyboardButton.hidden = true;
    document.body.appendChild(keyboardButton);

    // Keep one character available so the IME can report repeated backspaces.
    const marker = '\u200B';
    const canvas = Module.canvas;
    const viewport = window.visualViewport;
    let composing = false;
    let heightBeforeKeyboard = 0;
    let widthBeforeKeyboard = 0;
    let lastTap = 0;
    const visibleHeight = () => viewport?.height ?? window.innerHeight;
    function keyboardIsOpen() {
      return window.innerWidth === widthBeforeKeyboard &&
        visibleHeight() < heightBeforeKeyboard - 48;
    }

    function fitCanvas() {
      const editing = document.activeElement === editor;
      const height = editing && visibleHeight() < window.innerHeight - 1
        ? Math.floor(visibleHeight()) + 'px' : '';
      canvas.style.top = height ? Math.round(viewport.pageTop) + 'px' : '';
      if (canvas.style.maxHeight !== height) {
        canvas.style.maxHeight = height;
        // The GLFW backend reads the canvas CSS size on window resize.
        window.dispatchEvent(new Event('resize'));
      }
      if (!editing || keyboardIsOpen()) {
        keyboardButton.hidden = true;
      }
    }
    viewport?.addEventListener('resize', fitCanvas);
    viewport?.addEventListener('scroll', fitCanvas);

    function resetEditor() {
      editor.value = marker;
      editor.setSelectionRange(1, 1);
    }
    resetEditor();

    function sendText() {
      if (pluduxTouchKeyboard.active && document.activeElement === editor) {
        const text = editor.value.startsWith(marker) ? editor.value.slice(1) : editor.value;
        for (const character of text) {
          _pludux_web_text_input(character.codePointAt(0));
        }
      }
      resetEditor();
    }

    editor.addEventListener('compositionstart', () => { composing = true; });
    editor.addEventListener('compositionend', () => {
      composing = false;
      sendText();
    });
    editor.addEventListener('input', event => {
      if (composing || event.isComposing) {
        return;
      }
      if (!pluduxTouchKeyboard.active || document.activeElement !== editor) {
        return;
      }
      keyboardButton.hidden = true;
      switch (event.inputType) {
        case 'deleteContentBackward':
          _pludux_web_text_input(8);
          resetEditor();
          break;
        case 'insertLineBreak':
        case 'insertParagraph':
          _pludux_web_text_input(13);
          resetEditor();
          break;
        default:
          sendText();
      }
    });
    editor.addEventListener('blur', () => {
      composing = false;
      resetEditor();
      fitCanvas();
    });

    // Install before GLFW's window listener. Let the browser edit the textarea
    // while forwarding characters once through its input event.
    window.addEventListener('keypress', event => {
      if (event.target === editor) {
        event.stopImmediatePropagation();
      }
    }, true);
    editor.addEventListener('keydown', event => {
      if (event.key === 'Enter' && !event.isComposing) {
        // GLFW already forwards this key. IMEs that omit keydown use input.
        event.preventDefault();
      }
    });

    function focusEditor() {
      if (document.activeElement === editor && !keyboardIsOpen()) {
        // The OS can dismiss the keyboard while keeping the editor focused.
        editor.blur();
      }
      if (document.activeElement !== editor) {
        heightBeforeKeyboard = visibleHeight();
        widthBeforeKeyboard = window.innerWidth;
        editor.focus({ preventScroll: true });
      }
    }
    keyboardButton.addEventListener('pointerdown', event => event.preventDefault());
    keyboardButton.addEventListener('click', () => {
      if (pluduxTouchKeyboard.active) {
        focusEditor();
      }
      keyboardButton.hidden = true;
    });

    canvas.addEventListener('touchend', () => {
      const tap = ++lastTap;
      // Safari requires focus during the gesture to open its keyboard.
      if (pluduxTouchKeyboard.active) {
        focusEditor();
        return;
      }
      let framesLeft = 4;
      function focusAfterTap() {
        if (tap !== lastTap) {
          return;
        }
        if (!pluduxTouchKeyboard.active) {
          // ImGui may spread a fast tap and popup autofocus across frames.
          if (--framesLeft > 0) {
            requestAnimationFrame(focusAfterTap);
          }
          return;
        }
        focusEditor();
        // If the browser declines to open the keyboard after the gesture,
        // offer a native button that can focus the editor in a new gesture.
        keyboardButton.hidden = keyboardIsOpen();
      }
      requestAnimationFrame(focusAfterTap);
    });
    return 1;
  },

  pludux_js_set_touch_keyboard_active__deps: ['$pluduxTouchKeyboard'],
  pludux_js_set_touch_keyboard_active: function (active) {
    pluduxTouchKeyboard.active = !!active;
    const editor = pluduxTouchKeyboard.editor;
    if (!active && editor && document.activeElement === editor) {
      editor.blur();
    }
  },

  $pluduxJsHelpers__deps: ['$UTF8ToString', '$stringToNewUTF8'],
  $pluduxJsHelpers: {
    ensureHiddenFileInput: function (elementId, accept) {
      if (document.getElementById(elementId)) {
        return;
      }

      var fileInput = document.createElement('input');
      fileInput.type = 'file';
      fileInput.id = elementId;
      fileInput.accept = accept;
      fileInput.style.display = 'none';
      document.body.appendChild(fileInput);
    },

    readFileAsText: function (file, onLoaded) {
      var reader = new FileReader();
      reader.onload = function (event) {
        var data = event.target.result;
        var decoder = new TextDecoder('utf-8');
        var decodedData = decoder.decode(data);
        onLoaded(file.name, decodedData);
      };
      reader.readAsArrayBuffer(file);
    },

    openTransientTextFileDialog: function (accept, multiple, onLoaded) {
      var fileSelector = document.createElement('input');
      fileSelector.type = 'file';
      fileSelector.accept = accept;
      fileSelector.multiple = multiple;
      fileSelector.style.display = 'none';
      document.body.appendChild(fileSelector);

      var cleanup = function () {
        fileSelector.value = '';
        fileSelector.remove();
      };

      fileSelector.onchange = function (event) {
        var files = Array.from(event.target.files || []);
        if (!files.length) {
          cleanup();
          return;
        }

        var pendingFiles = files.length;
        files.forEach(function (file) {
          pluduxJsHelpers.readFileAsText(file, function (fileName, decodedData) {
            onLoaded(fileName, decodedData);
            pendingFiles -= 1;
            if (pendingFiles === 0) {
              cleanup();
            }
          });
        });
      };

      fileSelector.click();
    },

    openNamedTextFileDialog: function (acceptPtr, multiple, userCallback, userData) {
      pluduxJsHelpers.openTransientTextFileDialog(
        UTF8ToString(acceptPtr),
        multiple,
        function (fileName, decodedData) {
          Module._pludux_apps_backtest_js_opened_file_content_ready(
            stringToNewUTF8(fileName),
            stringToNewUTF8(decodedData),
            userCallback,
            userData
          );
        }
      );
    }
  },

  pludux_js_ensure_hidden_file_input__deps: ['$pluduxJsHelpers'],
  pludux_js_ensure_hidden_file_input: function (elementIdPtr, acceptPtr) {
    pluduxJsHelpers.ensureHiddenFileInput(
      UTF8ToString(elementIdPtr),
      UTF8ToString(acceptPtr)
    );
  },

  pludux_js_open_managed_text_file_input__deps: ['$pluduxJsHelpers'],
  pludux_js_open_managed_text_file_input: function (elementIdPtr, userFunction) {
    var fileSelector = document.getElementById(UTF8ToString(elementIdPtr));
    if (!fileSelector) {
      return;
    }

    fileSelector.onchange = function () {
      var file = fileSelector.files[0];
      if (!file) {
        return;
      }

      pluduxJsHelpers.readFileAsText(file, function (fileName, decodedData) {
        var namePtr = stringToNewUTF8(fileName);
        var dataPtr = stringToNewUTF8(decodedData);

        Module._pludux_call_free_callback_2(userFunction, namePtr, dataPtr);
        fileSelector.value = '';
      });
    };

    fileSelector.click();
  },

  pludux_js_open_single_text_file__deps: ['$pluduxJsHelpers', '$stringToNewUTF8'],
  pludux_js_open_single_text_file: function (acceptPtr, userCallback, userData) {
    pluduxJsHelpers.openTransientTextFileDialog(
      UTF8ToString(acceptPtr),
      false,
      function (_fileName, decodedData) {
        var dataPtr = stringToNewUTF8(decodedData);
        Module._pludux_apps_backtest_js_opened_file_text_ready(
          dataPtr,
          userCallback,
          userData
        );
      }
    );
  },

  pludux_js_open_named_text_file__deps: ['$pluduxJsHelpers'],
  pludux_js_open_named_text_file: function (acceptPtr, userCallback, userData) {
    pluduxJsHelpers.openNamedTextFileDialog(acceptPtr, false, userCallback, userData);
  },

  pludux_js_open_multiple_text_files__deps: ['$pluduxJsHelpers'],
  pludux_js_open_multiple_text_files: function (acceptPtr, userCallback, userData) {
    pluduxJsHelpers.openNamedTextFileDialog(acceptPtr, true, userCallback, userData);
  },

  pludux_js_save_file__deps: ['$UTF8ToString'],
  pludux_js_save_file: function (fileNamePtr, contentPtr, mimeTypePtr) {
    var fileName = UTF8ToString(fileNamePtr);
    var content = UTF8ToString(contentPtr);
    var mimeType = UTF8ToString(mimeTypePtr);

    var fallbackDownload = function () {
      var fileSave = document.createElement('a');
      fileSave.download = fileName;
      fileSave.style.display = 'none';

      var data = new Blob([content], { type: mimeType });
      fileSave.href = URL.createObjectURL(data);

      document.body.appendChild(fileSave);
      fileSave.click();
      URL.revokeObjectURL(fileSave.href);
      fileSave.remove();
    };

    if (!window.showSaveFilePicker) {
      fallbackDownload();
      return;
    }

    var dotIndex = fileName.lastIndexOf('.');
    var extension = dotIndex >= 0 ? fileName.slice(dotIndex) : '';

    (async function () {
      try {
        var pickerOptions = {
          suggestedName: fileName,
          excludeAcceptAllOption: false,
          types: [{
            description: 'Pludux export',
            accept: {
              [mimeType || 'application/octet-stream']: extension ? [extension] : []
            }
          }]
        };

        var handle = await window.showSaveFilePicker(pickerOptions);
        var writable = await handle.createWritable();
        await writable.write(new Blob([content], { type: mimeType }));
        await writable.close();
      } catch (error) {
        // AbortError is user-cancel. Fallback keeps behavior on unsupported/blocked cases.
        if (error && error.name === 'AbortError') {
          return;
        }
        fallbackDownload();
      }
    })();
  },

  pludux_js_set_body_cursor: function (isPointer) {
    document.body.style.cursor = isPointer ? 'pointer' : 'default';
  },

  pludux_js_hide_loading_overlay: function () {
    var overlay = document.getElementById('loading-overlay');
    if (!overlay) {
      return;
    }

    requestAnimationFrame(function () {
      overlay.classList.add('loading-overlay-hidden');
      overlay.addEventListener('transitionend', function () {
        overlay.remove();
      }, { once: true });
      Module.onPluduxReady?.();
    });
  },

  pludux_js_open_url__deps: ['$UTF8ToString'],
  pludux_js_open_url: function (urlPtr) {
    window.open(UTF8ToString(urlPtr), '_blank');
  }
});
